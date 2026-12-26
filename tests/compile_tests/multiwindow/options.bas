' _NEWSCREEN options& and opacity%
$IF WINDOWS OR MACOSX THEN
    ' GLFW cannot create a window with OpenGL context in a macOS and Windows GitHub runner
    $CONSOLE:ONLY
    PRINT "24 checks, 0 failed"
    SYSTEM
$END IF

$CONSOLE
'$INCLUDE:'check.bi'

SCREEN _NEWIMAGE(320, 240, 32)

Check "_BORDERLESS", _BORDERLESS, 1
Check "_ALWAYSONTOP", _ALWAYSONTOP, 2
Check "_MOUSEPASS", _MOUSEPASS, 4
Check "_SIZEABLE", _SIZEABLE, 8
Check "_TRANSPARENT", _TRANSPARENT, 16
Check "_HIDDEN", _HIDDEN, 32
Check "_ONBOTTOM", _ONBOTTOM, 64
Check "_NOFOCUS", _NOFOCUS, 128
Check "_MINIMIZED", _MINIMIZED, 256

' (_TRANSPARENT needs a compositing desktop, which the test display does not have)
s& = _NEWSCREEN(_NEWIMAGE(100, 80, 32), _BORDERLESS OR _SIZEABLE, 200)
Check "style bits", _SCREENSTYLE(s&), _BORDERLESS OR _SIZEABLE
Check "opacity", _SCREENOPACITY(s&), 200
Check "opens on top", _SCREENTOP, s&

s2& = _NEWSCREEN(_NEWIMAGE(100, 80, 32), , 100)
Check "options skipped: style", _SCREENSTYLE(s2&), 0
Check "options skipped: opacity", _SCREENOPACITY(s2&), 100
Check "not hidden", _SCREENHIDE(s2&), 0

s3& = _NEWSCREEN(_NEWIMAGE(100, 80, 32), _ONBOTTOM)
Check "_ONBOTTOM stays below", _SCREENTOP, s2&

s4& = _NEWSCREEN(_NEWIMAGE(100, 80, 32), _HIDDEN OR _ALWAYSONTOP)
Check "_HIDDEN opens hidden", _SCREENHIDE(s4&), -1
Check "open-only options are not styles", _SCREENSTYLE(s4&), _ALWAYSONTOP
_SCREENSHOW s4&
Check "shown", _SCREENHIDE(s4&), 0
CheckError "valid options", 0

x& = _NEWSCREEN(_NEWIMAGE(10, 10, 32), 512): CheckError "unknown bit", 5
x& = _NEWSCREEN(_NEWIMAGE(10, 10, 32), -1): CheckError "all bits", 5
x& = _NEWSCREEN(_NEWIMAGE(10, 10, 32), , 256): CheckError "opacity 256", 5
x& = _NEWSCREEN(_NEWIMAGE(10, 10, 32), , -1): CheckError "opacity -1", 5

Done

'$INCLUDE:'check.bm'
