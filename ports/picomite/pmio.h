/*
 * The PicoMite's I/O classes' shared pieces, beside the CMM2 port's cmm2io.h (whose GP claims and owners they use):
 * the objects' table, with a PWM object for every GP (any GP can be PWM on the RP2350, the CMM2's only GP2-5), and the
 * buses' pins through the loader's bus_pins.
 *
 * The MIT License (MIT), as MicroPython.
 */
#ifndef MICROPY_INCLUDED_PICOMITE_PMIO_H
#define MICROPY_INCLUDED_PICOMITE_PMIO_H

#include "cmm2io.h"

// MP_STATE_PORT(cmm2_bus_obj)[...]: UART(0-1), I2C(0-1), SPI(0-1) as cmm2io.h has them, then PWM by GP
#define PM_BUS_OBJS        (6 + 48)
#define PM_BUS_PWM(gp)     (6 + (gp))

// a bus's pins set (the loader's bus_pins, so the firmware's SETPIN judges them): 0, or 1 if the bus is open already
// (OPTION SYSTEM I2C's, or BASIC's), which is then used as it is; any other error raised. kind PM_BUS_*; bus 0 or 1
// (COM1 or COM2 for PM_BUS_COM); a, b, c as bus_pins takes them
int pm_bus_pins(int kind, int bus, int a, int b, int c);

#endif
