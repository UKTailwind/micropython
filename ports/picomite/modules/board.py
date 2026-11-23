# board: which machine this is, with the Pico Computer 3's API (its board module tells a PC3 from a PC2), so code that
# asks runs unchanged: MicroPython as a program on the PicoMite's firmware, on the PC3's hardware (its PC3 build), with
# the firmware's Wi-Fi (OPTION WIFI) and no LED a program can drive.

UNKNOWN = 0
PICO_COMPUTER_3 = 1
PICO_COMPUTER_2 = 2
COLOUR_MAXIMITE_2 = 3

_NAMES = {
    UNKNOWN: "UNKNOWN",
    PICO_COMPUTER_3: "PICO COMPUTER 3",
    PICO_COMPUTER_2: "PICO COMPUTER 2",
    COLOUR_MAXIMITE_2: "COLOUR MAXIMITE 2 G2",
}

_id = PICO_COMPUTER_3


def id():
    """Which machine this is: PICO_COMPUTER_3 (the PicoMite's PC3 build)."""
    return _id


def name():
    """Human-readable name of the board."""
    return _NAMES.get(_id, "UNKNOWN")


def has_wifi():
    """True if the PicoMite's Wi-Fi is there: a build with it, and OPTION WIFI
    (which starts it at power-up)."""
    try:
        import cmm2

        return cmm2.net_poll() != 0
    except Exception:
        return False


def led_pin():
    """GPIO number of a user LED: none a program can drive (None)."""
    return None


def override(value):
    """Force the identity (to see how code behaves on another board)."""
    global _id
    if value not in _NAMES:
        raise ValueError("unknown board id")
    _id = value
