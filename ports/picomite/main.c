/*
 * MicroPython for the PicoMite (the PC3 build of V8): a loadable program on the PicoMite's firmware. The CMM2 port's
 * main.c (ports/cmm2), with the PicoMite's drives and stack.
 *
 *   RUN "micropython.app"              boot.py and main.py (if they are in A:'s root), then the REPL
 *   RUN "micropython.app", "script.py" the script, then back to MMBasic
 *
 * The heap is the one the firmware lends a program (the PSRAM's, less the program): all but newlib's share of it is
 * the GC's. The stack is the loader's, from the SRAM heap (the Makefile's PM_STACK).
 * The drives are mounted as the Pico Computer 3 has them: A: (the flash) at /, the SD card (B:) at /sd, the USB drive
 * (C:) at /usb when there is one. Python's current directory starts as MMBasic's (CWD$), so a script named after
 * RUN's comma is found as MMBasic would find it. Ctrl-D at the prompt is a soft reset, as on every MicroPython board;
 * machine.reset() goes back to MMBasic.
 *
 * The MIT License (MIT), as MicroPython.
 */
#include <stdio.h>
#include <string.h>
#include "py/builtin.h"
#include "py/compile.h"
#include "py/runtime.h"
#include "py/repl.h"
#include "py/gc.h"
#include "py/cstack.h"
#include "py/mperrno.h"
#include "py/mphal.h"
#include "extmod/vfs.h"
#include "shared/readline/readline.h"
#include "shared/runtime/gchelper.h"
#include "shared/runtime/pyexec.h"
#include "shared/runtime/softtimer.h"
#include "cmm2.h"
#include "cmm2io.h"
#include "modcmm2.h"
#include "vfs_cmm2.h"

extern void cmm2_i2s_deinit_all(void);      // (the CMM2 port's machine_i2s_cmm2.c)

// SQLite's pool (the CMM2 port's cmm2_sqlite.h): 1 MB of the GC heap, set aside when MicroPython starts (and after
// each soft reset), in one piece, and handed to usqlite when its first connect() asks for it: the Makefile points
// usqlite_mem.c's one m_malloc_maybe() here. Taken at that moment, as usqlite does on a PC3, it could not be found
// after a long session, when the heap's live objects are scattered through it (the CMM2 port found it so). It stays
// in the GC heap, as usqlite has it, so the GC still sees what SQLite's memory refers to.
int cmm2_sqlite_pool = 0x100000;
MP_REGISTER_ROOT_POINTER(void *cmm2_sqlite_pool_mem);

void *cmm2_sqlite_pool_take(size_t n) {
    void *p = MP_STATE_PORT(cmm2_sqlite_pool_mem);
    if (p != NULL && n <= (size_t)cmm2_sqlite_pool) {
        return p;                           // (kept in the root as well: usqlite may ask again after a re-import)
    }
    return m_malloc_maybe(n);
}

static void mount(const char *drive, qstr point) {
    mp_obj_t vfs = mp_vfs_cmm2_new(drive);
    mp_obj_t args[2] = { vfs, MP_OBJ_NEW_QSTR(point) };
    mp_vfs_mount(2, args, (mp_map_t *)&mp_const_empty_map);
}

static bool have_sd, have_usb;

static void mount_drives(void) {
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        cmm2_stat st;
        mount("A:", MP_QSTR__slash_);
        have_sd = cmm2->file_stat("B:/", &st) == 0;
        if (have_sd) {
            mount("B:", MP_QSTR__slash_sd);
        }
        have_usb = cmm2->file_stat("C:/", &st) == 0;
        if (have_usb) {
            mount("C:", MP_QSTR__slash_usb);
        }
        mp_vfs_chdir(MP_OBJ_NEW_QSTR(MP_QSTR__slash_));
        nlr_pop();
    } else {
        mp_printf(&mp_plat_print, "MPY: the drives could not be mounted\n");
        mp_obj_print_exception(&mp_plat_print, MP_OBJ_FROM_PTR(nlr.ret_val));
    }
}

// Python's current directory made MMBasic's (CWD$: "B:/GAMES" is /sd/GAMES); left as it is if that drive is not
// mounted
static void chdir_basic(void) {
    char cwd[MICROPY_ALLOC_PATH_MAX], path[MICROPY_ALLOC_PATH_MAX + 8];
    if (cmm2->dir_current(cwd, sizeof(cwd)) != 0 || cwd[1] != ':') {
        return;
    }
    char d = cwd[0] & ~0x20;
    const char *rest = cwd[2] == '/' ? cwd + 2 : "/";
    if (d == 'A') {
        snprintf(path, sizeof(path), "%s", rest);
    } else if ((d == 'B' && have_sd) || (d == 'C' && have_usb)) {
        snprintf(path, sizeof(path), "%s%s", d == 'B' ? "/sd" : "/usb", strcmp(rest, "/") ? rest : "");
    } else {
        return;
    }
    nlr_buf_t nlr;
    if (nlr_push(&nlr) == 0) {
        mp_vfs_chdir(mp_obj_new_str_from_cstr(path));
        nlr_pop();
    }
}

int main(int argc, char **argv) {
    // the stack: the loader's, PM_STACK_SIZE long, of which crt0 and this frame have used a little
    mp_cstack_init_with_sp_here(PM_STACK_SIZE - 1024);

    // the GC heap: the loader's heap but for newlib's share (the sound decoders' blocks are its main use)
    uint32_t heap_size = cmm2_start->heap_size - 512 * 1024;
    char *heap = cmm2_heap_take(heap_size);
    if (heap == NULL) {
        printf("MPY: no room for the heap\n");
        return 1;
    }
    gc_init(heap, heap + heap_size);

    for (;;) {
        mp_init();
        MP_STATE_PORT(cmm2_sqlite_pool_mem) = m_malloc_maybe(cmm2_sqlite_pool);   // (first, while the heap is empty)
        mp_obj_list_append(mp_sys_path, MP_OBJ_NEW_QSTR(MP_QSTR__slash_lib));
        readline_init0();
        mount_drives();
        soft_timer_init();
        // the PicoMite's start-up (modules/_boot.py, frozen): the PC3's libraries ready at the REPL, the display and
        // the on-screen console up
        pyexec_frozen_module("_boot.py", false);

        if (argc > 1) {
            // a script named after RUN's comma: run it, then back to MMBasic
            chdir_basic();
            int ret = pyexec_file(argv[1]);
            if (cmm2_wdt_ms) {              // (machine.WDT's WATCHDOG stopped: MMBasic goes on)
                cmm2->watchdog(0);
                cmm2_wdt_ms = 0;
            }
            soft_timer_deinit();
            cmm2_i2s_deinit_all();
            cmm2_io_reset();
            gc_sweep_all();
            mp_deinit();
            return ret ? 0 : 1;
        }

        int ret = pyexec_file_if_exists("boot.py");
        if (ret & PYEXEC_FORCED_EXIT) {
            goto soft_reset_exit;
        }
        if (pyexec_mode_kind == PYEXEC_MODE_FRIENDLY_REPL && ret != 0) {
            ret = pyexec_file_if_exists("main.py");
            if (ret & PYEXEC_FORCED_EXIT) {
                goto soft_reset_exit;
            }
        }
        chdir_basic();

        for (;;) {
            if (pyexec_mode_kind == PYEXEC_MODE_RAW_REPL) {
                if (pyexec_raw_repl() != 0) {
                    break;
                }
            } else {
                if (pyexec_friendly_repl() != 0) {
                    break;
                }
            }
        }

    soft_reset_exit:
        mp_printf(MP_PYTHON_PRINTER, "MPY: soft reboot\n");
        soft_timer_deinit();
        cmm2_i2s_deinit_all();              // (the sound's fill reads the heap)
        cmm2_io_reset();                    // (pins let go; the tables of objects emptied)
        gc_sweep_all();
        mp_deinit();
    }
}

void gc_collect(void) {
    gc_collect_start();
    gc_helper_collect_regs_and_stack();
    gc_collect_end();
}

void nlr_jump_fail(void *val) {
    printf("MPY: FATAL: uncaught exception %p\n", val);
    cmm2->leave(1);
    for (;;) {
    }
}

#ifndef NDEBUG
void MP_WEAK __assert_func(const char *file, int line, const char *func, const char *expr) {
    printf("Assertion '%s' failed, at file %s:%d\n", expr, file, line);
    cmm2->leave(1);
    for (;;) {
    }
}
#endif
