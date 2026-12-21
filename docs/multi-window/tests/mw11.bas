' mw11: per-window _DISPLAY / _AUTODISPLAY, image keywords with screen handles, _FULLSCREEN / _ALLOWFULLSCREEN,
'       _RESIZE ..., _SMOOTH, _WINDOWSIZELIMIT, _WINDOWHANDLE, _SCALEDWIDTH, NOFOCUS, INPUT$ from _SOURCE's window.
' Driven by harness11.py (Xvfb 800x600, no window manager). Main window at 0,0 (300x200), A at 400,0.
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 0, 0
CLS , _RGB32(255, 0, 0)
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh
imgA& = _NEWIMAGE(300, 100, 32)
_DEST imgA&: CLS , _RGB32(0, 0, 255): _DEST 0
a& = _NEWSCREEN(imgA&, "nofocus")
_SCREENMOVE 400, 0, a&
_DELAY 0.6
PRINT #1, "F0 nofocus a="; _WINDOWHASFOCUS(a&); " auto="; _AUTODISPLAY(a&); _AUTODISPLAY; " display(a)=img "; (_DISPLAY(a&) = imgA&)

' 1: _DISPLAY a& shows A's image now and stops A's own updates; the main window keeps _AUTODISPLAY
_DISPLAY a&
_DEST a&: CLS , _RGB32(0, 255, 0): _DEST 0 ' green: not shown yet
CLS , _RGB32(255, 255, 0) ' main: yellow, shown by itself
_DELAY 0.5
PRINT #1, "D1 auto a,main="; _AUTODISPLAY(a&); _AUTODISPLAY
state 1 ' harness: A still blue, main yellow
_AUTODISPLAY a&
_DELAY 0.5
state 2 ' harness: A green
_DISPLAY ' the main window only: it stops, A goes on
CLS , _RGB32(255, 0, 255) ' main: magenta, not shown
_DEST a&: CLS , _RGB32(0, 255, 255): _DEST 0 ' A: cyan, shown by itself
_DELAY 0.5
PRINT #1, "D2 auto a,main="; _AUTODISPLAY(a&); _AUTODISPLAY
state 3 ' harness: main still yellow, A cyan
_AUTODISPLAY

' 4: image keywords take a screen handle (the image the window shows)
src& = _NEWIMAGE(300, 100, 32): _DEST src&: CLS , _RGB32(10, 20, 30): _DEST 0
_PUTIMAGE (0, 0), src&, a&
_SOURCE imgA&: p1& = (POINT(5, 5) = _RGB32(10, 20, 30)): _SOURCE 0
_PRINTSTRING (0, 0), "W", a&
c& = _COPYIMAGE(a&)
PRINT #1, "I1 putimage="; p1&; " copy w,h="; _WIDTH(c&); _HEIGHT(c&); " pixelsize="; _PIXELSIZE(a&)
_SAVEIMAGE "a.png", a&
PRINT #1, "I2 saved "; _FILEEXISTS("a.png")
DIM m AS _MEM: m = _MEMIMAGE(a&)
PRINT #1, "I3 mem size="; m.SIZE
_MEMFREE m
_FONT 8, a&
PRINT #1, "I5 font="; _FONT(a&); " main font="; _FONT
_FONT 16, a&
b8& = _NEWIMAGE(40, 30, 256): b& = _NEWSCREEN(b8&, "nofocus")
_SCREENMOVE 400, 300, b&
_PALETTECOLOR 1, _RGB32(1, 2, 3), b&
PRINT #1, "I6 palette="; (_PALETTECOLOR(1, b&) = _RGB32(1, 2, 3))
fresh& = _NEWIMAGE(4, 4, 256)
_COPYPALETTE fresh&, b&
PRINT #1, "I7 copypalette="; (_PALETTECOLOR(1, b&) = _PALETTECOLOR(1, fresh&))
_CLEARCOLOR 3, b&
PRINT #1, "I4 clearcolor="; (_CLEARCOLOR(b&) = 3)
PCOPY src&, a&
tri& = _NEWIMAGE(2, 2, 32): _DEST tri&: CLS , _RGB32(200, 100, 50): _DEST 0
_MAPTRIANGLE (0, 0)-(1, 0)-(1, 1), tri& TO(0, 0)-(299, 0)-(299, 99), a&
_SOURCE a&: p2& = (POINT(290, 2) = _RGB32(200, 100, 50)): _SOURCE 0
_SETALPHA 128, , a&
_SOURCE a&: p3& = _ALPHA32(POINT(2, 90)): _SOURCE 0
PRINT #1, "I8 maptriangle="; p2&; " setalpha="; p3&
_SETALPHA 255, , a&
_FREESCREEN b&
errnum = 0: _PUTIMAGE (0, 0), src&, b&: e1& = errnum
errnum = 0: x& = _COPYIMAGE(b&): e2& = errnum
errnum = 0: _PALETTECOLOR 1, 0, b&: e3& = errnum
errnum = 0: x& = _PIXELSIZE(b&): e4& = errnum
PRINT #1, "I9 freed errors="; e1&; e2&; e3&; e4&
_DEST imgA&: CLS , _RGB32(0, 0, 255): _DEST 0

' 5: _FULLSCREEN for A (300x100 on an 800x600 desktop): _STRETCH keeps the shape (800x266), _SQUAREPIXELS 2x (600x200)
_FULLSCREEN _STRETCH, , a&
_DELAY 0.8
PRINT #1, "S1 full="; _FULLSCREEN(a&); _FULLSCREEN; " scaled="; _SCALEDWIDTH(a&); _SCALEDHEIGHT(a&); " smooth="; _SMOOTH(a&)
state 5
_FULLSCREEN _SQUAREPIXELS, _SMOOTH, a&
_DELAY 0.6
PRINT #1, "S2 full="; _FULLSCREEN(a&); " smooth="; _SMOOTH(a&)
state 6
_FULLSCREEN _OFF, , a&
_DELAY 0.8
PRINT #1, "S3 full="; _FULLSCREEN(a&); " back at "; _SCREENX(a&); _SCREENY(a&); " resize event="; _RESIZE(a&)
state 7 ' harness: A back to 300x100 at 400,0

' 8: _WINDOWSIZELIMIT, _WINDOWHANDLE, _RESIZE ON, _SMOOTH
_WINDOWSIZELIMIT (100, 50)-(600, 300), a&
_RESIZE ON, _SMOOTH, a&
PRINT #1, "R1 sizeable="; ((_SCREENSTYLE(a&) AND _SIZEABLE) <> 0); " handle="; _WINDOWHANDLE(0, a&)
_DEST imgA&: FOR y = 0 TO 99: FOR x = 0 TO 299: IF ((x + y) AND 1) THEN PSET (x, y), _RGB32(255, 255, 255) ELSE PSET (x, y), _RGB32(0, 0, 0)
    NEXT: NEXT: _DEST 0
_DELAY 0.4
state 8 ' harness: reads the size hints and the window id, stretches A to 600x200 (smooth: grey)
_RESIZE OFF, , a&
PRINT #1, "R2 sizeable="; ((_SCREENSTYLE(a&) AND _SIZEABLE) <> 0)

' 9: INPUT$ reads the window _SOURCE is bound to; Alt+Enter in A toggles its full screen mode
_SOURCE a&
state 9 ' harness: clicks A, types "ok"
k$ = INPUT$(2)
_SOURCE 0
PRINT #1, "K1 input$ from a=["; k$; "] main=["; INKEY$; "]"
state 10 ' harness: Alt+Enter in A
t# = TIMER: DO: _LIMIT 50: LOOP UNTIL _FULLSCREEN(a&) OR TIMER - t# > 3
PRINT #1, "K2 alt+enter full="; _FULLSCREEN(a&)
_ALLOWFULLSCREEN _OFF, , a&
state 11 ' harness: Alt+Enter in A again (now a key, no full screen change)
_DELAY 0.5
PRINT #1, "K3 after _ALLOWFULLSCREEN _OFF full="; _FULLSCREEN(a&)
_FULLSCREEN , , a& ' plain: _OFF is not given, so the default (_STRETCH) is used
x1& = _FULLSCREEN(a&)
_FULLSCREEN _OFF, , a&
PRINT #1, "K4 default mode="; x1&; " off="; _FULLSCREEN(a&)
errnum = 0
_ACCEPTFILEDROP ON, a&
state 12 ' harness: drops a file on A, and one on the main window (which does not accept drops)
t# = TIMER: DO: _LIMIT 50: LOOP UNTIL _TOTALDROPPEDFILES(a&) OR TIMER - t# > 3
_DELAY 0.5
g1& = _ACCEPTFILEDROP(a&): g2& = _ACCEPTFILEDROP: g3& = _TOTALDROPPEDFILES(a&): g4& = _TOTALDROPPEDFILES
g$ = _DROPPEDFILE$(1, a&)
_FINISHDROP a&
g5& = _TOTALDROPPEDFILES(a&)
_ACCEPTFILEDROP OFF, a&
_DISPLAYORDER _SOFTWARE, _HARDWARE, a&
PRINT #1, "G1 filedrop a,main="; g1&; g2&; " files a,main="; g3&; g4&; " name=["; g$; "] after finish="; g5&; " off="; _ACCEPTFILEDROP(a&); " err="; errnum
errnum = 0: _FULLSCREEN _STRETCH, , 5: f1& = errnum
errnum = 0: x& = _SCALEDWIDTH(imgA&): f2& = errnum
errnum = 0: _WINDOWSIZELIMIT , 3: f3& = errnum
PRINT #1, "E1 errors="; f1&; f2&; f3&
PRINT #1, "END"
CLOSE #1
state 13
SYSTEM

eh:
errnum = ERR
RESUME NEXT

SUB state (n AS LONG)
    IF n < 13 THEN CLOSE #1: OPEN "log.txt" FOR APPEND AS #1 ' flush the log for the harness
    OPEN "state.txt" FOR OUTPUT AS #2: PRINT #2, n: CLOSE #2
    IF n < 13 THEN
        DO
            _LIMIT 50
            a$ = ""
            IF _FILEEXISTS("ack.txt") THEN OPEN "ack.txt" FOR INPUT AS #3: IF NOT EOF(3) THEN LINE INPUT #3, a$
            IF _FILEEXISTS("ack.txt") THEN CLOSE #3
        LOOP UNTIL VAL(a$) = n
    END IF
END SUB
