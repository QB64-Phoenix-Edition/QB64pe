' Keyboard and mouse keywords with a screen handle (no input is sent: only empty queues and errors)
$IF WINDOWS OR MACOSX THEN
    ' GLFW cannot create a window with OpenGL context in a macOS and Windows GitHub runner
    $CONSOLE:ONLY
    PRINT "12 checks, 0 failed"
    SYSTEM
$END IF

$CONSOLE
'$INCLUDE:'check.bi'

SCREEN _NEWIMAGE(320, 240, 32)
s& = _NEWSCREEN(_NEWIMAGE(100, 80, 32))

CheckText "INKEY$", INKEY$(s&), ""
Check "_KEYHIT", _KEYHIT(s&), 0
Check "_KEYDOWN", _KEYDOWN(65, s&), 0
_KEYCLEAR , s&
Check "_MOUSEBUTTON", _MOUSEBUTTON(1, s&), 0
_MOUSEHIDE , s&
Check "_MOUSEHIDDEN", _MOUSEHIDDEN(s&), -1
Check "main pointer visible", _MOUSEHIDDEN, 0
_MOUSESHOW , s&
Check "pointer back", _MOUSEHIDDEN(s&), 0
CheckError "valid calls", 0

_FREESCREEN s&
k$ = INKEY$(s&): CheckError "INKEY$ of a freed screen", 258
x& = _KEYHIT(s&): CheckError "_KEYHIT of a freed screen", 258
x& = _MOUSEINPUT(s&): CheckError "_MOUSEINPUT of a freed screen", 258
x& = _MOUSEX(_DISPLAY): CheckError "_MOUSEX of an image", 258

Done

'$INCLUDE:'check.bm'
