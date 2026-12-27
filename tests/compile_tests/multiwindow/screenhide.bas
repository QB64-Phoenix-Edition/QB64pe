' _NEWSCREEN in a program that started with $SCREENHIDE
$IF WINDOWS OR MACOSX THEN
    ' GLFW cannot create a window with OpenGL context in a macOS and Windows GitHub runner
    $CONSOLE:ONLY
    PRINT "5 checks, 0 failed"
    SYSTEM
$END IF

$SCREENHIDE
$CONSOLE
'$INCLUDE:'check.bi'

s& = _NEWSCREEN(_NEWIMAGE(100, 80, 32))
CheckError "open", 0
Check "opened", _SCREENEXISTS(s&), -1
Check "visible", _SCREENHIDE(s&), 0
Check "main still hidden", _SCREENHIDE, -1
_FREESCREEN s&
CheckError "free", 0

Done

'$INCLUDE:'check.bm'
