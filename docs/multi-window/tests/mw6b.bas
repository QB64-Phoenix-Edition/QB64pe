' mw6b: a program that never uses _EXIT: an extra window's close box does nothing, the main window's close box ends it.
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 0, 0
a& = _NEWSCREEN(_NEWIMAGE(200, 150, 32))
_SCREENMOVE 400, 0, a&
OPEN "state.txt" FOR OUTPUT AS #2: PRINT #2, 1: CLOSE #2
DO: _LIMIT 30: LOOP
