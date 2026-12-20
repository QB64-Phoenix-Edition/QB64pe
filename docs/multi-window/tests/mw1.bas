' multi-window stage 1+2 test, driven by harness.py through state.txt / ack.txt
ON ERROR GOTO trap
DIM SHARED errHit AS LONG
SCREEN _NEWIMAGE(320, 240, 32)
_TITLE "MAIN"
CLS , _RGB32(255, 0, 0)
a& = _NEWIMAGE(200, 150, 32)
_DEST a&: CLS , _RGB32(0, 255, 0)
b& = _NEWIMAGE(160, 120, 256)
_DEST b&: CLS , 4
_DEST 0
OPEN "log.txt" FOR OUTPUT AS #1
mainH& = 0 ' the main window is screen 0
ha& = _NEWSCREEN(a&)
hb& = _NEWSCREEN(b&, _BOTTOM)
PRINT #1, "1 ha="; ha&; " hb="; hb&; " top=a "; (_SCREENTOP = ha&); " ex "; _SCREENEXISTS(ha&); _SCREENEXISTS(hb&); _SCREENEXISTS(mainH&); _SCREENEXISTS
PRINT #1, "1 again="; _NEWSCREEN(a&); " text="; _NEWSCREEN(_NEWIMAGE(80, 25, 0))
PRINT #1, "1 surface="; (_SCREENSURFACE(ha&) = a&); (_SCREENSURFACE(hb&) = b&); (_SCREENSURFACE(0) = _DISPLAY); " w,h="; _WIDTH(ha&); _HEIGHT(ha&); _WIDTH(hb&); _HEIGHT(hb&)
errHit = 0: x& = _SCREENSTYLE(a&): e1& = errHit ' an image handle is not a screen handle
errHit = 0: x& = _SCREENSTYLE(ha& + 1): e2& = errHit ' even: never a screen
DIM s AS SINGLE: s = ha&
errHit = 0: x& = _SCREENSTYLE(s): e3& = errHit ' a handle kept in a SINGLE
errHit = 0: x& = _NEWSCREEN(_DISPLAY): e4& = errHit
PRINT #1, "1 errors="; e1&; e2&; e3&; e4&; " single ok="; (CLNG(s) <> ha&)
Sync 1
_SCREENORDER hb&, _TOP
_DELAY 0.3
PRINT #1, "2 top=b "; (_SCREENTOP = hb&)
Sync 2
_DEST hb&
PRINT #1, "3 dest=b image "; (_DEST = b&)
LINE (0, 0)-(159, 119), 14, BF
_DEST 0
PRINT #1, "3 dest0=page 0 "; (_DEST = _DISPLAY)
_DELAY 0.3
Sync 3
_SCREENORDER hb&, _BOTTOM
_DELAY 0.3
PRINT #1, "4 top=a "; (_SCREENTOP = ha&)
Sync 4
' harness clicks the main window (visible area x 200-319)
Sync 5
_DELAY 0.3
PRINT #1, "5 top=main "; (_SCREENTOP = mainH&)
_SCREENORDER ha&, _TOP
_DELAY 0.3
Sync 6
' harness moved the mouse to 50,60 inside a
t# = TIMER
DO
    WHILE _MOUSEINPUT: WEND
    IF _MOUSESCREEN = ha& AND _MOUSEX = 50 AND _MOUSEY = 60 THEN EXIT DO
    _LIMIT 100
LOOP UNTIL TIMER - t# > 3
PRINT #1, "6 mousescreen=a "; (_MOUSESCREEN = ha&); " x,y="; _MOUSEX; _MOUSEY
Sync 7
' harness typed x while a is focused: the key source is the main window, so the key waits in a's buffer
t# = TIMER: k1$ = ""
DO
    k1$ = INKEY$
    _LIMIT 100
LOOP UNTIL k1$ <> "" OR TIMER - t# > 1
src0& = _KEYSOURCE
_KEYSOURCE ha&
t# = TIMER: k2$ = ""
DO
    k2$ = INKEY$
    _LIMIT 100
LOOP UNTIL k2$ <> "" OR TIMER - t# > 2
PRINT #1, "7 main=["; k1$; "] a=["; k2$; "] src0="; src0&; " src=a "; (_KEYSOURCE = ha&); " follow="; _FOLLOWFOCUS
errHit = 0: _KEYSOURCE a&: e1& = errHit
_KEYSOURCE _FOLLOWFOCUS: f& = _KEYSOURCE
_KEYSOURCE ha&
_CLOSESCREEN ha&
PRINT #1, "8 a closed "; (_SCREENEXISTS(ha&) = 0); " keysource back to main "; _KEYSOURCE; " err="; e1&; " follow="; f&
_CLOSESCREEN mainH&
_DELAY 0.3
PRINT #1, "8 main closed "; (_SCREENEXISTS(mainH&) = 0); _SCREENEXISTS; " top=b "; (_SCREENTOP = hb&)
errHit = 0: LINE INPUT l$: e1& = errHit
errHit = 0: SLEEP: e2& = errHit
errHit = 0: i$ = INPUT$(1): e3& = errHit
PRINT #1, "8 no key source: errors="; e1&; e2&; e3&
errHit = 0: _CLOSESCREEN hb&
PRINT #1, "8 last close err="; errHit; " b still open "; _SCREENEXISTS(hb&)
errHit = 0: _FREEIMAGE b&
PRINT #1, "9 free last err="; errHit
SCREEN _NEWIMAGE(320, 240, 32)
CLS , _RGB32(255, 0, 0)
_DELAY 0.3
PRINT #1, "10 main reopened by SCREEN "; _SCREENEXISTS(mainH&); _SCREENEXISTS
c& = _NEWIMAGE(50, 50, 32): hc& = _NEWSCREEN(c&)
errHit = 0: _FREEIMAGE c&: e1& = errHit: s1& = _SCREENEXISTS(hc&)
_CLOSESCREEN hc&
errHit = 0: _FREEIMAGE c&: e2& = errHit
PRINT #1, "10 free shown image err="; e1&; " still open "; s1&; " after close err="; e2&
Sync 10
' harness sends WM_DELETE_WINDOW to b (160x120)
t# = TIMER
DO: _LIMIT 50: LOOP UNTIL _SCREENEXISTS(hb&) = 0 OR TIMER - t# > 3
PRINT #1, "11 b closed by close box "; (_SCREENEXISTS(hb&) = 0); " exit="; _EXIT
Sync 11
' harness sends WM_DELETE_WINDOW to main (last window)
t# = TIMER
e& = 0
DO: e& = _EXIT: _LIMIT 50: LOOP UNTIL e& OR TIMER - t# > 3
PRINT #1, "12 last close box sets _EXIT "; e&
CLOSE #1
SYSTEM

trap:
errHit = ERR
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
