# ds3231: the Pico Computer 3's ds3231 module on the PicoMite, with the same names and behaviour. The clock is the
# firmware's (MMBasic's DATE$ and TIME$, which OPTION RTC AUTO keeps with the DS3231), read from its running clock and
# set through the loader's datetime_set (cmm2.settime), which sets the DS3231 too, as RTC SETTIME does.
#
#   settime(y, mo, d, h, mi, s)  set the clock and the DS3231 (the year 2000-2099)
#   settime()                    copy the current system clock to the DS3231 (the same clock here: nothing to do)
#   gettime()                    read the clock -> (y, mo, d, h, mi, s)
#   synctime()                   the system clock from the DS3231 (the firmware keeps them together) -> the time
#
# Daily alarm, as on a PC3, kept by MicroPython itself: the clock is looked at every 250 ms (a soft timer) while
# MicroPython runs, and the alarm fires when it reaches h:mi:s.
#   set_alarm(h, mi, s=0)        arm a daily alarm; it fires at h:mi:s
#   alarm_fired()                has it gone off since the last clear?
#   clear_alarm()                acknowledge: clear the flag
#   alarm_off()                  disarm the alarm entirely
#   alarm_pin()                  the alarm as an input pin: reads 0 while it has fired, and irq() calls a handler when
#                                it fires

import time
import cmm2

INT_PIN = None  # (no INT line given to programs: the alarm is MicroPython's own)


def settime(year=None, month=1, day=1, hour=0, minute=0, second=0):
    """Set the clock (and the DS3231). With no arguments, copies the current
    system clock to the DS3231 instead (on the PicoMite they are one)."""
    if year is None:
        return
    cmm2.settime(year, month, day, hour, minute, second)


def gettime():
    """Read the clock and return (year, month, day, hour, minute, second)."""
    return tuple(time.localtime()[:6])


def synctime():
    """The system clock from the DS3231: the firmware keeps them together,
    so this returns the time."""
    return gettime()


_alarm = None       # (h, m, s) or None
_fired = False
_last = None        # the second last looked at (so each one is seen once)
_timer = None


def _tick(t=None):
    global _fired, _last
    if _alarm is None:
        return
    now = time.localtime()[3:6]
    if now != _last:
        if _last is not None and _last < _alarm <= now:
            _fired = True
        elif now == _alarm:
            _fired = True
        _last = now


def set_alarm(hour, minute, second=0):
    """Arm the daily alarm: at hour:minute:second EVERY day the fired flag
    sets. Acknowledge with clear_alarm()."""
    global _alarm, _fired, _last, _timer
    import machine

    _alarm = (hour, minute, second)
    _fired = False
    _last = time.localtime()[3:6]
    if _timer is None:
        _timer = machine.Timer(-1, mode=machine.Timer.PERIODIC, period=250, callback=_tick)


def alarm_off():
    """Disarm the daily alarm."""
    global _alarm, _fired, _timer
    _alarm = None
    _fired = False
    if _timer is not None:
        _timer.deinit()
        _timer = None


def alarm_fired():
    """True if the alarm has gone off since the last clear_alarm()."""
    _tick()
    return _fired


def clear_alarm():
    """Acknowledge the alarm: clear the fired flag (it fires again at the
    next daily match)."""
    global _fired
    _fired = False


class _AlarmPin:
    # the alarm as a pull-up input on the INT line would read: 0 from the moment it fires until clear_alarm()
    IRQ_FALLING = 4
    IRQ_RISING = 8

    def __init__(self):
        self._timer = None
        self._handler = None
        self._trigger = 0
        self._last = 1

    def value(self):
        return 0 if alarm_fired() else 1

    def __call__(self):
        return self.value()

    def _poll(self, t):
        v = self.value()
        if v != self._last:
            self._last = v
            if self._trigger & (self.IRQ_RISING if v else self.IRQ_FALLING):
                self._handler(self)

    def irq(self, handler=None, trigger=IRQ_FALLING | IRQ_RISING):
        import machine

        if self._timer is not None:
            self._timer.deinit()
            self._timer = None
        self._handler = handler
        if handler is None:
            return
        self._trigger = trigger
        self._last = self.value()
        self._timer = machine.Timer(-1, mode=machine.Timer.PERIODIC, period=250, callback=self._poll)


_pin = None


def alarm_pin():
    """The alarm as an input pin: reads 0 while it has fired (until
    clear_alarm()); .irq(handler, Pin.IRQ_FALLING) calls handler(pin) when it
    fires. Looked at every 250 ms."""
    global _pin
    if _pin is None:
        _pin = _AlarmPin()
    return _pin
