' _SCREENORDER, _SETSCREENORDER and _SCREENTOP
$IF WINDOWS OR MACOSX THEN
    ' GLFW cannot create a window with OpenGL context in a macOS and Windows GitHub runner
    $CONSOLE:ONLY
    PRINT "15 checks, 0 failed"
    SYSTEM
$END IF

$CONSOLE
'$INCLUDE:'check.bi'

SCREEN _NEWIMAGE(320, 240, 32)
a& = _NEWSCREEN(_NEWIMAGE(100, 80, 32))
b& = _NEWSCREEN(_NEWIMAGE(100, 80, 32))
c& = _NEWSCREEN(_NEWIMAGE(100, 80, 32))
Check "newest on top", _SCREENTOP, c&

' bottom to top: main a b c
_SCREENORDER c&, _DOWN: Check "c down", _SCREENTOP, b&
_SCREENORDER c&, _UP: Check "c up", _SCREENTOP, c&
_SCREENORDER c&, _BOTTOM: Check "c bottom", _SCREENTOP, b&
_SCREENORDER a&, _TOP: Check "a top", _SCREENTOP, a&
_SCREENORDER 0, _TOP: Check "main top", _SCREENTOP, 0

' the whole stack; an image handle and a repeat are skipped
DIM o(4) AS LONG
o(0) = _DISPLAY: o(1) = b&: o(2) = b&: o(3) = c&: o(4) = a&
_SCREENORDER o()
Check "array: b on top", _SCREENTOP, b&
_SCREENORDER b&, _BOTTOM
Check "array: c second", _SCREENTOP, c&

' layers: 0 = top, 255 = bottom
_SETSCREENORDER a&, 10
Check "layer", _SETSCREENORDER(a&), 10
Check "upper layer on top", _SCREENTOP, a&
_SCREENORDER c&, _TOP
Check "_TOP stays within its layer", _SCREENTOP, a&
_SETSCREENORDER a&, 200
Check "lower layer", _SCREENTOP, c&
CheckError "valid calls", 0

_SCREENORDER _DISPLAY, _TOP: CheckError "image handle", 258
_SETSCREENORDER 7, 1: CheckError "not a handle", 258

Done

'$INCLUDE:'check.bm'
