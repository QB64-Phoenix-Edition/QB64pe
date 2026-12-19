' mw9: _MOUSEMOVE follows _DEST's window. Driven by harness9.py under fakewm.c (focus set by the harness).
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 20, 60
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh
a& = _NEWSCREEN(_NEWIMAGE(200, 100, 32), , _SIZEABLE): _DEST a&: _SCREENMOVE 400, 60: _DEST _DISPLAY
noWin& = _NEWIMAGE(50, 50, 32)
_DELAY 0.5
PRINT #1, "H"; _DISPLAY; a&
state 1 ' harness: main window has the focus; A is stretched to 400x200
_DEST a&: _MOUSEMOVE 50, 25: _DEST _DISPLAY
report "P1"
state 2 ' harness: pointer at A + (100, 50); then A gets the focus
_DEST a&: _MOUSEMOVE 150, 75: _DEST _DISPLAY
report "P2"
state 3 ' harness: pointer at A + (300, 150); then the main window gets the focus
_MOUSEMOVE 30, 40
report "P3"
state 4 ' harness: pointer at main + (30, 40); then A gets the focus
_MOUSEMOVE 60, 70
report "P4"
state 5 ' harness: pointer at main + (60, 70) although A has the focus; then another program gets the focus
_DEST a&: _MOUSEMOVE 10, 10: _DEST _DISPLAY
_MOUSEMOVE 5, 5
_DELAY 0.4
state 6 ' harness: pointer did not move (the program does not have the focus); then main gets the focus
_DEST noWin&: _MOUSEMOVE 25, 35: _DEST _DISPLAY ' _DEST not shown in a window: the main window
_DELAY 0.4
errnum = 0: _DEST a&: _MOUSEMOVE 200, 10: _DEST _DISPLAY: PRINT #1, "E1"; errnum
errnum = 0: _DEST a&: _MOUSEMOVE -1, 0: _DEST _DISPLAY: PRINT #1, "E2"; errnum
state 7 ' harness: pointer at main + (25, 35); errors
PRINT #1, "END"
CLOSE #1
state 8
SYSTEM

eh:
errnum = ERR
RESUME NEXT

SUB report (tag$)
    _DELAY 0.5
    s& = 0: x! = -1: y! = -1: mx! = 0: my! = 0: n& = 0
    DO WHILE _MOUSEINPUT
        s& = _MOUSEEVENTSCREEN: x! = _MOUSEX: y! = _MOUSEY
        mx! = mx! + ABS(_MOUSEMOVEMENTX): my! = my! + ABS(_MOUSEMOVEMENTY): n& = n& + 1
    LOOP
    PRINT #1, tag$; s&; CLNG(x!); CLNG(y!); CLNG(mx!); CLNG(my!); n&
END SUB

SUB state (n AS LONG)
    IF n < 8 THEN CLOSE #1: OPEN "log.txt" FOR APPEND AS #1 ' flush the log for the harness
    OPEN "state.txt" FOR OUTPUT AS #2: PRINT #2, n: CLOSE #2
    IF n < 8 THEN
        DO
            _LIMIT 50
            a$ = ""
            IF _FILEEXISTS("ack.txt") THEN OPEN "ack.txt" FOR INPUT AS #3: IF NOT EOF(3) THEN LINE INPUT #3, a$
            IF _FILEEXISTS("ack.txt") THEN CLOSE #3
        LOOP UNTIL VAL(a$) = n
    END IF
END SUB
