/*
 * MicroPython for the PicoMite (a loadable program on the PicoMite's V8 firmware, the PC3 build): the configuration.
 * The CMM2 port's (ports/cmm2), less what the PicoMite's loader does not give a program yet.
 *
 * The MIT License (MIT), as MicroPython.
 */
#include <stdint.h>
#include <alloca.h>

// A full Python: the features rp2 has, less the hardware this port has no access to yet.
#define MICROPY_CONFIG_ROM_LEVEL                (MICROPY_CONFIG_ROM_LEVEL_EXTRA_FEATURES)

#define MICROPY_HW_BOARD_NAME                   "PicoMite"
#define MICROPY_HW_MCU_NAME                     "RP2350"
#define MICROPY_PY_SYS_PLATFORM                 "picomite"

// the Pico Computer 3's modules, on PicoMite and CMM2 back ends: hdmi (hdmi_pico.c), keyboard (the CMM2 port's
// kbd_cmm2.c: the console's keys, and KEYDOWN) and mouse (its mouse_cmm2.c)
#define MICROPY_HW_ENABLE_HDMI                  (1)
#define MICROPY_HW_HDMI_RGB320S                 (1)   // hdmi.RGB320S_8: a 320x320 panel's mode (the PicoCalc's)
#define MICROPY_HW_USB_HOST                     (1)
#define MICROPY_PY_OS_DUPTERM                   (1)   // (pcconsole's on-screen console)
#define MICROPY_PERSISTENT_CODE_LOAD            (1)   // (.mpy files, and the frozen modules to come)

// memory and the compiler
#define MICROPY_ENABLE_GC                       (1)
#define MICROPY_ENABLE_FINALISER                (1)
#define MICROPY_STACK_CHECK                     (1)
#define MICROPY_STACK_CHECK_MARGIN              (1024)   // (PSPLIM below that: an overflow is a fault)
#define MICROPY_ALLOC_PATH_MAX                  (256)
#define MICROPY_GC_ALLOC_THRESHOLD              (0)
#define MICROPY_LONGINT_IMPL                    (MICROPY_LONGINT_IMPL_MPZ)
#define MICROPY_FLOAT_IMPL                      (MICROPY_FLOAT_IMPL_DOUBLE)   // (as the PC3's own MicroPython)
#define MICROPY_ENABLE_SOURCE_LINE              (1)
#define MICROPY_ERROR_REPORTING                 (MICROPY_ERROR_REPORTING_NORMAL)
#define MICROPY_KBD_EXCEPTION                   (1)
#define MICROPY_HELPER_REPL                     (1)
#define MICROPY_REPL_AUTO_INDENT                (1)
#define MICROPY_REPL_EMACS_KEYS                 (1)
#define MICROPY_ENABLE_SCHEDULER                (1)
#define MICROPY_SCHEDULER_DEPTH                 (8)
#define MICROPY_MODULE_BUILTIN_SUBPACKAGES      (1)

// @micropython.native, @micropython.viper and @micropython.asm_thumb, as rp2 has them. The code is put in the GC
// heap in the PSRAM, from which the program itself runs, through the same XIP cache: pm_commit_exec (mphalport.c)
// only has to let the writes finish (the M33 has no caches of its own).
#define MICROPY_EMIT_THUMB                      (1)
#define MICROPY_EMIT_INLINE_THUMB               (1)
#define MICROPY_MAKE_POINTER_CALLABLE(p)        ((void *)((uintptr_t)(p) | 1))   // (Thumb code: bit 0 set, as rp2)
#define MP_PLAT_COMMIT_EXEC(buf, len, reloc)    pm_commit_exec((buf), (len), (reloc))
#define MICROPY_PERSISTENT_CODE_TRACK_FUN_DATA  (1)
#define MICROPY_PERSISTENT_CODE_TRACK_BSS_RODATA (0)
void *pm_commit_exec(void *buf, unsigned int len, void *reloc);

// files: the loader's file services (the CMM2 port's vfs_cmm2.c): A: (the flash), B: (the SD card), C: (USB)
#define MICROPY_VFS                             (1)
#define MICROPY_READER_VFS                      (1)
#define MICROPY_PY_OS                           (1)
#define MICROPY_PY_OS_UNAME                     (1)
#define MICROPY_PY_OS_URANDOM                   (1)   // (the ring oscillator's random bit: mphalport.c)
#define MICROPY_PY_OS_STATVFS                   (0)
#define MICROPY_PY_IO                           (1)
#define MICROPY_PY_SYS_STDFILES                 (1)
#define MICROPY_PY_SYS_EXIT                     (1)

// time: MMBasic's clock (DATE$ and TIME$) and its microsecond timer
#define MICROPY_PY_TIME                         (1)
#define MICROPY_PY_TIME_GMTIME_LOCALTIME_MKTIME (1)
#define MICROPY_PY_TIME_TIME_TIME_NS            (1)
#define MICROPY_PY_TIME_INCLUDEFILE             "ports/cmm2/modtime.c"

// machine: what a loadable program can do (reset is back to MMBasic). I/O by the PicoMite's GP numbers through the
// loader's I/O services, with rp2's pins: Pin (machine_pin_pico.c), ADC (the CMM2 port's: ADC(n) is GP40+n, as on the
// PC3's RP2350B), PWM on any GP, UART, I2C and SPI on the pins given (bus_pins) or rp2's; I2S on the sound stream (the
// CMM2 port's machine_i2s_cmm2.c)
#define MICROPY_PY_MACHINE                      (1)
#define MICROPY_PY_MACHINE_INCLUDEFILE          "ports/picomite/modmachine.c"
#define MICROPY_PY_MACHINE_RESET                (1)
#define MICROPY_PY_MACHINE_BARE_METAL_FUNCS     (1)
#define MICROPY_PY_MACHINE_PIN_BASE             (0)
#define MICROPY_PY_MACHINE_PULSE                (1)
#define MICROPY_PY_MACHINE_I2C                  (1)
#define MICROPY_PY_MACHINE_SOFTI2C              (1)
#define MICROPY_PY_MACHINE_SPI                  (1)
#define MICROPY_PY_MACHINE_SOFTSPI              (1)
#define MICROPY_PY_MACHINE_ADC                  (1)
#define MICROPY_PY_MACHINE_ADC_INCLUDEFILE      "ports/cmm2/machine_adc.c"
#define MICROPY_PY_MACHINE_ADC_READ_UV          (1)
#define MICROPY_PY_MACHINE_PWM                  (1)
#define MICROPY_PY_MACHINE_PWM_INCLUDEFILE      "ports/picomite/machine_pwm_pico.c"
#define MICROPY_PY_MACHINE_UART                 (1)
#define MICROPY_PY_MACHINE_UART_INCLUDEFILE     "ports/picomite/machine_uart_pico.c"
#define MICROPY_PY_MACHINE_TIMER                (1)   // (soft timers, run from the VM's hook)
#define MICROPY_PY_MACHINE_WDT                  (1)   // (MMBasic's WATCHDOG: machine_wdt_pico.c)
#define MICROPY_PY_MACHINE_WDT_INCLUDEFILE      "ports/picomite/machine_wdt_pico.c"
#define MICROPY_PY_PENDSV_ENTER                 (void)0   // (their handler is the VM's hook's, not an
#define MICROPY_PY_PENDSV_EXIT                  (void)0   // interrupt's: nothing to hold off)
#define MICROPY_PY_MACHINE_EXTRA_GLOBALS \
    { MP_ROM_QSTR(MP_QSTR_Timer), MP_ROM_PTR(&machine_timer_type) }, \
    { MP_ROM_QSTR(MP_QSTR_I2S), MP_ROM_PTR(&machine_i2s_type) }, \
    { MP_ROM_QSTR(MP_QSTR_Pin), MP_ROM_PTR(&machine_pin_type) }, \
    { MP_ROM_QSTR(MP_QSTR_RTC), MP_ROM_PTR(&machine_rtc_type) },

#define MICROPY_PY_RANDOM_SEED_INIT_FUNC        (pm_random_seed())
#define MICROPY_PY_SELECT                       (1)
#define MICROPY_PY_THREAD                       (0)

// the network: socket (the CMM2 port's modsocket_cmm2.c) on the firmware's Wi-Fi and lwIP (the loader's net_ and
// sock_ services), the network module's WLAN (modules/network.py), and tls on mbedTLS (the Makefile's MICROPY_PY_SSL
// and MICROPY_SSL_MBEDTLS, which define them for the compiler), as rp2 has them
#define MICROPY_TRACKED_ALLOC                   (1)   // (mbedTLS's allocations)
#define MICROPY_PY_SOCKET                       (1)

// Ctrl-C (the loader's break_take) and the USB keyboard are seen to every so many VM steps, and while waiting
#define MICROPY_VM_HOOK_COUNT                   (64)
#define MICROPY_VM_HOOK_INIT                    static unsigned int vm_hook_divisor = MICROPY_VM_HOOK_COUNT;
#define MICROPY_VM_HOOK_POLL                    if (--vm_hook_divisor == 0) { \
        vm_hook_divisor = MICROPY_VM_HOOK_COUNT; \
        pm_vm_poll(); \
}
#define MICROPY_VM_HOOK_LOOP                    MICROPY_VM_HOOK_POLL
#define MICROPY_VM_HOOK_RETURN                  MICROPY_VM_HOOK_POLL
#define MICROPY_INTERNAL_EVENT_HOOK             do { pm_vm_poll(); } while (0)

void pm_vm_poll(void);
uint32_t pm_random_seed(void);

#define MP_SSIZE_MAX                            (0x7fffffff)
typedef intptr_t mp_off_t;

#define MP_STATE_PORT                           MP_STATE_VM
