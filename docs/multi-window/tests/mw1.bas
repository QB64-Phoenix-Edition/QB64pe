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
mainH& = _DISPLAY
_NEWSCREEN a&: ha& = a&
_NEWSCREEN b&, _BOTTOM: hb& = b&
PRINT #1, "1 ha="; (ha& = a&); " hb="; (hb& = b&); " top=a "; (_SCREENTOP = ha&); " ex "; _SCREENEXISTS(ha&); _SCREENEXISTS(hb&); _SCREENEXISTS(mainH&); _SCREENEXISTS
errHit = 0: _NEWSCREEN a&: e1& = errHit
errHit = 0: _NEWSCREEN _NEWIMAGE(80, 25, 0): e2& = errHit
errHit = 0: _NEWSCREEN 12345: e3& = errHit
errHit = 0: _NEWSCREEN -9999: e4& = errHit
PRINT #1, "1 again err="; e1&; " text err="; e2&; " positive err="; e3&; " invalid err="; e4&
Sync 1
_SCREENORDER hb&, _TOP
_DELAY 0.3
PRINT #1, "2 top=b "; (_SCREENTOP = hb&)
Sync 2
_DEST 0
PRINT #1, "3 dest0=b "; (_DEST = hb&)
LINE (0, 0)-(159, 119), 14, BF
_DEST mainH&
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
' harness typed x while a is focused
t# = TIMER: k$ = ""
DO
    k$ = INKEY$
    _LIMIT 100
LOOP UNTIL k$ <> "" OR TIMER - t# > 3
PRINT #1, "7 key="; k$
_CLOSESCREEN ha&
PRINT #1, "8 a closed "; (_SCREENEXISTS(ha&) = 0)
_CLOSESCREEN mainH&
_DELAY 0.3
PRINT #1, "8 main closed "; (_SCREENEXISTS(mainH&) = 0); " top=b "; (_SCREENTOP = hb&)
errHit = 0: _CLOSESCREEN hb&
PRINT #1, "8 last close err="; errHit; " b still open "; _SCREENEXISTS(hb&)
errHit = 0: _FREEIMAGE b&
PRINT #1, "9 free last err="; errHit
_NEWSCREEN mainH&: r& = mainH&
_DELAY 0.3
PRINT #1, "10 main reopened "; (r& = mainH&); _SCREENEXISTS(mainH&)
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
