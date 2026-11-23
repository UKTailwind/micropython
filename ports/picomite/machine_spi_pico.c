/*
 * machine.SPI on the PicoMite: the CMM2 port's machine_spi_cmm2.c, with the pins rp2 takes. SPI(0) is MMBasic's SPI
 * (the RP2350's SPI0), SPI(1) its SPI2 (SPI1), on sck, mosi and miso if given (the loader's bus_pins: the firmware's
 * SETPIN judges them), else rp2's defaults (SPI(0) GP6/7/4, SPI(1) GP10/11/8). A bus MMBasic has open already (the
 * system's: the SD card's, on the PC3) is used as it is. 8 bits, MSB first, the baud rate as MMBasic's SPI OPEN takes
 * it (the nearest divider of the port's clock).
 *
 * The MIT License (MIT), as MicroPython.
 */
#include "py/runtime.h"
#include "py/mperrno.h"
#include "extmod/modmachine.h"
#include "cmm2.h"
#include "pmio.h"

typedef struct _machine_spi_obj_t {
    mp_obj_base_t base;
    uint8_t bus;
    uint8_t polarity, phase;
    uint8_t sck, mosi, miso;
    bool open;
    uint32_t baudrate;
} machine_spi_obj_t;

// another object took one of its pins (cmm2io.h): the bus closed; SPI(n) or init() opens it again
static void machine_spi_release(mp_obj_t o) {
    machine_spi_obj_t *self = MP_OBJ_TO_PTR(o);
    if (self->open) {
        cmm2->spi_close(self->bus);
        self->open = false;
    }
}

static void machine_spi_print(const mp_print_t *print, mp_obj_t self_in, mp_print_kind_t kind) {
    machine_spi_obj_t *self = MP_OBJ_TO_PTR(self_in);
    mp_printf(print, "SPI(%u, baudrate=%u, polarity=%u, phase=%u, bits=8, sck=GP%u, mosi=GP%u, miso=GP%u)",
        self->bus, (unsigned)self->baudrate, self->polarity, self->phase, self->sck, self->mosi, self->miso);
}

static void machine_spi_open(machine_spi_obj_t *self) {
    if (self->open) {
        cmm2->spi_close(self->bus);
        self->open = false;
    }
    cmm2_gp_claim(self->sck, MP_OBJ_FROM_PTR(self), machine_spi_release);
    cmm2_gp_claim(self->mosi, MP_OBJ_FROM_PTR(self), machine_spi_release);
    cmm2_gp_claim(self->miso, MP_OBJ_FROM_PTR(self), machine_spi_release);
    pm_bus_pins(PM_BUS_SPI, self->bus, self->miso, self->mosi, self->sck);
    cmm2_io_check(cmm2->spi_open(self->bus, self->baudrate, self->polarity << 1 | self->phase), -1);
    self->open = true;
}

enum { ARG_id, ARG_baudrate, ARG_polarity, ARG_phase, ARG_bits, ARG_firstbit, ARG_sck, ARG_mosi, ARG_miso };
static const mp_arg_t machine_spi_args[] = {
    { MP_QSTR_id, MP_ARG_INT, {.u_int = 0} },
    { MP_QSTR_baudrate, MP_ARG_INT, {.u_int = -1} },
    { MP_QSTR_polarity, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = -1} },
    { MP_QSTR_phase, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = -1} },
    { MP_QSTR_bits, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 8} },
    { MP_QSTR_firstbit, MP_ARG_KW_ONLY | MP_ARG_INT, {.u_int = 0} },
    { MP_QSTR_sck, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
    { MP_QSTR_mosi, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
    { MP_QSTR_miso, MP_ARG_KW_ONLY | MP_ARG_OBJ, {.u_rom_obj = MP_ROM_NONE} },
};

static void machine_spi_set(machine_spi_obj_t *self, mp_arg_val_t *args) {
    if (args[ARG_baudrate].u_int > 0) {
        self->baudrate = args[ARG_baudrate].u_int;
    }
    if (args[ARG_polarity].u_int >= 0) {
        self->polarity = args[ARG_polarity].u_int & 1;
    }
    if (args[ARG_phase].u_int >= 0) {
        self->phase = args[ARG_phase].u_int & 1;
    }
    if (args[ARG_bits].u_int != 8 || args[ARG_firstbit].u_int != 0) {
        mp_raise_ValueError(MP_ERROR_TEXT("8 bits, MSB first only"));
    }
    if (args[ARG_sck].u_obj != mp_const_none) {
        self->sck = machine_pin_get_gp(args[ARG_sck].u_obj);
    }
    if (args[ARG_mosi].u_obj != mp_const_none) {
        self->mosi = machine_pin_get_gp(args[ARG_mosi].u_obj);
    }
    if (args[ARG_miso].u_obj != mp_const_none) {
        self->miso = machine_pin_get_gp(args[ARG_miso].u_obj);
    }
    machine_spi_open(self);
}

static mp_obj_t machine_spi_make_new(const mp_obj_type_t *type, size_t n_args, size_t n_kw, const mp_obj_t *all_args) {
    mp_arg_val_t args[MP_ARRAY_SIZE(machine_spi_args)];
    mp_arg_parse_all_kw_array(n_args, n_kw, all_args, MP_ARRAY_SIZE(machine_spi_args), machine_spi_args, args);
    int bus = args[ARG_id].u_int;
    if (bus < 0 || bus > 1) {
        mp_raise_msg_varg(&mp_type_ValueError, MP_ERROR_TEXT("SPI(%d) doesn't exist"), bus);
    }
    // one object per bus, as on rp2: SPI(0) made again is the same bus, set up afresh with what is given
    machine_spi_obj_t *self = MP_OBJ_TO_PTR(MP_STATE_PORT(cmm2_bus_obj)[CMM2_BUS_SPI(bus)]);
    if (self == NULL) {
        self = mp_obj_malloc(machine_spi_obj_t, &machine_spi_type);
        self->bus = bus;
        self->baudrate = 1000000;
        self->polarity = 0;
        self->phase = 0;
        self->sck = bus ? 10 : 6;
        self->mosi = bus ? 11 : 7;
        self->miso = bus ? 8 : 4;
        self->open = false;
        MP_STATE_PORT(cmm2_bus_obj)[CMM2_BUS_SPI(bus)] = MP_OBJ_FROM_PTR(self);
    }
    machine_spi_set(self, args);
    return MP_OBJ_FROM_PTR(self);
}

static void machine_spi_init(mp_obj_base_t *self_in, size_t n_args, const mp_obj_t *pos_args, mp_map_t *kw_args) {
    machine_spi_obj_t *self = (machine_spi_obj_t *)self_in;
    mp_arg_val_t args[MP_ARRAY_SIZE(machine_spi_args)];
    mp_arg_parse_all(n_args, pos_args, kw_args, MP_ARRAY_SIZE(machine_spi_args) - 1, machine_spi_args + 1, args + 1);
    args[ARG_id].u_int = self->bus;
    machine_spi_set(self, args);
}

static void machine_spi_deinit(mp_obj_base_t *self_in) {
    machine_spi_release(MP_OBJ_FROM_PTR(self_in));
    cmm2_gp_unclaim(MP_OBJ_FROM_PTR(self_in));
}

static void machine_spi_transfer(mp_obj_base_t *self_in, size_t len, const uint8_t *src, uint8_t *dest) {
    machine_spi_obj_t *self = (machine_spi_obj_t *)self_in;
    if (!self->open) {
        mp_raise_OSError(MP_EIO);               // (its pins were taken by another object since)
    }
    cmm2_io_check(cmm2->spi_xfer(self->bus, src, dest, len), -1);
}

static const mp_machine_spi_p_t machine_spi_p = {
    .init = machine_spi_init,
    .deinit = machine_spi_deinit,
    .transfer = machine_spi_transfer,
};

MP_DEFINE_CONST_OBJ_TYPE(
    machine_spi_type,
    MP_QSTR_SPI,
    MP_TYPE_FLAG_NONE,
    make_new, machine_spi_make_new,
    print, machine_spi_print,
    protocol, &machine_spi_p,
    locals_dict, &mp_machine_spi_locals_dict
    );
