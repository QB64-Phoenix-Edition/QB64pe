' mw6: _EXIT(screenHandle&). Driven by harness6.py (sends close-box messages).
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 0, 0
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh

imgA& = _NEWIMAGE(200, 150, 32): a& = _NEWSCREEN(imgA&)
_DEST a&: _SCREENMOVE 400, 0
imgB& = _NEWIMAGE(160, 120, 32): b& = _NEWSCREEN(imgB&)
_DEST b&: _SCREENMOVE 700, 0
_DEST 0
_DELAY 0.5
PRINT #1, "X0"; _EXIT(a&)

' 1: close boxes of A (opted in) and B (not)
state 1
PRINT #1, "X1"; _EXIT(a&); _EXIT(a&); _SCREENEXISTS(a&); _SCREENEXISTS(b&); _EXIT
errnum = 0: z& = _EXIT(b&): PRINT #1, "E1"; z&; errnum
errnum = 0: z& = _EXIT(5): PRINT #1, "E2"; errnum
errnum = 0: z& = _EXIT(imgA&): PRINT #1, "E3"; z&; errnum ' an image handle is not a screen handle
PRINT #1, "M"; _EXIT(0) ' opts the main window in

' 2: close boxes of the main window and A
state 2
PRINT #1, "X2"; _EXIT(0); _SCREENEXISTS(0); _EXIT(a&); _EXIT

' 3: main window closed by the program; close box of A, now the last window
_CLOSESCREEN 0
state 3
PRINT #1, "X3"; _EXIT(a&); _SCREENEXISTS(a&); _EXIT

' 4: main window reopened by SCREEN; the program uses _EXIT, so its close box only sets _EXIT (as with one window)
SCREEN _NEWIMAGE(300, 200, 32) ' SCREEN reopens the main window
r& = -1
_DELAY 0.5
state 4
errnum = 0: c& = _EXIT(0)
PRINT #1, "X4"; r& <> 0; _SCREENEXISTS(0); _SCREENEXISTS(a&); _EXIT; c&; errnum
' 5: window C is never opted in; with the main window closed and A closed it is the last window,
'    so its close box sets plain _EXIT (and C stays open)
c& = _NEWSCREEN(_NEWIMAGE(120, 90, 32))
_CLOSESCREEN a&
_CLOSESCREEN 0
_DELAY 0.5
state 5
PRINT #1, "X5"; _EXIT; _SCREENEXISTS(c&); _EXIT(c&)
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
