# MicroPython for the PicoMite (the Pico Computer 3's RP2350 build, V8), as a loadable program: RUN "micropython.app"
# at the PicoMite's prompt.
#
# It runs on the PicoMite's firmware through the loader's services (loader/pmimg.h in the PicoMite repository, branch
# v8), whose names are the Colour Maximite 2's: so the CMM2 port's files that need nothing the PicoMite lacks are
# built from ../cmm2 as they are (the VFS on the file services, the keyboard's pump, time), as that port builds the
# PC3's modules from ../rp2. It is linked with the PicoMite's SDK (tools/sdk: crt0.c, syscalls.c, app.ld,
# mkimage.py) at 0x11000000, the bottom of the PSRAM, where the loader puts a program. PM_SDK is that SDK's
# directory; build/micropython.app is the program.
#
#   make [PM_SDK=/path/to/PicoMite/tools/sdk]

include ../../py/mkenv.mk

PM_SDK ?= /mnt/d/Dropbox/PicoMite/pm_loader/tools/sdk
CROSS_COMPILE ?= arm-none-eabi-

# qstr definitions (must come before including py.mk)
QSTR_DEFS = qstrdefsport.h

MICROPY_ROM_TEXT_COMPRESSION ?= 1

# the Pico Computer 3's library modules: ulab (numpy-like arrays) and usqlite (SQLite 3.47), from lib/ as its build has
# them; SQLite's pool is set aside in the GC heap at start-up (main.c, and the CMM2 port's cmm2_sqlite.h)
USER_C_MODULES ?= $(TOP)/lib/ulab/code $(TOP)/lib/usqlite
CFLAGS_EXTRA += -include $(TOP)/ports/cmm2/cmm2_sqlite.h

# the PC3's Python libraries and the PicoMite's start-up, frozen into the program
FROZEN_MANIFEST ?= manifest.py

# tls (and ssl) on mbedTLS, as rp2 has them: extmod builds lib/mbedtls with mbedtls/mbedtls_config_port.h (the CMM2
# port's: its clock for certificates' dates, through the loader's datetime; mp_hal_get_random for entropy)
MICROPY_PY_SSL = 1
MICROPY_SSL_MBEDTLS = 1

include $(TOP)/py/py.mk
include $(TOP)/extmod/extmod.mk

CMM2_DIR = ../cmm2
PC3_DIR = ../rp2

INC += -I.
INC += -I$(TOP)
INC += -I$(BUILD)
INC += -I$(CMM2_DIR)
INC += -I$(PM_SDK)

# the firmware's ABI: the M33's single-precision FPU, softfp (floats and doubles cross the services in the core
# registers), as tools/sdk/build.py compiles a program
CFLAGS_MCU = -mthumb -mcpu=cortex-m33 -mfloat-abi=softfp -mfpu=fpv5-sp-d16
AFLAGS = -mthumb -mcpu=cortex-m33
CFLAGS += $(INC) -Wall -Werror -std=gnu99 $(CFLAGS_MCU) $(COPT)
CFLAGS += -fdata-sections -ffunction-sections -fno-common
CFLAGS += -g -O2 -DNDEBUG $(CFLAGS_EXTRA)

# the stack (from the SRAM heap: the loader's --stack) and the least heap RUN will start it with
PM_STACK ?= 65536
PM_HEAP ?= 1048576
CFLAGS += -DPM_STACK_SIZE=$(PM_STACK)

LDFLAGS = $(CFLAGS_MCU) --specs=nano.specs -nostartfiles -T $(PM_SDK)/app.ld \
	-Wl,--defsym=__app_base=0x11000000 -Wl,--gc-sections -Wl,--emit-relocs \
	-Wl,-Map=$(BUILD)/firmware.map -Wl,--no-warn-rwx-segments -L$(BUILD)
LIBS = -Wl,--start-group -lc -lm -lgcc -Wl,--end-group

SRC_C = \
	main.c \
	mphalport.c \
	shared/readline/readline.c \
	shared/runtime/pyexec.c \
	shared/runtime/stdout_helpers.c \
	shared/runtime/sys_stdio_mphal.c \
	shared/runtime/interrupt_char.c \
	shared/runtime/gchelper_native.c \
	shared/timeutils/timeutils.c \
	shared/runtime/softtimer.c \
	shared/runtime/mpirq.c \
	hdmi_pico.c \
	machine_pin_pico.c \
	machine_i2c_pico.c \
	machine_spi_pico.c \
	machine_rtc_pico.c \
	modcmm2_pico.c \
	drivers/bus/softspi.c \

# the CMM2 port's, unchanged: the VFS on the loader's file services, the keyboard's pump (the console's keys into
# stdin, and keydown()), the mouse, machine.I2S on the loader's sound stream, socket on its net_ and sock_ services
# (the same as the CMM2's, but for their version), and mbedTLS's clock
SRC_CMM2 = vfs_cmm2.c vfs_cmm2_file.c kbd_cmm2.c mouse_cmm2.c machine_i2s_cmm2.c modsocket_cmm2.c mbedtls/mbedtls_port.c

# the Pico Computer 3's modules, unchanged from ports/rp2 (on the back ends above and hdmi_pico.c): hdmi, draw3d,
# keyboard, mouse, audio (its decoders and synths) and the image loaders. The vendored decoders' signed shifts and
# sign compares are allowed, as the PC3's emulator allows them.
SRC_PC3 = hdmi.c draw3d.c usb_keyboard.c kbd_backend.c usb_mouse_mod.c \
	audio.c dr_wav.c dr_mp3.c dr_flac.c hxcmod.c \
	jpeg.c picojpeg.c bmp.c bmp_decoder.c png.c upng.c dither.c

SRC_S = shared/runtime/gchelper_thumb2.s

# the SDK's start-up, C library glue and the firmware's doubles
SDK_O = $(BUILD)/sdk/crt0.o $(BUILD)/sdk/syscalls.o $(BUILD)/sdk/fwdouble.o

SRC_QSTR += main.c mphalport.c modmachine.c hdmi_pico.c machine_pin_pico.c machine_i2c_pico.c machine_spi_pico.c \
	machine_pwm_pico.c machine_uart_pico.c machine_wdt_pico.c machine_rtc_pico.c modcmm2_pico.c \
	shared/readline/readline.c shared/runtime/pyexec.c shared/runtime/sys_stdio_mphal.c shared/runtime/mpirq.c \
	$(addprefix $(CMM2_DIR)/, $(SRC_CMM2) modtime.c machine_adc.c) $(addprefix $(PC3_DIR)/, $(SRC_PC3))

OBJ += $(PY_O)
OBJ += $(addprefix $(BUILD)/, $(SRC_C:.c=.o))
OBJ += $(addprefix $(BUILD)/, $(SRC_S:.s=.o))
OBJ += $(addprefix $(BUILD)/cmm2/, $(SRC_CMM2:.c=.o))
OBJ += $(addprefix $(BUILD)/pc3/, $(SRC_PC3:.c=.o))
OBJ += $(SDK_O)

all: $(BUILD)/micropython.app

$(BUILD)/sdk/%.o: $(PM_SDK)/%.c
	$(ECHO) "CC $<"
	$(Q)mkdir -p $(dir $@)
	$(Q)$(CC) $(CFLAGS_MCU) -O2 -std=gnu11 -ffunction-sections -fdata-sections -I$(PM_SDK) -c $< -o $@

# the firmware's doubles (the DCP's), in place of libgcc's and newlib's
$(BUILD)/sdk/%.o: $(PM_SDK)/%.S
	$(ECHO) "AS $<"
	$(Q)mkdir -p $(dir $@)
	$(Q)$(CC) $(CFLAGS_MCU) -c $< -o $@

$(BUILD)/cmm2/modsocket_cmm2.o: CFLAGS += -DCMM2_NET_SERVICES_VERSION=1
$(BUILD)/cmm2/%.o: $(CMM2_DIR)/%.c
	$(call compile_c)

$(BUILD)/pc3/%.o: CFLAGS += -Wno-shift-negative-value -Wno-sign-compare
# (SQLite's amalgamation and its glue: their warnings are theirs, as the PC3 emulator has them)
$(BUILD)/usqlite/%.o: CFLAGS += -w
# usqlite takes its pool with m_malloc_maybe() at the first connect(); here it gets the one main.c set aside at start-up
$(BUILD)/usqlite/usqlite_mem.o: CFLAGS += '-Dm_malloc_maybe(n)=cmm2_sqlite_pool_take(n)'
$(BUILD)/pc3/%.o: $(PC3_DIR)/%.c
	$(call compile_c)

$(BUILD)/firmware.elf: $(OBJ)
	$(ECHO) "LINK $@"
	$(Q)$(CC) $(LDFLAGS) -o $@ $(OBJ) $(LIBS)
	$(Q)$(SIZE) $@

$(BUILD)/micropython.app: $(BUILD)/firmware.elf
	$(ECHO) "Create $@"
	$(Q)$(PYTHON) $(PM_SDK)/mkimage.py $< $@ --name micropython --api 1 --psram --stack $(PM_STACK) --heap $(PM_HEAP)

include $(TOP)/py/mkrules.mk
