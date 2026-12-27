' round 2: order array, layers, styles, opacity, _NEWSCREEN flags, _SIZEABLE stretch
ON ERROR GOTO trap
DIM SHARED errHit AS LONG
SCREEN _NEWIMAGE(320, 240, 32)
CLS , _RGB32(255, 0, 0)
mainH& = 0 ' the main window is screen 0
a& = _NEWIMAGE(200, 150, 32): _DEST a&: CLS , _RGB32(0, 255, 0)
b& = _NEWIMAGE(160, 120, 256): _DEST b&: CLS , 1
c& = _NEWIMAGE(120, 90, 32): _DEST c&: CLS , _RGB32(255, 255, 0)
_DEST 0
OPEN "log.txt" FOR OUTPUT AS #1
sa& = _NEWSCREEN(a&): sb& = _NEWSCREEN(b&): sc& = _NEWSCREEN(c&)
DIM o(3) AS LONG
o(0) = sc&: o(1) = a&: o(2) = sc&: o(3) = sb& ' an image handle and a repeat are skipped
_SCREENORDER o()
_DELAY 0.4
PRINT #1, "1 array top=c "; (_SCREENTOP = sc&)
Sync 1
DIM z(4) AS LONG ' all 0: the main window
_SCREENORDER z()
_DELAY 0.4
PRINT #1, "2 zeros main to top "; (_SCREENTOP = mainH&)
PRINT #1, "2 default layer "; _SETSCREENORDER(sa&); _SETSCREENORDER(mainH&)
_SETSCREENORDER sa&, 10
_SCREENORDER sc&, _TOP
_DELAY 0.4
PRINT #1, "2 layer a=10 top=a "; (_SCREENTOP = sa&); " layer "; _SETSCREENORDER(sa&)
Sync 2
' harness clicks main at 300,200 and types k
t# = TIMER: k$ = ""
DO: k$ = INKEY$: _LIMIT 100: LOOP UNTIL k$ <> "" OR TIMER - t# > 3
PRINT #1, "3 after click main: top=a "; (_SCREENTOP = sa&); " key="; k$
Sync 3
_SETSCREENORDER sa&, 200
_DELAY 0.4
PRINT #1, "4 a to layer 200 top=main "; (_SCREENTOP = mainH&)
Sync 4
_SCREENSTYLE sc&, _BORDERLESS OR _SIZEABLE
PRINT #1, "5 style c="; _SCREENSTYLE(sc&)
_SCREENOPACITY sc&, 128
PRINT #1, "5 opacity c="; _SCREENOPACITY(sc&)
_RESIZE OFF, , sc&: r1& = _SCREENSTYLE(sc&)
_RESIZE ON, , sc&
PRINT #1, "5 resize off/on c="; r1&; _SCREENSTYLE(sc&)
_SCREENSTYLE mainH&, _SCREENSTYLE(mainH&) OR _ALWAYSONTOP
PRINT #1, "5 main style has ontop "; ((_SCREENSTYLE(mainH&) AND _ALWAYSONTOP) <> 0)
_SCREENSTYLE mainH&, _SCREENSTYLE(mainH&) AND NOT _ALWAYSONTOP
_SCREENOPACITY mainH&, 200
PRINT #1, "5 main opacity="; _SCREENOPACITY(mainH&)
_SCREENOPACITY mainH&, 255
d& = _NEWIMAGE(100, 80, 32): _DEST d&: CLS , _RGBA32(0, 0, 255, 128): _DEST 0
sd& = _NEWSCREEN(d&, _ONBOTTOM OR _TRANSPARENT OR _BORDERLESS, 200)
PRINT #1, "6 flags newscreen ok "; (sd& < 0); " style="; _SCREENSTYLE(sd&); " opacity="; _SCREENOPACITY(sd&); " top still main "; (_SCREENTOP = mainH&)
e& = _NEWIMAGE(90, 70, 32)
se& = _NEWSCREEN(e&, _SIZEABLE)
PRINT #1, "6 sizeable ok "; (se& < 0); " style="; _SCREENSTYLE(se&); " opacity="; _SCREENOPACITY(se&)
errHit = 0: r& = _NEWSCREEN(_NEWIMAGE(10, 10, 32), -1)
PRINT #1, "6 bad option err="; errHit
errHit = 0: _SCREENSTYLE se&, _HIDDEN: e1& = errHit
PRINT #1, "6 consts"; _HIDDEN; _ONBOTTOM; _NOFOCUS; _MINIMIZED; " style err="; e1&
_FREESCREEN se&
_SETSCREENORDER sc&, 0
_DELAY 0.4
Sync 6
' harness resized c (borderless+sizeable) to 240x180 and moved the mouse to 120,90 inside it
t# = TIMER
DO
    WHILE _MOUSEINPUT(sc&): WEND
    IF _MOUSESCREEN = sc& AND _MOUSEX(sc&) = 60 AND _MOUSEY(sc&) = 45 THEN EXIT DO
    _LIMIT 100
LOOP UNTIL TIMER - t# > 3
PRINT #1, "7 stretched mouse "; _MOUSEX(sc&); _MOUSEY(sc&); " screen=c "; (_MOUSESCREEN = sc&)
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
