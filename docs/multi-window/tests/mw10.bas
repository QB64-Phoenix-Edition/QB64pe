' mw10: _KEYSOURCE - per-screen key buffers, _KEYDOWN, _FOLLOWFOCUS. Driven by harness10.py.
' Main window at 0,0 (300x200), A at 400,0 (200x150) (no window manager: both at those positions).
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh
a& = _NEWSCREEN(_NEWIMAGE(200, 150, 32))
_DEST a&: _SCREENMOVE 400, 0: _DEST 0
_DELAY 0.5
' 1: harness types "1" into the main window (the key source): not read yet
Sync 1
_DELAY 0.3
_KEYSOURCE a& ' "1" waits in the main window's buffer
' 2: harness types "2" into A
Sync 2
_DELAY 0.3
k1$ = INKEY$: k1b$ = INKEY$
_KEYSOURCE 0
k2$ = INKEY$: k2b$ = INKEY$
PRINT #1, "K1 a=["; k1$; k1b$; "] main=["; k2$; k2b$; "]"
' 3: harness holds "z" down in A while the main window is the key source
Sync 3
_DELAY 0.3
d1& = _KEYDOWN(122)
_KEYSOURCE a&
_DELAY 0.3
d2& = _KEYDOWN(122)
PRINT #1, "K2 main="; d1&; " a="; d2&
' 4: harness releases "z", types "3" into A and "4" into the main window
Sync 4
_DELAY 0.3
_KEYSOURCE _FOLLOWFOCUS ' every window's waiting keys come in order: A's, then main's
k$ = "": t# = TIMER
DO
    c$ = INKEY$
    IF c$ <> "" AND c$ <> "z" THEN k$ = k$ + c$
    _LIMIT 100
LOOP UNTIL TIMER - t# > 0.5
PRINT #1, "K3 follow=["; k$; "] "; _KEYSOURCE
' 5: harness types "5" into A and "6" into main: both come in at once
Sync 5
_DELAY 0.3
k$ = "": t# = TIMER
DO
    c$ = INKEY$: k$ = k$ + c$
    _LIMIT 100
LOOP UNTIL TIMER - t# > 0.5
PRINT #1, "K4 follow=["; k$; "]"
_KEYSOURCE a&
_CLOSESCREEN a&
PRINT #1, "K5 closed source -> "; _KEYSOURCE
errnum = 0: _KEYSOURCE a&: PRINT #1, "E1"; errnum
errnum = 0: _KEYSOURCE 5: PRINT #1, "E2"; errnum
PRINT #1, "END"
CLOSE #1
Sync 6
SYSTEM

eh:
errnum = ERR
RESUME NEXT

SUB Sync (n AS LONG)
    OPEN "state.txt" FOR OUTPUT AS #9: PRINT #9, n: CLOSE #9
    t# = TIMER
    DO
        _LIMIT 50
        IF _FILEEXISTS("ack.txt") THEN
            OPEN "ack.txt" FOR INPUT AS #9: LINE INPUT #9, a$: CLOSE #9
            IF VAL(a$) = n THEN EXIT DO
        END IF
    LOOP UNTIL TIMER - t# > 20
END SUB
