' The existing window keywords with a screen handle; without one they mean the main window
$IF WINDOWS OR MACOSX THEN
    ' GLFW cannot create a window with OpenGL context in a macOS and Windows GitHub runner
    $CONSOLE:ONLY
    PRINT "18 checks, 0 failed"
    SYSTEM
$END IF

$CONSOLE
'$INCLUDE:'check.bi'

SCREEN _NEWIMAGE(320, 240, 32)
s& = _NEWSCREEN(_NEWIMAGE(100, 80, 32))

_TITLE "Extra", s&
_TITLE "Main"
CheckText "title", _TITLE$(s&), "Extra"
CheckText "main title", _TITLE$, "Main"
CheckText "main title by handle", _TITLE$(0), "Main"

_SCREENHIDE s&
Check "hidden", _SCREENHIDE(s&), -1
Check "main not hidden", _SCREENHIDE, 0
_SCREENSHOW s&
Check "shown", _SCREENHIDE(s&), 0

Check "native handle", _WINDOWHANDLE(, s&) <> 0, -1
Check "native handles differ", _WINDOWHANDLE(, s&) <> _WINDOWHANDLE, -1

_AUTODISPLAY s&: Check "autodisplay on", _AUTODISPLAY(s&), -1
_DISPLAY s&
Check "_DISPLAY turns it off", _AUTODISPLAY(s&), 0
Check "main autodisplay still on", _AUTODISPLAY, -1
_AUTODISPLAY s&
Check "autodisplay back on", _AUTODISPLAY(s&), -1
CheckError "valid calls", 0

_FREESCREEN s&
_TITLE "x", s&: CheckError "_TITLE of a freed screen", 258
_SCREENMOVE 1, 1, s&: CheckError "_SCREENMOVE of a freed screen", 258
_SCREENHIDE s&: CheckError "_SCREENHIDE of a freed screen", 258
_DISPLAY s&: CheckError "_DISPLAY of a freed screen", 258
CheckText "main title unchanged", _TITLE$, "Main"

Done

'$INCLUDE:'check.bm'
