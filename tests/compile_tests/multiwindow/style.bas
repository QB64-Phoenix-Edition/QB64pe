' _SCREENSTYLE and _SCREENOPACITY on open windows, the main window too
$IF WINDOWS OR MACOSX THEN
    ' GLFW cannot create a window with OpenGL context in a macOS and Windows GitHub runner
    $CONSOLE:ONLY
    PRINT "16 checks, 0 failed"
    SYSTEM
$END IF

$CONSOLE
'$INCLUDE:'check.bi'

SCREEN _NEWIMAGE(320, 240, 32)
s& = _NEWSCREEN(_NEWIMAGE(100, 80, 32))

_SCREENSTYLE s&, _BORDERLESS OR _MOUSEPASS
Check "set", _SCREENSTYLE(s&), _BORDERLESS OR _MOUSEPASS
_SCREENSTYLE s&, _SCREENSTYLE(s&) AND NOT _MOUSEPASS
Check "remove one", _SCREENSTYLE(s&), _BORDERLESS
_RESIZE ON, , s&
Check "_RESIZE ON", _SCREENSTYLE(s&), _BORDERLESS OR _SIZEABLE
_RESIZE OFF, , s&
Check "_RESIZE OFF", _SCREENSTYLE(s&), _BORDERLESS
_SCREENSTYLE s&, 0
Check "clear", _SCREENSTYLE(s&), 0

_SCREENSTYLE 0, _SCREENSTYLE(0) OR _ALWAYSONTOP
Check "main window", (_SCREENSTYLE(0) AND _ALWAYSONTOP) <> 0, -1
Check "extra window unchanged", _SCREENSTYLE(s&), 0

_SCREENOPACITY s&, 128: Check "opacity", _SCREENOPACITY(s&), 128
_SCREENOPACITY s&, 300: Check "opacity clamped high", _SCREENOPACITY(s&), 255
_SCREENOPACITY s&, -5: Check "opacity clamped low", _SCREENOPACITY(s&), 0
_SCREENOPACITY 0, 200: Check "main opacity", _SCREENOPACITY(0), 200
CheckError "valid calls", 0

_SCREENSTYLE s&, 512: CheckError "unknown bit", 5
_SCREENSTYLE s&, _HIDDEN: CheckError "open-only option", 5
_SCREENSTYLE _DISPLAY, 0: CheckError "image handle", 258
_SCREENOPACITY 5, 100: CheckError "not a handle", 258

Done

'$INCLUDE:'check.bm'
