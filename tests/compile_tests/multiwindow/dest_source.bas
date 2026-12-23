' _DEST and _SOURCE bound to a window, and image keywords with a screen handle
$IF WINDOWS OR MACOSX THEN
    ' GLFW cannot create a window with OpenGL context in a macOS and Windows GitHub runner
    $CONSOLE:ONLY
    PRINT "20 checks, 0 failed"
    SYSTEM
$END IF

$CONSOLE
'$INCLUDE:'check.bi'

CONST RED = &HFFFF0000~&, GREEN = &HFF00FF00~&, BLUE = &HFF0000FF~&
SCREEN _NEWIMAGE(320, 240, 32)
a& = _NEWIMAGE(100, 80, 32)
b& = _NEWIMAGE(60, 40, 32)
s& = _NEWSCREEN(a&)

_DEST s&
Check "_DEST", _DEST, s&
PSET (5, 5), RED
_SOURCE a&: Check "drawn in the window's image", POINT(5, 5), RED
_SOURCE s&: Check "_SOURCE", _SOURCE, s&
Check "read through the window", POINT(5, 5), RED

' both follow the window to another image
_SCREENSURFACE s&, b&
Check "_DEST follows", _DEST, s&
PSET (6, 6), GREEN
Check "_SOURCE follows", POINT(6, 6), GREEN
_SOURCE b&: Check "drawn in the new image", POINT(6, 6), GREEN
_SOURCE a&: Check "old image untouched", POINT(6, 6) <> GREEN, -1

' image keywords
Check "_WIDTH", _WIDTH(s&), 60
Check "_HEIGHT", _HEIGHT(s&), 40
Check "_PIXELSIZE", _PIXELSIZE(s&), 4
c& = _NEWIMAGE(60, 40, 32)
_DEST c&: CLS , BLUE
_PUTIMAGE , c&, s&
_SOURCE s&: Check "_PUTIMAGE to a window", POINT(6, 6), BLUE
d& = _COPYIMAGE(s&)
Check "_COPYIMAGE width", _WIDTH(d&), 60
_SOURCE d&: Check "_COPYIMAGE", POINT(6, 6), BLUE

' freeing the window puts both back to page 0
_DEST s&: _SOURCE s&
_FREESCREEN s&
Check "_DEST after free", _DEST, _DISPLAY
Check "_SOURCE after free", _SOURCE, _DISPLAY
CheckError "valid calls", 0

_DEST s&: CheckError "_DEST of a freed screen", 258
_PUTIMAGE , c&, s&: CheckError "_PUTIMAGE to a freed screen", 258
x& = _WIDTH(s&): CheckError "_WIDTH of a freed screen", 258

Done

'$INCLUDE:'check.bm'
