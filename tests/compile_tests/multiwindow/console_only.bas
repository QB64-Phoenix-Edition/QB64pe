' The multi-window keywords in a $CONSOLE:ONLY program (this one runs on every platform)
$CONSOLE:ONLY
'$INCLUDE:'check.bi'

a& = _NEWIMAGE(10, 10, 32)
Check "_NEWSCREEN can not open a window", _NEWSCREEN(a&), -1
Check "_EXIT", _EXIT(0), 0
Check "_MOUSESCREEN", _MOUSESCREEN, 1
Check "_SCREENTOP", _SCREENTOP, 0
Check "_SCREENEXISTS", _SCREENEXISTS(0), -1
Check "_SCREENEXISTS of an unused handle", _SCREENEXISTS(-16777217), 0
_TITLE "console", 0
CheckError "valid calls", 0

_SCREENSURFACE 0, a&: CheckError "_SCREENSURFACE", 5
_FREESCREEN 0: CheckError "_FREESCREEN 0", 5
_FREESCREEN -16777217: CheckError "_FREESCREEN", 258
x& = _WIDTH(-16777217): CheckError "_WIDTH", 258
x& = _KEYHIT(-16777217): CheckError "_KEYHIT", 258
k$ = INKEY$(-16777217): CheckError "INKEY$", 258
_TITLE "x", -16777217: CheckError "_TITLE", 258
_PUTIMAGE , a&, -16777217: CheckError "_PUTIMAGE", 258

Done

'$INCLUDE:'check.bm'
