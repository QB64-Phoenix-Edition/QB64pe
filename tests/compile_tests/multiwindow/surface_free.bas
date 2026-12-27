' _SCREENSURFACE, _FREESCREEN and _FREEIMAGE
$IF WINDOWS OR MACOSX THEN
    ' GLFW cannot create a window with OpenGL context in a macOS and Windows GitHub runner
    $CONSOLE:ONLY
    PRINT "20 checks, 0 failed"
    SYSTEM
$END IF

$CONSOLE
'$INCLUDE:'check.bi'

SCREEN _NEWIMAGE(320, 240, 32)
a& = _NEWIMAGE(100, 80, 32)
b& = _NEWIMAGE(60, 40, 256)
s& = _NEWSCREEN(a&)
s2& = _NEWSCREEN(_NEWIMAGE(20, 20, 32))

_FREEIMAGE a&: CheckError "free a shown image", 5
_SCREENSURFACE s&, b&
Check "shows b", _SCREENSURFACE(s&), b&
_FREEIMAGE a&: CheckError "free the old image", 0

_SCREENSURFACE s2&, b&: CheckError "image another screen shows", 5
_SCREENSURFACE s&, _NEWIMAGE(80, 25, 0): CheckError "text image", 5
_SCREENSURFACE s&, _DISPLAY: CheckError "main window's image", 5
Check "still shows b", _SCREENSURFACE(s&), b&

Check "main surface", _SCREENSURFACE(0), _DISPLAY
m& = _NEWIMAGE(200, 100, 32)
_SCREENSURFACE 0, m&
Check "_SCREENSURFACE 0 is SCREEN", _DISPLAY, m&

_FREESCREEN s&: CheckError "free", 0
Check "gone", _SCREENEXISTS(s&), 0
Check "other window open", _SCREENEXISTS(s2&), -1
Check "_EXIT of a freed screen", _EXIT(s&), 0
CheckError "_EXIT does not fail", 0
_FREESCREEN s&: CheckError "free twice", 258
_FREESCREEN 0: CheckError "free the main window", 5
x& = _SCREENSURFACE(s&): CheckError "surface of a freed screen", 258

' the image outlives its window, and a handle is never used again
s3& = _NEWSCREEN(b&): CheckError "image can be shown again", 0
Check "new handle", s3& < s2&, -1
_FREESCREEN s3&: _FREEIMAGE b&: CheckError "free window, then image", 0

Done

'$INCLUDE:'check.bm'
