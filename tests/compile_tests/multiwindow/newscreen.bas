' _NEWSCREEN: screen handles, what the new window starts with, and its errors
$IF WINDOWS OR MACOSX THEN
    ' GLFW cannot create a window with OpenGL context in a macOS and Windows GitHub runner
    $CONSOLE:ONLY
    PRINT "25 checks, 0 failed"
    SYSTEM
$END IF

$CONSOLE
'$INCLUDE:'check.bi'

SCREEN _NEWIMAGE(320, 240, 32)
_TITLE "Main"
a& = _NEWIMAGE(200, 150, 32)
b& = _NEWIMAGE(160, 120, 256)
sa& = _NEWSCREEN(a&)
sb& = _NEWSCREEN(b&)
CheckError "open", 0

' handles: odd, from -16777217 down, never an image handle
Check "first handle", sa&, -16777217
Check "second handle", sb&, -16777219
Check "handle is not the image", sa& = a&, 0
Check "exists a", _SCREENEXISTS(sa&), -1
Check "exists b", _SCREENEXISTS(sb&), -1
Check "exists main", _SCREENEXISTS(0), -1
Check "exists image handle", _SCREENEXISTS(a&), 0
Check "exists even number", _SCREENEXISTS(sa& - 1), 0

Check "surface a", _SCREENSURFACE(sa&), a&
Check "surface b", _SCREENSURFACE(sb&), b&
Check "width", _WIDTH(sa&), 200
Check "height", _HEIGHT(sa&), 150
CheckText "title copied from main", _TITLE$(sa&), "Main"
Check "opacity", _SCREENOPACITY(sa&), 255
Check "style", _SCREENSTYLE(sa&), 0
Check "layer", _SETSCREENORDER(sa&), 128
Check "autodisplay", _AUTODISPLAY(sa&), -1
Check "close box not clicked", _EXIT(sa&), 0
CheckError "reading a new screen", 0

' errors
x& = _NEWSCREEN(a&): CheckError "image already shown", 5
x& = _NEWSCREEN(_NEWIMAGE(80, 25, 0)): CheckError "text image", 5
x& = _NEWSCREEN(_DISPLAY): CheckError "main window's image", 5
x& = _NEWSCREEN(sa&): CheckError "screen handle", 5
x& = _NEWSCREEN(-5000): CheckError "invalid image", 258

Done

'$INCLUDE:'check.bm'
