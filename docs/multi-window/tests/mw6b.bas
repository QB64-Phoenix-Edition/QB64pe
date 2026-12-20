' mw6b: a program that never uses _EXIT: the main window's close box ends it, even with another window open.
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 0, 0
a& = _NEWSCREEN(_NEWIMAGE(200, 150, 32))
_DEST a&: _SCREENMOVE 400, 0: _DEST 0
OPEN "state.txt" FOR OUTPUT AS #2: PRINT #2, 1: CLOSE #2
DO: _LIMIT 30: LOOP
