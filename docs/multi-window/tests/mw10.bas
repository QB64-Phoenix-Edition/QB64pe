' mw10: keyboard per screen - _KEYSOURCE, _KEYHIT(h&), _KEYDOWN(k&, h&), _FOLLOWFOCUS, _WINDOWHASFOCUS(h&). Driven by harness10.py.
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
DO WHILE _KEYHIT(a&): LOOP ' _KEYHIT has its own buffer (separate from INKEY$): empty both screens'
DO WHILE _KEYHIT: LOOP
' 3: harness holds "z" down in A while the main window is the key source
Sync 3
_DELAY 0.3
d1& = _KEYDOWN(122): d3& = _KEYDOWN(122, a&): d4& = _KEYDOWN(122, 0)
_KEYSOURCE a&
_DELAY 0.3
d2& = _KEYDOWN(122)
PRINT #1, "K2 main="; d1&; " a="; d2&; " by handle a,main="; d3&; d4&
_KEYSOURCE 0
' 4: harness releases "z" and types "3" into A; _KEYHIT(a&) reads A's keys, the main window has none
Sync 4
_DELAY 0.3
h$ = ""
DO: k& = _KEYHIT(a&): IF k& THEN h$ = h$ + STR$(k&)
LOOP WHILE k&
PRINT #1, "K3 a hits=["; h$; "] main hit="; _KEYHIT; " main inkey=["; INKEY$; "]"
' 5: harness clicks the main window, types "4", clicks A and types "5"; _FOLLOWFOCUS reads the focused window (A)
Sync 5
_KEYSOURCE _FOLLOWFOCUS
_DELAY 0.3
k$ = "": t# = TIMER
DO: k$ = k$ + INKEY$: _LIMIT 100: LOOP UNTIL TIMER - t# > 0.4
' 6: harness clicks the main window: now its keys are read
Sync 6
_DELAY 0.3
m$ = "": t# = TIMER
DO: m$ = m$ + INKEY$: _LIMIT 100: LOOP UNTIL TIMER - t# > 0.4
PRINT #1, "K4 follow a=["; k$; "] main=["; m$; "] src="; _KEYSOURCE
PRINT #1, "W focus main,a,any="; _WINDOWHASFOCUS(0); _WINDOWHASFOCUS(a&); _WINDOWHASFOCUS
_KEYSOURCE a&
_CLOSESCREEN a&
PRINT #1, "K5 closed source -> "; _KEYSOURCE; " focus of closed="; _WINDOWHASFOCUS(a&)
errnum = 0: _KEYSOURCE a&: PRINT #1, "E1"; errnum
errnum = 0: _KEYSOURCE 5: PRINT #1, "E2"; errnum
errnum = 0: x& = _KEYHIT(a&): PRINT #1, "E3"; errnum
errnum = 0: x& = _KEYDOWN(65, 5): PRINT #1, "E4"; errnum
errnum = 0: x& = _WINDOWHASFOCUS(5): PRINT #1, "E5"; errnum
PRINT #1, "END"
CLOSE #1
Sync 7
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
