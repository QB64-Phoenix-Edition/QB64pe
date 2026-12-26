$CONSOLE:ONLY
OPTION _EXPLICIT

' _UPTIME must work in console-only programs (no GUI window), start near zero,
' stay monotonic, advance over real elapsed time, and offer sub-millisecond
' resolution.

DIM AS DOUBLE t0, t, prev, elapsed, msPart
DIM AS LONG i, backwards, offMs

t0 = _UPTIME
IF t0 >= 0 AND t0 < 60 THEN
    PRINT "_UPTIME starts near zero: ok"
ELSE
    PRINT "_UPTIME unexpected initial value:"; t0
END IF

' Monotonicity and sub-millisecond resolution
prev = t0
FOR i = 1 TO 20000
    t = _UPTIME
    msPart = t * 1000 - INT(t * 1000 + .5)
    IF ABS(msPart) > .0005 THEN offMs = offMs + 1
    IF t < prev THEN backwards = backwards + 1
    prev = t
NEXT
IF backwards = 0 THEN PRINT "_UPTIME never backwards: ok" ELSE PRINT "_UPTIME went backwards:"; backwards
IF offMs > 0 THEN PRINT "_UPTIME below a millisecond: ok" ELSE PRINT "_UPTIME only whole milliseconds"

' Advances over real elapsed time (catches stuck-at-zero in console-only builds)
t0 = _UPTIME
_DELAY .2
elapsed = _UPTIME - t0
IF elapsed >= .1 THEN
    PRINT "_UPTIME advances over _Delay: ok"
ELSE
    PRINT "_UPTIME elapsed too small after _Delay(.2):"; elapsed
END IF

SYSTEM
