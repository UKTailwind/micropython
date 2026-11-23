/*
 * The hdmi module's display on the PicoMite: the back end of the Pico Computer 3's hdmi.c (ports/rp2, used
 * unchanged), as hdmi_rp2.c is on the PC3 and hdmi_cmm2.c on the Colour Maximite 2 (hdmi_priv.h has the contract).
 *
 * Each mode is shown on the PicoMite MODE of its size and depth, set through the loader's video_mode, and hdmi_fb
 * (in the program's own memory, the PSRAM) is put on the firmware's page about 60 times a second:
 *   RGB320_8  320x240 RGB332      MODE 5 (8 bits, MAP's palette made RGB332)   copied as it is
 *   RGB320    320x240 RGB565      MODE 4 (RGB555)                              each pixel's green bit dropped
 *   RGB640_4  640x480 RGB121      MODE 3 (4 bits)                              through a table of byte to byte (the
 *   RGB1024   1024x600 RGB121     MODE 3 at OPTION RESOLUTION 1024x600          PC3's left pixel is the high nibble,
 *                                                                               the PicoMite's the low; hdmi.palette()'s
 *                                                                               colours to MMBasic's 16)
 *   RGB512    512x300 RGB565      MODE 4 at OPTION RESOLUTION 1024x600
 *   RGB640    640x480 RGB332      MODE 3, each colour to the nearest of MMBasic's 16: the PicoMite has no 640x480 mode
 *                                 in 256 colours (its framebuffer is 150 KB, the mode needs 300 KB)
 * A mode whose MODE is another size at the PicoMite's resolution is refused (OSError).
 *
 * The PicoMite has no frame hook for a program: the copy is made by hdmi_pico_poll(), from the VM's hook (every 2
 * ms) and while hdmi.vsync() waits (its loop calls in_blanking() and the event hook), once a frame period has gone
 * since the last. in_blanking() is true from a copy until 1.5 ms before the next, so hdmi.vsync() returns as a picture
 * has been taken, and the program has the rest of the period to draw the next.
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

static cmm2_video video;                   // the PicoMite's page
static int kind;                           // how hdmi_fb is put there: one of these
enum { K_COPY8, K_565, K_121, K_332TO121 };
static uint32_t period = 16683;            // a frame at 60 Hz (us)
static volatile uint32_t last_copy;        // micros' low 32 bits at the last copy
static uint8_t lut332[256];                // an RGB332 colour to MMBasic's nearest RGB121 (K_121, K_332TO121)
static uint8_t lut[256];                   // K_121: a PC3 byte (two pixels) to a PicoMite byte

// MMBasic's RGB121 colour (bit 3 red, 2-1 green, 0 blue) nearest an RGB888 one: each channel by its own threshold
static uint8_t rgb121(uint32_t c) {
    int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
    return (uint8_t)((r >= 0x80) << 3 | ((g + 0x2A) / 0x55 > 3 ? 3 : (g + 0x2A) / 0x55) << 1 | (b >= 0x80));
}

static void make_lut332(void) {
    for (int i = 0; i < 256; i++) {
        int r = (i >> 5) & 7, g = (i >> 2) & 7, b = i & 3;
        lut332[i] = rgb121((uint32_t)(r * 255 / 7) << 16 | (uint32_t)(g * 255 / 7) << 8 | (uint32_t)(b * 255 / 3));
    }
}

// the RGB121 modes: hdmi_map256 (hdmi.c) is each byte's two pixels in RGB332 through hdmi.palette()'s colours, the
// left in its low byte; made each frame (256 entries), so a palette change shows at once
static void make_lut121(void) {
    for (int b = 0; b < 256; b++) {
        uint16_t m = hdmi_map256[b];
        lut[b] = (uint8_t)(lut332[m & 0xFF] | lut332[m >> 8] << 4);   // (the PicoMite's left pixel is the low nibble)
    }
}

// RGB332 as the PC3's monitor shows it (hdmi_sdl.c's map332), for MODE 5
static void palette332(void) {
    static uint8_t rgb[256 * 3];
    for (int i = 0; i < 256; i++) {
        int r = (i >> 5) & 7, g = (i >> 2) & 7, b = i & 3;
        rgb[i * 3] = r * 255 / 7;
        rgb[i * 3 + 1] = g * 255 / 7;
        rgb[i * 3 + 2] = b * 255 / 3;
    }
    cmm2->video_palette(0, 256, rgb);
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
                    uint8_t *d = video.fb + y * video.pitch;
                    for (int x = 0; x < w; x++) {
                        d[x] = l[x] != t ? l[x] : s[x];
                    }
                }
            } else if (video.pitch == (uint32_t)w) {
                memcpy(video.fb, s, (size_t)w * h);
            } else {
                for (int y = 0; y < h; y++, s += w) {
                    memcpy(video.fb + y * video.pitch, s, w);
                }
            }
            break;
        case K_565:
            if (hdmi_layer_on) {
                const uint16_t *s16 = (const uint16_t *)s, *l = (const uint16_t *)(hdmi_fb + hdmi_fb_bytes());
                uint16_t t = hdmi_layer_transp;
                for (int y = 0; y < h; y++, s16 += w, l += w) {
                    uint16_t *d = (uint16_t *)(video.fb + y * video.pitch);
                    for (int x = 0; x < w; x++) {
                        uint16_t v = l[x] != t ? l[x] : s16[x];
                        d[x] = ((v >> 1) & 0x7FE0) | (v & 0x1F);
                    }
                }
            } else {
                for (int y = 0; y < h; y++) {
                    const uint32_t *s32 = (const uint32_t *)(s + y * w * 2);
                    uint32_t *d = (uint32_t *)(video.fb + y * video.pitch);
                    for (int x = 0; x < w / 2; x++) {
                        uint32_t v = s32[x];
                        d[x] = ((v >> 1) & 0x7FE07FE0u) | (v & 0x001F001Fu);
                    }
                }
            }
            break;
        case K_121:
            make_lut121();
            for (int y = 0; y < h; y++) {
                const uint8_t *r = s + y * (w / 2);
                uint8_t *d = video.fb + y * video.pitch;
                for (int x = 0; x < w / 2; x++) {
                    d[x] = lut[r[x]];
                }
            }
            break;
        default:                            // K_332TO121
            for (int y = 0; y < h; y++) {
                const uint8_t *r = s + y * w;
                uint8_t *d = video.fb + y * video.pitch;
                for (int x = 0; x < w / 2; x++) {
                    d[x] = (uint8_t)(lut332[r[2 * x]] | lut332[r[2 * x + 1]] << 4);
                }
            }
            break;
    }
}

// from the VM's hook and in_blanking(): a copy once a frame period has gone
void hdmi_pico_poll(void) {
    if (!hdmi_running || video.fb == NULL) {
        return;
    }
    uint32_t now = (uint32_t)cmm2->micros();
    if (now - last_copy >= period) {
        copy_frame();
        last_copy = now;
    }
}

void hdmi_backend_start(void) {
    int mode, depth;
    switch (hdmi_mode) {
        case HDMI_MODE_RGB320_8:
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
            mode = 3, depth = 4, kind = K_332TO121;
            break;
    }
    video.fb = NULL;
    cmm2_video v;
    if (cmm2->video_mode(mode, depth, &v) < 0 || v.width != (uint32_t)hdmi_w || v.height != (uint32_t)hdmi_h) {
        hdmi_running = false;
        mp_raise_msg_varg(&mp_type_OSError, MP_ERROR_TEXT("the PicoMite can't show a %dx%d mode at its resolution"),
            hdmi_w, hdmi_h);
    }
    if (kind == K_COPY8) {
        palette332();
    }
    make_lut332();
    cmm2->con_screen(0);
    video = v;
    last_copy = (uint32_t)cmm2->micros() - period;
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
    return (uint32_t)cmm2->micros() - last_copy < period - BLANK_END_US;
}

bool hdmi_backend_stack_ok(void) {
    return true;
}

// _pmscreen: the PicoMite's page itself, for checking what is shown (a test's screenshot): page() is a memoryview of
// it (pitch * height bytes, empty while the display is off), info() its (MODE, width, height, pitch, bits a pixel)
static mp_obj_t pmscreen_page(void) {
    return mp_obj_new_memoryview('B', video.fb ? video.pitch * video.height : 0, video.fb);
}
static MP_DEFINE_CONST_FUN_OBJ_0(pmscreen_page_obj, pmscreen_page);

static mp_obj_t pmscreen_info(void) {
    static const uint8_t mode_of[] = {5, 4, 3, 3};      // (by kind: K_COPY8, K_565, K_121, K_332TO121)
    mp_obj_t t[5] = {
        MP_OBJ_NEW_SMALL_INT(video.fb ? mode_of[kind] : 0),
        MP_OBJ_NEW_SMALL_INT(video.width), MP_OBJ_NEW_SMALL_INT(video.height),
        MP_OBJ_NEW_SMALL_INT(video.pitch), MP_OBJ_NEW_SMALL_INT(video.bpp),
    };
    return mp_obj_new_tuple(5, t);
}
static MP_DEFINE_CONST_FUN_OBJ_0(pmscreen_info_obj, pmscreen_info);

static const mp_rom_map_elem_t pmscreen_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR__pmscreen) },
    { MP_ROM_QSTR(MP_QSTR_page), MP_ROM_PTR(&pmscreen_page_obj) },
    { MP_ROM_QSTR(MP_QSTR_info), MP_ROM_PTR(&pmscreen_info_obj) },
};
static MP_DEFINE_CONST_DICT(pmscreen_module_globals, pmscreen_module_globals_table);

const mp_obj_module_t pmscreen_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&pmscreen_module_globals,
};

MP_REGISTER_MODULE(MP_QSTR__pmscreen, pmscreen_module);

#endif // MICROPY_HW_ENABLE_HDMI
