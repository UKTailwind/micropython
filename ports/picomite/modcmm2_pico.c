/*
 * The cmm2 module on the PicoMite: the Colour Maximite 2 port's names (its modcmm2.c), for what only the firmware does,
 * through the loader's services: the Wi-Fi for the network module (modules/network.py), and the clock for ds3231 and
 * machine.RTC. The CMM2's basic() and evaluate() are not here: the PicoMite's loader does not run BASIC for a program.
 *
 *   cmm2.net_poll() -> 0 no Wi-Fi here, 1 not joined, 2 joined (with an address)
 *   cmm2.net_join(ssid, password) -> 0, or the negative errno (-13 a wrong password, -110 timed out, -113 not joined)
 *   cmm2.net_leave(); cmm2.ifconfig() -> (address, mask, gateway, DNS server)
 *   cmm2.settime(y, mo, d, h, mi, s) -> True if the RTC was set too, False if there is none (the clock alone)
 *
 * The MIT License (MIT), as MicroPython.
 */
#include <string.h>
#include <stdio.h>
#include "py/runtime.h"
#include "cmm2.h"
#include "modcmm2.h"

// the clock (and the RTC) set: for ds3231.settime and machine.RTC
bool pm_settime(const int t[6]) {
    int r = cmm2->datetime_set(t);
    if (r < 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("bad date or time (the year 2000-2099)"));
    }
    return r == 0;
}

static mp_obj_t mod_cmm2_settime(size_t n_args, const mp_obj_t *args) {
    int t[6];
    for (int i = 0; i < 6; i++) {
        t[i] = mp_obj_get_int(args[i]);
    }
    return mp_obj_new_bool(pm_settime(t));
}
static MP_DEFINE_CONST_FUN_OBJ_VAR_BETWEEN(mod_cmm2_settime_obj, 6, 6, mod_cmm2_settime);

static mp_obj_t mod_cmm2_net_poll(void) {
    cmm2_net_used = true;
    return MP_OBJ_NEW_SMALL_INT(cmm2->net_poll());
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_cmm2_net_poll_obj, mod_cmm2_net_poll);

static mp_obj_t mod_cmm2_net_join(mp_obj_t ssid, mp_obj_t password) {
    cmm2_net_check();
    return MP_OBJ_NEW_SMALL_INT(cmm2->net_join(mp_obj_str_get_str(ssid),
        password == mp_const_none ? "" : mp_obj_str_get_str(password)));
}
static MP_DEFINE_CONST_FUN_OBJ_2(mod_cmm2_net_join_obj, mod_cmm2_net_join);

static mp_obj_t mod_cmm2_net_leave(void) {
    cmm2_net_check();
    cmm2->net_leave();
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_cmm2_net_leave_obj, mod_cmm2_net_leave);

static mp_obj_t mod_cmm2_ifconfig(void) {
    cmm2_net_check();
    uint8_t a[16];
    cmm2->net_ifconfig(a);
    mp_obj_t t[4];
    for (int i = 0; i < 4; i++) {
        char s[16];
        snprintf(s, sizeof(s), "%u.%u.%u.%u", a[i * 4], a[i * 4 + 1], a[i * 4 + 2], a[i * 4 + 3]);
        t[i] = mp_obj_new_str_from_cstr(s);
    }
    return mp_obj_new_tuple(4, t);
}
static MP_DEFINE_CONST_FUN_OBJ_0(mod_cmm2_ifconfig_obj, mod_cmm2_ifconfig);

static const mp_rom_map_elem_t cmm2_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_cmm2) },
    { MP_ROM_QSTR(MP_QSTR_net_poll), MP_ROM_PTR(&mod_cmm2_net_poll_obj) },
    { MP_ROM_QSTR(MP_QSTR_net_join), MP_ROM_PTR(&mod_cmm2_net_join_obj) },
    { MP_ROM_QSTR(MP_QSTR_net_leave), MP_ROM_PTR(&mod_cmm2_net_leave_obj) },
    { MP_ROM_QSTR(MP_QSTR_ifconfig), MP_ROM_PTR(&mod_cmm2_ifconfig_obj) },
    { MP_ROM_QSTR(MP_QSTR_settime), MP_ROM_PTR(&mod_cmm2_settime_obj) },
};
static MP_DEFINE_CONST_DICT(cmm2_module_globals, cmm2_module_globals_table);

const mp_obj_module_t cmm2_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&cmm2_module_globals,
};

MP_REGISTER_MODULE(MP_QSTR_cmm2, cmm2_module);
