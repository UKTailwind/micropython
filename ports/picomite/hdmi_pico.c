/*
 * The hdmi module's display on the PicoMite: the back end of the Pico Computer 3's hdmi.c (ports/rp2, used
 * unchanged), as hdmi_rp2.c is on the PC3 and hdmi_cmm2.c on the Colour Maximite 2 (hdmi_priv.h has the contract).
 *
 * Each mode is shown on the PicoMite MODE of its size and depth, set through the loader's video_mode, and hdmi_fb
 * (in the program's own memory, the PSRAM) is put on the firmware's page about 60 times a second:
 *   RGB320_8  320x240 RGB332      MODE 5, MAP's 256 colours made RGB332        copied as it is
 *   RGB320S_8 320x320 RGB332      MODE 5 on a 320x320 panel (the PicoCalc)     copied as it is
 *   RGB320    320x240 RGB565      MODE 4 (RGB555)                              each pixel's green low bit dropped
 *   RGB640_4  640x480 RGB121      MODE 3, its 16 colours hdmi.palette()'s      each byte's nibbles swapped (the PC3's
 *   RGB1024   1024x600 RGB121     MODE 3 at OPTION RESOLUTION 1024x600          left pixel is the high nibble, the
 *                                                                               PicoMite's the low)
 *   RGB512    512x300 RGB565      MODE 4 at OPTION RESOLUTION 1024x600
 *   RGB640    640x480 RGB332      MODE 3 with 16 colours chosen from the picture: the PicoMite has no 640x480 mode in
 *                                 256 colours (the page would be 300 KB, and the PC3's SRAM heap and framebuffer pool
 *                                 together are 264 KB)
 * A mode whose MODE is another size at the PicoMite's resolution is refused (OSError), but for RGB320_8 and RGB320,
 * which are centred on a larger one. A buffered panel (the PicoCalc's 320x320, the only one with the loader) has
 * MODE 5 alone, its own size: RGB320S_8 fills it, RGB320_8 is centred on it, and so is RGB320, each pixel made
 * RGB332 (the top bits of its red, green and blue); the others are refused.
 *
 * RGB640's 16 colours (HDMI's MODE 3 shows each of its 16 indices as any colour: the loader's video_palette, as MAP and
 * MAP SET). While the picture has 16 colours or fewer, each has a slot of its own, so it is shown exactly: a colour
 * keeps its slot while it is on the screen, and one that appears takes a slot whose colour has gone. The copy finds a
 * colour with no slot as it goes (its index is 16), and only then are the colours counted. With more than 16 (a
 * photograph), they are counted every 250 ms and a median cut of the 256 RGB332 colours, weighted by their counts,
 * chooses the 16, kept unless the new ones would show the picture 10% better, so a still picture keeps its palette.
 * When the palette changes the page is copied again at once. The copy reads four pixels a word and keeps its tables on
 * the stack (the SRAM), so the picture streaming through the XIP cache does not push them out.
 *
 * The PicoMite has no frame hook for a program: the copy is made by hdmi_pico_poll(), from the VM's hook (every 2
 * ms) and while hdmi.vsync() waits (its loop calls in_blanking() and the event hook), once a frame period has gone
 * since the last began, and twice the last one's time since it ended: copies take a third of the time at most (RGB640's
 * are the long ones), so the program is never starved. in_blanking() is true from a copy until 1.5 ms before the next
 * could be, so hdmi.vsync() returns as a picture has been taken, and paces a game to the copies.
 *
 * While the display is on, MMBasic's console is not drawn on the screen (con_screen(0)): its text would be
 * overwritten at the next copy. The PC3's own console (pcconsole) draws the REPL into hdmi_fb.
 *
 * The MIT License (MIT), as MicroPython.
 */
#include <string.h>
#include "py/runtime.h"
#include "py/mphal.h"

#if MICROPY_HW_ENABLE_HDMI

#include "../rp2/hdmi_priv.h"
#include "cmm2.h"

#define BLANK_END_US 1500                   // in_blanking() false from this long before the next copy
#define RECUT_US     250000                 // RGB640 with more than 16 colours: counted and its palette chosen again so often

static cmm2_video video;                   // the PicoMite's page
static uint8_t *page;                      // the mode's first pixel on it (a 320x240 mode centred on a larger one)
static int kind;                           // how hdmi_fb is put there: one of these
enum { K_COPY8, K_565, K_121, K_332, K_565_8 };   // (K_565_8: RGB565 onto MODE 5's RGB332, on a panel)
static uint32_t period = 16683;            // a frame at 60 Hz (us)
static volatile uint32_t last_copy;        // micros' low 32 bits as the last copy began
static uint32_t last_end;                  // and as it ended
static uint32_t copy_us, copies, pal_changes;   // (_pmscreen.stats())

// RGB332 to RGB888, as the PC3's monitor shows it (hdmi_sdl.c's map332): a table, made at the first use
static uint8_t c888[256][3];
static bool c888_made;

static void rgb332(int c, uint8_t *o) {
    if (!c888_made) {
        for (int i = 0; i < 256; i++) {
            c888[i][0] = ((i >> 5) & 7) * 255 / 7;
            c888[i][1] = ((i >> 2) & 7) * 255 / 7;
            c888[i][2] = (i & 3) * 255 / 3;
        }
        c888_made = true;
    }
    o[0] = c888[c][0];
    o[1] = c888[c][1];
    o[2] = c888[c][2];
}

// MODE 5: MAP's colours made RGB332
static void palette332(void) {
    static uint8_t rgb[256 * 3];
    for (int i = 0; i < 256; i++) {
        rgb332(i, rgb + i * 3);
    }
    cmm2->video_palette(0, 256, rgb);
}

/* ---- RGB640_4 and RGB1024: the PC3's 16 colours as MODE 3's ---- */
// hdmi_map256 (hdmi.c) is each byte's two pixels in RGB332 through hdmi.palette()'s colours: index i's is the low
// byte of hdmi_map256[i * 17]. Looked at each copy, so hdmi.palette() shows at once.
static int16_t pal121[16];                 // the colours MODE 3 has (RGB332), -1 none yet

static void palette121(void) {
    uint8_t rgb[16 * 3];
    int changed = 0;
    for (int i = 0; i < 16; i++) {
        int c = hdmi_map256[i * 17] & 0xFF;
        changed |= c != pal121[i];
        pal121[i] = c;
        rgb332(c, rgb + i * 3);
    }
    if (changed) {
        cmm2->video_palette(0, 16, rgb);
        pal_changes++;
    }
}

/* ---- RGB640: 16 colours chosen from the picture ---- */
#define NOSLOT 16                          // lut: (exact) a colour with no slot
static uint8_t lut[256];                   // an RGB332 colour to its MODE 3 index (or NOSLOT)
static int16_t slot[16];                   // exact: the RGB332 colour each index shows, -1 free; approximate: all -1
static bool exact;                         // the palette is exact (slot[] holds it)
static bool fresh;                         // no palette yet (the mode just set)
static uint32_t *hist;                     // the colours' counts (on the stack, while frame332 runs)
static uint32_t last_cut;                  // micros' low 32 bits at the last count of an approximate picture
static uint8_t pal_rgb[16 * 3];            // the colours MODE 3 has

static void set_palette(void) {
    cmm2->video_palette(0, 16, pal_rgb);
    pal_changes++;
}

// the copy: four RGB332 pixels (a word) to two MODE 3 bytes (the left pixel in the low nibble), through a copy of
// lut on the stack. Non-zero if a colour with no slot (NOSLOT) was met
static int copy332(void) {
    uint8_t l[256];
    memcpy(l, lut, sizeof(l));
    const uint32_t *s = (const uint32_t *)hdmi_fb;
    int w4 = hdmi_w / 4, h = hdmi_h;
    uint32_t acc = 0;
    for (int y = 0; y < h; y++) {
        uint16_t *d = (uint16_t *)(video.fb + y * video.pitch);
        for (int x = 0; x < w4; x++) {
            uint32_t v = *s++;
            uint32_t p0 = l[v & 0xFF], p1 = l[(v >> 8) & 0xFF], p2 = l[(v >> 16) & 0xFF], p3 = l[v >> 24];
            acc |= p0 | p1 | p2 | p3;
            d[x] = (uint16_t)(p0 | p1 << 4 | p2 << 8 | p3 << 12);
        }
    }
    return acc & NOSLOT;
}

// the picture's colours counted into hist; how many there are
static int count332(void) {
    const uint32_t *s = (const uint32_t *)hdmi_fb;
    uint32_t *h = hist;
    memset(h, 0, 256 * sizeof(uint32_t));
    for (int n = hdmi_w * hdmi_h / 4; n > 0; n--) {
        uint32_t v = *s++;
        h[v & 0xFF]++;
        h[(v >> 8) & 0xFF]++;
        h[(v >> 16) & 0xFF]++;
        h[v >> 24]++;
    }
    int k = 0;
    for (int c = 0; c < 256; c++) {
        k += h[c] != 0;
    }
    return k;
}

// 16 or fewer colours: each its own slot, kept while it is on the screen. 1 if the palette changed
static int fit_exact(void) {
    int changed = 0;
    if (!exact) {                          // (from an approximate palette: every slot free)
        for (int i = 0; i < 16; i++) {
            slot[i] = -1;
        }
        exact = true;
        changed = 1;
    }
    for (int i = 0; i < 16; i++) {         // slots whose colour has gone are free
        if (slot[i] >= 0 && hist[slot[i]] == 0) {
            slot[i] = -1;
        }
    }
    for (int c = 0; c < 256; c++) {
        if (hist[c] == 0 || (lut[c] < NOSLOT && slot[lut[c]] == c)) {
            continue;
        }
        int f = 0;
        while (slot[f] >= 0) {             // (there is a free one: at most 16 colours, each with at most one slot)
            f++;
        }
        slot[f] = c;
        lut[c] = f;
        rgb332(c, pal_rgb + f * 3);
        changed = 1;
    }
    memset(lut, NOSLOT, sizeof(lut));      // (a colour without a slot is found by the next copy)
    for (int i = 0; i < 16; i++) {
        if (slot[i] >= 0) {
            lut[slot[i]] = i;
        }
    }
    return changed;
}

// the squared distance of RGB332 colour c from a palette entry
static uint32_t dist(int c, const uint8_t *p) {
    uint8_t o[3];
    rgb332(c, o);
    int dr = o[0] - p[0], dg = o[1] - p[1], db = o[2] - p[2];
    return (uint32_t)(dr * dr * 3 + dg * dg * 4 + db * db * 2);
}

// how well a palette shows the picture: the counts times the distance to each colour's nearest entry; and lut made
// for it if make
static uint64_t fit_cost(const uint8_t *p, int make) {
    uint64_t cost = 0;
    for (int c = 0; c < 256; c++) {
        if (hist[c] == 0 && !make) {
            continue;
        }
        uint32_t best = UINT32_MAX;
        int bi = 0;
        for (int i = 0; i < 16; i++) {
            uint32_t d = dist(c, p + i * 3);
            if (d < best) {
                best = d;
                bi = i;
            }
        }
        cost += (uint64_t)best * hist[c];
        if (make) {
            lut[c] = bi;
        }
    }
    return cost;
}

// more than 16 colours: a median cut of the 256, weighted by their counts. 1 if the palette changed
static int fit_cut(void) {
    static uint8_t cols[256];
    int box_start[16], box_n[16], nbox = 1, n = 0;
    for (int c = 0; c < 256; c++) {
        if (hist[c]) {
            cols[n++] = c;
        }
    }
    box_start[0] = 0;
    box_n[0] = n;
    while (nbox < 16) {
        // the box with the widest channel (weighted by its pixels) is split along it, at its weighted median
        int bb = -1, bch = 0;
        uint64_t bscore = 0;
        for (int b = 0; b < nbox; b++) {
            if (box_n[b] < 2) {
                continue;
            }
            uint8_t lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0}, o[3];
            uint64_t wsum = 0;
            for (int k = 0; k < box_n[b]; k++) {
                int c = cols[box_start[b] + k];
                rgb332(c, o);
                for (int j = 0; j < 3; j++) {
                    lo[j] = o[j] < lo[j] ? o[j] : lo[j];
                    hi[j] = o[j] > hi[j] ? o[j] : hi[j];
                }
                wsum += hist[c];
            }
            for (int j = 0; j < 3; j++) {
                uint64_t score = (uint64_t)(hi[j] - lo[j]) * (j == 1 ? 4 : j == 0 ? 3 : 2) * wsum;
                if (score > bscore) {
                    bscore = score;
                    bb = b;
                    bch = j;
                }
            }
        }
        if (bb < 0) {
            break;
        }
        uint8_t *a = cols + box_start[bb];
        int m = box_n[bb];
        for (int i = 1; i < m; i++) {      // (insertion sort along the channel: at most 256)
            uint8_t v = a[i], ov[3], o2[3];
            rgb332(v, ov);
            int j = i - 1;
            while (j >= 0) {
                rgb332(a[j], o2);
                if (o2[bch] <= ov[bch]) {
                    break;
                }
                a[j + 1] = a[j];
                j--;
            }
            a[j + 1] = v;
        }
        uint64_t total = 0, acc = 0;
        for (int i = 0; i < m; i++) {
            total += hist[a[i]];
        }
        int split = 1;
        for (int i = 0; i < m - 1; i++) {
            acc += hist[a[i]];
            if (acc * 2 >= total) {
                split = i + 1;
                break;
            }
        }
        box_start[nbox] = box_start[bb] + split;
        box_n[nbox] = m - split;
        box_n[bb] = split;
        nbox++;
    }
    uint8_t p[16 * 3];
    memset(p, 0, sizeof(p));
    for (int b = 0; b < nbox; b++) {       // each box's colour: its pixels' mean
        uint64_t sum[3] = {0, 0, 0}, wsum = 0;
        uint8_t o[3];
        for (int k = 0; k < box_n[b]; k++) {
            int c = cols[box_start[b] + k];
            rgb332(c, o);
            for (int j = 0; j < 3; j++) {
                sum[j] += (uint64_t)o[j] * hist[c];
            }
            wsum += hist[c];
        }
        for (int j = 0; j < 3; j++) {
            p[b * 3 + j] = wsum ? (uint8_t)(sum[j] / wsum) : 0;
        }
    }
    if (exact || fit_cost(p, 0) * 10 < fit_cost(pal_rgb, 0) * 9) {   // (kept unless the new one is 10% better)
        memcpy(pal_rgb, p, sizeof(pal_rgb));
        fit_cost(pal_rgb, 1);
        exact = false;
        return 1;
    }
    return 0;
}

static void frame332(void) {
    uint32_t h[256];
    hist = h;
    int noslot = copy332(), changed = 0;
    uint32_t now = (uint32_t)cmm2->micros();
    if (fresh || (exact && noslot) || (!exact && now - last_cut >= RECUT_US)) {
        int n = count332();
        if (n <= 16) {
            changed = fit_exact();
        } else {
            last_cut = now;
            changed = fit_cut();
        }
        fresh = false;
    }
    if (changed) {
        copy332();                         // (the page with the new indices, then the colours from the next frame)
        set_palette();
    }
    hist = NULL;
}

// hdmi_fb onto the page, merging the layer (RGB320 and RGB320_8 while hdmi.layer() is on: a layer pixel wins unless
// it is the transparent colour)
static void copy_frame(void) {
    const uint8_t *s = hdmi_fb;
    int w = hdmi_w, h = hdmi_h;
    switch (kind) {
        case K_COPY8:
            if (hdmi_layer_on) {
                const uint8_t *l = hdmi_fb + hdmi_fb_bytes();
                uint8_t t = (uint8_t)hdmi_layer_transp;
                for (int y = 0; y < h; y++, s += w, l += w) {
                    uint8_t *d = page + y * video.pitch;
                    for (int x = 0; x < w; x++) {
                        d[x] = l[x] != t ? l[x] : s[x];
                    }
                }
            } else if (video.pitch == (uint32_t)w) {
                memcpy(page, s, (size_t)w * h);
            } else {
                for (int y = 0; y < h; y++, s += w) {
                    memcpy(page + y * video.pitch, s, w);
                }
            }
            break;
        case K_565:
            if (hdmi_layer_on) {
                const uint16_t *s16 = (const uint16_t *)s, *l = (const uint16_t *)(hdmi_fb + hdmi_fb_bytes());
                uint16_t t = hdmi_layer_transp;
                for (int y = 0; y < h; y++, s16 += w, l += w) {
                    uint16_t *d = (uint16_t *)(page + y * video.pitch);
                    for (int x = 0; x < w; x++) {
                        uint16_t v = l[x] != t ? l[x] : s16[x];
                        d[x] = ((v >> 1) & 0x7FE0) | (v & 0x1F);
                    }
                }
            } else {
                for (int y = 0; y < h; y++) {
                    const uint32_t *s32 = (const uint32_t *)(s + y * w * 2);
                    uint32_t *d = (uint32_t *)(page + y * video.pitch);
                    for (int x = 0; x < w / 2; x++) {
                        uint32_t v = s32[x];
                        d[x] = ((v >> 1) & 0x7FE07FE0u) | (v & 0x001F001Fu);
                    }
                }
            }
            break;
        case K_121:
            palette121();
            for (int y = 0; y < h; y++) {
                const uint8_t *r = s + y * (w / 2);
                uint8_t *d = video.fb + y * video.pitch;
                for (int x = 0; x < w / 2; x++) {
                    d[x] = (uint8_t)(r[x] >> 4 | r[x] << 4);
                }
            }
            break;
        case K_565_8: {                     // RGB320 on a panel: each pixel's top bits of red, green and blue
            const uint16_t *l = (const uint16_t *)(hdmi_fb + hdmi_fb_bytes());
            uint16_t t = hdmi_layer_transp;
            bool layer = hdmi_layer_on;
            for (int y = 0; y < h; y++) {
                const uint16_t *s16 = (const uint16_t *)s + y * w;
                uint8_t *d = page + y * video.pitch;
                for (int x = 0; x < w; x++) {
                    uint16_t v = s16[x];
                    if (layer && l[y * w + x] != t) {
                        v = l[y * w + x];
                    }
                    d[x] = (uint8_t)(((v >> 8) & 0xE0) | ((v >> 6) & 0x1C) | ((v >> 3) & 0x03));
                }
            }
            break;
        }
        default:                            // K_332
            frame332();
            break;
    }
}

// from the VM's hook and in_blanking(): a copy once a frame period has gone
void hdmi_pico_poll(void) {
    if (!hdmi_running || video.fb == NULL) {
        return;
    }
    uint32_t now = (uint32_t)cmm2->micros();
    if (now - last_copy >= period && now - last_end >= 2 * copy_us) {
        copy_frame();
        last_copy = now;
        last_end = (uint32_t)cmm2->micros();
        copy_us = last_end - now;
        copies++;
    }
}

void hdmi_backend_start(void) {
    int mode, depth;
    switch (hdmi_mode) {
        case HDMI_MODE_RGB320_8:
        case HDMI_MODE_RGB320S_8:
            mode = 5, depth = 8, kind = K_COPY8;
            break;
        case HDMI_MODE_RGB320:
        case HDMI_MODE_RGB512:
            mode = 4, depth = 16, kind = K_565;
            break;
        case HDMI_MODE_RGB640_4:
        case HDMI_MODE_RGB1024:
            mode = 3, depth = 4, kind = K_121;
            break;
        default:                            // RGB640
            mode = 3, depth = 4, kind = K_332;
            break;
    }
    video.fb = NULL;
    cmm2_video v;
    int r = cmm2->video_mode(mode, depth, &v);
    if (r < 0 && hdmi_mode == HDMI_MODE_RGB320) {   // (a panel has MODE 5 alone: RGB320 in its 256 colours)
        kind = K_565_8;
        r = cmm2->video_mode(5, 8, &v);
    }
    bool centred = hdmi_mode == HDMI_MODE_RGB320_8 || hdmi_mode == HDMI_MODE_RGB320;   // (on a larger MODE)
    if (r < 0 || (centred ? v.width < (uint32_t)hdmi_w || v.height < (uint32_t)hdmi_h
                          : v.width != (uint32_t)hdmi_w || v.height != (uint32_t)hdmi_h)) {
        hdmi_running = false;
        mp_raise_msg_varg(&mp_type_OSError, MP_ERROR_TEXT("the PicoMite can't show a %dx%d mode at its resolution"),
            hdmi_w, hdmi_h);
    }
    if (kind == K_COPY8 || kind == K_565_8) {
        palette332();
    }
    page = v.fb + (v.height - hdmi_h) / 2 * v.pitch + (v.width - hdmi_w) / 2 * (v.bpp / 8);
    for (int i = 0; i < 16; i++) {          // (MODE 3's colours set at the first copy)
        pal121[i] = -1;
        slot[i] = -1;
    }
    memset(lut, NOSLOT, sizeof(lut));
    exact = false;
    fresh = true;
    copy_us = 0;
    last_cut = (uint32_t)cmm2->micros() - RECUT_US;
    cmm2->con_screen(0);
    video = v;
    last_copy = last_end = (uint32_t)cmm2->micros() - period;
}

void hdmi_backend_stop(void) {
    video.fb = NULL;
    cmm2->con_screen(1);
}

void hdmi_backend_set_clock(uint32_t khz) {
    (void)khz;                              // (the PC3's system clock: the PicoMite's is OPTION CPUSPEED's)
}

bool hdmi_backend_in_blanking(void) {
    hdmi_pico_poll();
    uint32_t gap = 3 * copy_us > period ? 3 * copy_us : period;   // (the copies' own period)
    return (uint32_t)cmm2->micros() - last_copy < gap - BLANK_END_US;
}

bool hdmi_backend_stack_ok(void) {
    return true;
}

// _pmscreen: the PicoMite's page itself, for checking what is shown (a test's screenshot): page() is a memoryview of
// it (pitch * height bytes, empty while the display is off), info() its (MODE, width, height, pitch, bits a pixel),
// palette() MODE 3's 16 colours as RGB888 (RGB640 and the 16-colour modes), stats() (copies, the last copy's us,
// palette changes)
static mp_obj_t pmscreen_page(void) {
    return mp_obj_new_memoryview('B', video.fb ? video.pitch * video.height : 0, video.fb);
}
static MP_DEFINE_CONST_FUN_OBJ_0(pmscreen_page_obj, pmscreen_page);

static mp_obj_t pmscreen_info(void) {
    static const uint8_t mode_of[] = {5, 4, 3, 3, 5};   // (by kind)
    mp_obj_t t[5] = {
        MP_OBJ_NEW_SMALL_INT(video.fb ? mode_of[kind] : 0),
        MP_OBJ_NEW_SMALL_INT(video.width), MP_OBJ_NEW_SMALL_INT(video.height),
        MP_OBJ_NEW_SMALL_INT(video.pitch), MP_OBJ_NEW_SMALL_INT(video.bpp),
    };
    return mp_obj_new_tuple(5, t);
}
static MP_DEFINE_CONST_FUN_OBJ_0(pmscreen_info_obj, pmscreen_info);

static mp_obj_t pmscreen_palette(void) {
    mp_obj_t t[16];
    for (int i = 0; i < 16; i++) {
        uint8_t o[3];
        if (kind == K_121) {
            rgb332(pal121[i] < 0 ? 0 : pal121[i], o);
        } else {
            memcpy(o, pal_rgb + i * 3, 3);
        }
        t[i] = mp_obj_new_int(o[0] << 16 | o[1] << 8 | o[2]);
    }
    return mp_obj_new_tuple(16, t);
}
static MP_DEFINE_CONST_FUN_OBJ_0(pmscreen_palette_obj, pmscreen_palette);

static mp_obj_t pmscreen_stats(void) {
    mp_obj_t t[3] = {
        mp_obj_new_int_from_uint(copies), mp_obj_new_int_from_uint(copy_us), mp_obj_new_int_from_uint(pal_changes),
    };
    return mp_obj_new_tuple(3, t);
}
static MP_DEFINE_CONST_FUN_OBJ_0(pmscreen_stats_obj, pmscreen_stats);

static const mp_rom_map_elem_t pmscreen_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__pmscreen) },
    { MP_ROM_QSTR(MP_QSTR_page), MP_ROM_PTR(&pmscreen_page_obj) },
    { MP_ROM_QSTR(MP_QSTR_info), MP_ROM_PTR(&pmscreen_info_obj) },
    { MP_ROM_QSTR(MP_QSTR_palette), MP_ROM_PTR(&pmscreen_palette_obj) },
    { MP_ROM_QSTR(MP_QSTR_stats), MP_ROM_PTR(&pmscreen_stats_obj) },
};
static MP_DEFINE_CONST_DICT(pmscreen_module_globals, pmscreen_module_globals_table);

const mp_obj_module_t pmscreen_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&pmscreen_module_globals,
};

MP_REGISTER_MODULE(MP_QSTR__pmscreen, pmscreen_module);

#endif // MICROPY_HW_ENABLE_HDMI
