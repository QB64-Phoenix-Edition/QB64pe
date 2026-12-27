' mw6: _EXIT(screenHandle&). Driven by harness6.py (sends close-box messages).
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 0, 0
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh

imgA& = _NEWIMAGE(200, 150, 32): a& = _NEWSCREEN(imgA&)
_SCREENMOVE 400, 0, a&
imgB& = _NEWIMAGE(160, 120, 32): b& = _NEWSCREEN(imgB&)
_SCREENMOVE 700, 0, b&
_DELAY 0.5
PRINT #1, "X0"; _EXIT(a&)

' 1: close boxes of A and B: they stay open, _EXIT(handle) reports each click once
state 1
PRINT #1, "X1"; _EXIT(a&); _EXIT(a&); _SCREENEXISTS(a&); _SCREENEXISTS(b&); _EXIT
errnum = 0: z& = _EXIT(b&): PRINT #1, "E1"; z&; errnum
errnum = 0: z& = _EXIT(5): PRINT #1, "E2"; errnum
errnum = 0: z& = _EXIT(imgA&): PRINT #1, "E3"; z&; errnum ' an image handle is not a screen handle

' 2: close boxes of the main window and A (the program uses _EXIT, so the main window only sets it)
state 2
PRINT #1, "X2"; _EXIT(0); _SCREENEXISTS(0); _EXIT(a&); _EXIT

' 3: the main window can not be freed; A freed by the program; close box of B
errnum = 0: _FREESCREEN 0: e0& = errnum
_FREESCREEN a&
state 3
PRINT #1, "X3"; _EXIT(b&); _SCREENEXISTS(a&); _EXIT(a&); e0&; _SCREENEXISTS(0)
PRINT #1, "END"
CLOSE #1
state 6
SYSTEM

eh:
errnum = ERR
RESUME NEXT

SUB state (n AS LONG)
    IF n < 6 THEN CLOSE #1: OPEN "log.txt" FOR APPEND AS #1 ' flush the log for the harness
    OPEN "state.txt" FOR OUTPUT AS #2: PRINT #2, n: CLOSE #2
    IF n < 6 THEN
        DO
            _LIMIT 50
            a$ = ""
            IF _FILEEXISTS("ack.txt") THEN OPEN "ack.txt" FOR INPUT AS #3: IF NOT EOF(3) THEN LINE INPUT #3, a$
            IF _FILEEXISTS("ack.txt") THEN CLOSE #3
        LOOP UNTIL VAL(a$) = n
    END IF
END SUB
