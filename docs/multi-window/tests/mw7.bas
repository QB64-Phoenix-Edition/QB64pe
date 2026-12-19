' mw7: _SCREENMOVE _MIDDLE for extra windows under a window manager (fakewm.c). Driven by harness7.py.
SCREEN _NEWIMAGE(400, 300, 32)
DO: _LIMIT 30: LOOP UNTIL _SCREENEXISTS
_SCREENMOVE _MIDDLE
x& = _NEWSCREEN(_NEWIMAGE(200, 100, 32))
_DEST x&: _SCREENMOVE _MIDDLE: _DEST 0 ' right after _NEWSCREEN: frame not reported yet
_DELAY 1
state 1
_SCREENSURFACE x&, _NEWIMAGE(300, 200, 32)
_DEST x&: _SCREENMOVE _MIDDLE: _DEST 0 ' right after _SCREENSURFACE: size not applied yet
_DELAY 1
state 2
_SCREENSURFACE x&, _NEWIMAGE(260, 120, 32)
_DEST x&: _SCREENMOVE _MIDDLE: _SCREENMOVE 50, 100: _DEST 0 ' explicit move wins
_DELAY 1
_DEST x&: sx& = _SCREENX: sy& = _SCREENY: _DEST 0
OPEN "pos.txt" FOR OUTPUT AS #1: PRINT #1, sx&; sy&: CLOSE #1
state 3
SYSTEM

SUB state (n AS LONG)
    OPEN "state.txt" FOR OUTPUT AS #2: PRINT #2, n: CLOSE #2
    DO
        _LIMIT 50
        a$ = ""
        IF _FILEEXISTS("ack.txt") THEN OPEN "ack.txt" FOR INPUT AS #3: IF NOT EOF(3) THEN LINE INPUT #3, a$
        IF _FILEEXISTS("ack.txt") THEN CLOSE #3
    LOOP UNTIL VAL(a$) = n
END SUB
