/*
 * MicroPython for the PicoMite: the machine module's port functions (included by extmod/modmachine.c). reset() goes
 * back to MMBasic, freq() is the PicoMite's clock (OPTION CPUSPEED's, which a program does not change).
 *
 * The MIT License (MIT), as MicroPython.
 */
#include "py/mphal.h"
#include "cmm2.h"
#include "modcmm2.h"

static void mp_machine_idle(void) {
    mp_event_handle_nowait();
    cmm2->delay_us(100);
}

MP_NORETURN static void mp_machine_reset(void) {
    if (cmm2_wdt_ms) {              // (machine.WDT's WATCHDOG stopped, as a PC3's reset stops its watchdog)
        cmm2->watchdog(0);
        cmm2_wdt_ms = 0;
    }
    cmm2->leave(0);                 // back to MMBasic, which puts its screen back
    for (;;) {
    }
}

static mp_int_t mp_machine_reset_cause(void) {
    return 0;
}

// the RP2350's chip ID, OTP rows CHIPID0-3 (0x000-0x003) through the ECC read window (16 bits a row): CHIPID3's high
// byte first
static mp_obj_t mp_machine_unique_id(void) {
    const volatile uint16_t *otp = (const volatile uint16_t *)0x40130000;   // OTP_DATA_BASE
    uint8_t id[8];
    for (int i = 0; i < 4; i++) {
        uint16_t w = otp[3 - i];
        id[i * 2] = w >> 8;
        id[i * 2 + 1] = w;
    }
    return mp_obj_new_bytes(id, 8);
}

static mp_obj_t mp_machine_get_freq(void) {
    return mp_obj_new_int_from_uint(cmm2->cpu_hz());
}

static void mp_machine_set_freq(size_t n_args, const mp_obj_t *args) {
    (void)n_args;
    (void)args;
    mp_raise_NotImplementedError(MP_ERROR_TEXT("the clock is MMBasic's (OPTION CPUSPEED)"));
}

static void mp_machine_lightsleep(size_t n_args, const mp_obj_t *args) {
    if (n_args > 0) {
        mp_hal_delay_ms(mp_obj_get_int(args[0]));
    }
}

MP_NORETURN static void mp_machine_deepsleep(size_t n_args, const mp_obj_t *args) {
    mp_machine_lightsleep(n_args, args);
    mp_machine_reset();
}
