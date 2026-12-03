# MicroPython for the PicoMite

MicroPython as a **loadable program** on the PicoMite's V8 firmware, the Pico Computer 3 build (the PC3, the PC2 and
the Olimex RP2350pc). The firmware loads it into the PSRAM and lends it the PSRAM heap while it runs:

```
RUN "micropython.app"                 boot.py and main.py (from A:'s root) if they are there, then the REPL
RUN "micropython.app", "script.py"    the script, then back to MMBasic
```

It reaches the hardware only through the firmware's *loader services* (`loader/pmimg.h` in the PicoMite repository,
branch `v8`), whose names are the Colour Maximite 2's. So this port builds the CMM2 port's back ends (`../cmm2`) and
the Pico Computer 3's modules (`../rp2`) unchanged wherever it can, as the CMM2 port builds the PC3's.

## Building

In WSL or Linux, with `arm-none-eabi-gcc` (multilib `thumb/v8-m.main+fp/softfp`) and the submodules `lib/ulab`,
`lib/usqlite`, `lib/mbedtls` and `lib/micropython-lib`:

```
cd ports/picomite
make PM_SDK=/path/to/PicoMite/tools/sdk
```

`build/micropython.app` is the program (about 1.5 MB). Copy it to A:, B: or C: (TFTP, or a transfer that keeps the
exact size).

## What there is

The PC3's own start-up (`modules/_boot.py`, as the CMM2 port's): the display in RGB640 (or the mode `screen()` saved),
the on-screen console, and the PC3's libraries and functions at the prompt (`ls()`, `edit()`, `run()`, `fm()`,
`Turtle()`, `play()`, `draw_jpg()`, `pcgui`...), frozen unchanged from its board directory.

- **The REPL** on MMBasic's console (the serial console, the screen, the USB keyboard). Ctrl-C raises
  KeyboardInterrupt (the firmware's break key, through `break_take()`); Ctrl-D is a soft reset; `machine.reset()`
  goes back to MMBasic.
- **Files** through the CMM2 port's VFS on the loader's file services, as the PC3 has its drives: A: (the flash) at
  `/`, the SD card (B:) at `/sd`, the USB drive (C:) at `/usb`. Python's current directory starts as MMBasic's.
- **The display** (`hdmi_pico.c`): each PC3 mode on the PicoMite MODE of its size, copied up to 60 times a second
  (from the VM's hook, and in `hdmi.vsync()`), the copies taking a third of the time at most:

  | PC3 mode | PicoMite | |
  |---|---|---|
  | RGB320_8 (320x240, 256 colours) | MODE 5, MAP's palette made RGB332 | pixel for pixel |
  | RGB320 (320x240, RGB565) | MODE 4 (RGB555) | the green's low bit dropped |
  | RGB640_4 (640x480, 16 colours) | MODE 3, its 16 colours hdmi.palette()'s | pixel for pixel |
  | RGB640 (640x480, 256 colours) | MODE 3, 16 colours chosen from the picture | exact with 16 colours or fewer |
  | RGB512, RGB1024 (1024x600) | refused (OSError) at 640x480 | MODE 4 / MODE 3 at OPTION RESOLUTION 1024x600 |
  | RGB320S_8 (320x320, 256 colours) | MODE 5 on a 320x320 panel (the PicoCalc); refused elsewhere | pixel for pixel |

  The PicoMite has no 640x480 mode in 256 colours: the page would be 300 KB, and the PC3's SRAM heap and
  framebuffer pool together are 264 KB. So RGB640's 16 colours (HDMI's MODE 3 shows each of its indices as any
  colour) are chosen from the picture: while it has 16 colours or fewer each has its own (the console, posters,
  GUIs, most games: shown exactly); with more (a photograph), a median cut chooses them, every 250 ms at most and
  only when it would show the picture 10% better. An RGB640 copy takes 12 ms (300 KB from the PSRAM), so it is
  shown about 28 times a second. `_pmscreen.page()`, `info()`, `palette()` and `stats()` give the PicoMite's page
  itself (for screenshots in tests).

  RGB320_8 and RGB320 are centred on a MODE larger than 320x240. **On the PicoCalc** (the PicoMitePicoCalc
  firmware; its buffered 320x320 panel has MODE 5 alone, the panel's own size) `hdmi.RGB320S_8` fills the panel,
  with a layer and an F buffer as RGB320_8's (N, L and F are a third of the video memory each); RGB320_8 and
  RGB320 are centred on it, RGB320's pixels in RGB332 (the top bits of red, green and blue); the 640x480 and
  1024x600 modes are refused. When neither the saved mode nor RGB640 can be shown, the start-up uses RGB320S_8
  and saves it, so the console (40x26 characters) and the file manager use it from then on. `hdmi.RGB320S_8`
  exists only in this port (`MICROPY_HW_HDMI_RGB320S`): the PC3's and the CMM2's builds are as they were.
- **Sound**: the PC3's `audio` (decoders, synths, MOD) and `machine.I2S` (the CMM2 port's) on the loader's stream.
- **Keyboard and mouse**: the CMM2 port's back ends (`keydown()` is KEYDOWN).
- **I/O by GP numbers, with rp2's pins**: `Pin`, `ADC` (ADC(n) is GP40+n, as on the RP2350B), `PWM` on any GP, and
  `UART`, `I2C`, `SPI` on the pins given (the loader's `bus_pins`: the firmware's SETPIN judges them) or rp2's
  defaults; a bus MMBasic has open (OPTION SYSTEM I2C's, the PC3's DS3231 on GP20/21) is used as it is.
  `Pin("LED")` keeps its value but drives nothing.
- **The clock**: `time` on MMBasic's; `ds3231.settime()` and `machine.RTC` set it and the RTC (the loader's
  `datetime_set`); the daily alarm is kept by MicroPython while it runs. **`machine.WDT`** is MMBasic's WATCHDOG.
- **The network**: `socket` (the CMM2 port's, on the loader's `net_` and `sock_` services: the firmware's Wi-Fi and
  lwIP), `network.WLAN`, `tls` on mbedTLS, and micropython-lib's `requests`, `umqtt`, `ntptime`, `mip`; `wifi()`,
  `ntpsync()`, `tz()` and `auto()` at the prompt. OPTION WIFI's network is joined at power-up.
- **`usqlite`** (SQLite 3.47; a 1 MB pool set aside at start-up) and **`ulab`**.
- **The language**: double-precision floats (the firmware's DCP routines, through the SDK's `fwdouble.S`), big
  integers, `@micropython.native`, `viper` and `asm_thumb`, `asyncio`, and the EXTRA_FEATURES modules.

About 2.2 MB of GC heap at the prompt on a PC3, after SQLite's pool. The solar eclipse benchmark
(`boards/PICO_COMPUTER_3/tests/solar_eclipse.py`) takes 12.1 s at 315 MHz (the PC3's own MicroPython: 8.8-9.25 s at
378 MHz).

## The book

Every example of the Pico Computer 3 book runs (driven over the serial console, with the answers its `input()`
prompts want) but ch16/03, which uses RGB1024; the PC3's own test suite (`tests/test_all.py`, chapter 36) passes 201
checks and fails 3, all in the 1024x600 modes. RGB640's pictures are in 16 colours chosen from each.
