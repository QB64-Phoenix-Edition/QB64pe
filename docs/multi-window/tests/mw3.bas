' round 2: order array, layers, styles, opacity, _NEWSCREEN flags, _SIZEABLE stretch
ON ERROR GOTO trap
DIM SHARED errHit AS LONG
SCREEN _NEWIMAGE(320, 240, 32)
CLS , _RGB32(255, 0, 0)
mainH& = _DISPLAY
a& = _NEWIMAGE(200, 150, 32): _DEST a&: CLS , _RGB32(0, 255, 0)
b& = _NEWIMAGE(160, 120, 256): _DEST b&: CLS , 1
c& = _NEWIMAGE(120, 90, 32): _DEST c&: CLS , _RGB32(255, 255, 0)
_DEST mainH&
OPEN "log.txt" FOR OUTPUT AS #1
r& = _NEWSCREEN(a&): r& = _NEWSCREEN(b&): r& = _NEWSCREEN(c&)
DIM o(3) AS LONG
o(0) = 0: o(1) = c&: o(2) = 0: o(3) = b&
_SCREENORDER o()
_DELAY 0.4
PRINT #1, "1 array top=c "; (_SCREENTOP = c&)
Sync 1
DIM z(4) AS LONG
_SCREENORDER z()
PRINT #1, "2 zeros no change top=c "; (_SCREENTOP = c&)
PRINT #1, "2 default layer "; _SETSCREENORDER(a&); _SETSCREENORDER(mainH&)
_SETSCREENORDER a&, 10
_SCREENORDER c&, _TOP
_DELAY 0.4
PRINT #1, "2 layer a=10 top=a "; (_SCREENTOP = a&); " layer "; _SETSCREENORDER(a&)
Sync 2
' harness clicks main at 300,200 and types k
t# = TIMER: k$ = ""
DO: k$ = INKEY$: _LIMIT 100: LOOP UNTIL k$ <> "" OR TIMER - t# > 3
PRINT #1, "3 after click main: top=a "; (_SCREENTOP = a&); " key="; k$
Sync 3
_SETSCREENORDER a&, 200
_DELAY 0.4
PRINT #1, "4 a to layer 200 top=main "; (_SCREENTOP = mainH&)
Sync 4
_SCREENSTYLE c&, _BORDERLESS OR _SIZEABLE
PRINT #1, "5 style c="; _SCREENSTYLE(c&)
_SCREENOPACITY c&, 128
PRINT #1, "5 opacity c="; _SCREENOPACITY(c&)
_SCREENSTYLE mainH&, _SCREENSTYLE(mainH&) OR _ALWAYSONTOP
PRINT #1, "5 main style has ontop "; ((_SCREENSTYLE(mainH&) AND _ALWAYSONTOP) <> 0)
_SCREENSTYLE mainH&, _SCREENSTYLE(mainH&) AND NOT _ALWAYSONTOP
_SCREENOPACITY mainH&, 200
PRINT #1, "5 main opacity="; _SCREENOPACITY(mainH&)
_SCREENOPACITY mainH&, 255
d& = _NEWIMAGE(100, 80, 32): _DEST d&: CLS , _RGBA32(0, 0, 255, 128): _DEST mainH&
r& = _NEWSCREEN(d&, _BOTTOM, _TRANSPARENT OR _BORDERLESS, 200)
PRINT #1, "6 flags newscreen ok "; (r& = d&); " style="; _SCREENSTYLE(d&); " opacity="; _SCREENOPACITY(d&); " top still main "; (_SCREENTOP = mainH&)
e& = _NEWIMAGE(90, 70, 32)
r& = _NEWSCREEN(e&, , _SIZEABLE)
PRINT #1, "6 skipped arg ok "; (r& = e&); " style="; _SCREENSTYLE(e&)
errHit = 0: r& = _NEWSCREEN(_NEWIMAGE(10, 10, 32), _TOP, 64)
PRINT #1, "6 bad flags err="; errHit
_CLOSESCREEN e&
_SETSCREENORDER c&, 0
_DELAY 0.4
Sync 6
' harness resized c (borderless+sizeable) to 240x180 and moved the mouse to 120,90 inside it
t# = TIMER
DO
    WHILE _MOUSEINPUT: WEND
    IF _MOUSESCREEN = c& AND _MOUSEX = 60 AND _MOUSEY = 45 THEN EXIT DO
    _LIMIT 100
LOOP UNTIL TIMER - t# > 3
PRINT #1, "7 stretched mouse "; _MOUSEX; _MOUSEY; " screen=c "; (_MOUSESCREEN = c&)
Sync 7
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
