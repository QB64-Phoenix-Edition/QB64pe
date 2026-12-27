' mw10: keyboard per window - INKEY$(h&), _KEYHIT(h&), _KEYDOWN(k&, h&), _KEYCLEAR [b][, h&], INPUT from _SOURCE's window,
'       _WINDOWHASFOCUS(h&). Driven by harness10.py.
' Main window at 0,0 (300x200), A at 400,0 (200x150) (no window manager: both at those positions).
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh
a& = _NEWSCREEN(_NEWIMAGE(200, 150, 32))
_SCREENMOVE 400, 0, a&
_DELAY 0.5
' 1: harness types "1" into the main window
Sync 1
' 2: harness types "2" into A
Sync 2
_DELAY 0.3
k1$ = INKEY$(a&): k1b$ = INKEY$(a&)
k2$ = INKEY$: k2b$ = INKEY$
PRINT #1, "K1 a=["; k1$; k1b$; "] main=["; k2$; k2b$; "]"
DO WHILE _KEYHIT(a&): LOOP ' _KEYHIT has its own buffer (separate from INKEY$): empty both windows'
DO WHILE _KEYHIT: LOOP
' 3: harness holds "z" down in A
Sync 3
_DELAY 0.3
d1& = _KEYDOWN(122): d3& = _KEYDOWN(122, a&): d4& = _KEYDOWN(122, 0)
PRINT #1, "K2 main="; d1&; " by handle a,main="; d3&; d4&
' 4: harness releases "z" and types "3" into A; _KEYHIT(a&) reads A's keys, the main window has none
Sync 4
_DELAY 0.3
h$ = ""
DO: k& = _KEYHIT(a&): IF k& THEN h$ = h$ + STR$(k&)
LOOP WHILE k&
PRINT #1, "K3 a hits=["; h$; "] main hit="; _KEYHIT; " main inkey=["; INKEY$; "]"
pending$ = INKEY$(a&)
_KEYCLEAR , a&
PRINT #1, "C a had keys "; (pending$ <> ""); " after _KEYCLEAR ,a=["; INKEY$(a&); "]"
' 5: LINE INPUT reads the keys of the window _SOURCE is bound to: harness types "hi" + Enter into A
_SOURCE a&
Sync 5
LINE INPUT l$
_SOURCE 0
PRINT #1, "I line input from a=["; l$; "] main inkey=["; INKEY$; "]"
' 5b: SLEEP wakes up on a key in any window: harness types "s" into A
Sync 51
t# = TIMER: SLEEP 5: slept# = TIMER - t#
PRINT #1, "Z sleep woke by a key in a "; (slept# < 3); " key=["; INKEY$(a&); "]"
' 6: harness holds "q" in A, then clicks the main window: A loses the focus, so q is no longer down in A
Sync 6
_DELAY 0.3
q1& = _KEYDOWN(113, a&)
Sync 7
_DELAY 0.3
PRINT #1, "K6 q in a while focused="; q1&; " after the focus moved="; _KEYDOWN(113, a&)
PRINT #1, "W focus main,a,any="; _WINDOWHASFOCUS(0); _WINDOWHASFOCUS(a&); _WINDOWHASFOCUS
_FREESCREEN a&
errnum = 0: f& = _WINDOWHASFOCUS(a&): PRINT #1, "K5 focus of freed err="; errnum
errnum = 0: x$ = INKEY$(a&): PRINT #1, "E1"; errnum
errnum = 0: _KEYCLEAR 1, a&: PRINT #1, "E2"; errnum
errnum = 0: x& = _KEYHIT(a&): PRINT #1, "E3"; errnum
errnum = 0: x& = _KEYDOWN(65, 5): PRINT #1, "E4"; errnum
errnum = 0: x& = _WINDOWHASFOCUS(5): PRINT #1, "E5"; errnum
PRINT #1, "END"
CLOSE #1
Sync 8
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
