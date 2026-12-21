' mw5: _SCREENSURFACE, _RESIZE(handle) / _RESIZEWIDTH(handle) / _RESIZEHEIGHT(handle),
'      _DEST / _SOURCE bound to a window, mouse events per window. Driven by harness5.py.
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 0, 0
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh

img& = _NEWIMAGE(200, 150, 32)
_DEST img&
CLS , _RGB32(10, 20, 30)
_DEST 0
h& = _NEWSCREEN(img&, "SIZEABLE")
_SCREENMOVE 400, 0, h&
_DELAY 0.5
PRINT #1, "D"; 0; h&

' a new image for the same screen: the window takes its size, the old image is not changed
img2& = _NEWIMAGE(320, 100, 32)
_DEST img2&: CLS , _RGB32(0, 0, 255): PSET (5, 5), _RGB32(255, 0, 0): _DEST 0
_DEST h& ' bound to the window: drawing follows it to its next image
_SCREENSURFACE h&, img2&
PSET (6, 6), _RGB32(0, 255, 0)
PRINT #1, "W"; _WIDTH(h&); _HEIGHT(h&); (_DEST = h&)
_DEST 0
_SOURCE h&
PRINT #1, "P"; (POINT(5, 5) = _RGB32(255, 0, 0)); (POINT(250, 50) = _RGB32(0, 0, 255)); (_SOURCE = h&); (POINT(6, 6) = _RGB32(0, 255, 0))
_SOURCE 0
PRINT #1, "S"; (_SCREENSURFACE(h&) = img2&); _WIDTH(img&); _HEIGHT(img&)
_FREEIMAGE img& ' no longer shown: the window stays open
PRINT #1, "M"; _SCREENEXISTS(h&)
_DELAY 0.7
PRINT #1, "R"; _RESIZE(h&); _RESIZEWIDTH(h&); _RESIZEHEIGHT(h&)

errnum = 0: _SCREENSURFACE h&, _NEWIMAGE(80, 25, 0): PRINT #1, "E1"; errnum
errnum = 0: x& = _RESIZE(5): PRINT #1, "E2"; errnum
errnum = 0: _SCREENSURFACE h&, _DISPLAY: PRINT #1, "E3"; errnum
o& = _NEWIMAGE(10, 10, 32): s2& = _NEWSCREEN(o&)
errnum = 0: _SCREENSURFACE h&, o&: PRINT #1, "E4"; errnum
_DEST s2&: d1& = (_DEST = s2&)
_FREESCREEN s2&
PRINT #1, "F"; d1&; (_DEST = _DISPLAY)
errnum = 0: _SCREENSURFACE h& - 2, img2&: PRINT #1, "E5"; errnum
errnum = 0: x& = _RESIZE(_DISPLAY): PRINT #1, "E6"; errnum
PRINT #1, "N"; _RESIZE(0); _RESIZE
m2& = _NEWIMAGE(300, 200, 32)
_DEST m2&: CLS , _RGB32(0, 80, 0): _DEST 0
_SCREENSURFACE 0, m2& ' the main window: the same as SCREEN m2&
PRINT #1, "Z"; (_DISPLAY = m2&); (_SCREENSURFACE(0) = m2&)

' 1: the harness resizes the extra window (as a user dragging its border would)
state 1
got& = 0
t# = TIMER
DO
    IF _RESIZE(h&) THEN got& = -1: rw& = _RESIZEWIDTH(h&): rh& = _RESIZEHEIGHT(h&)
    _LIMIT 100
LOOP UNTIL got& OR TIMER - t# > 3
IF got& THEN ' draw at the new size: a new image of that size, the old one freed
    n& = _NEWIMAGE(rw&, rh&, 32)
    _SCREENSURFACE h&, n&
    _FREEIMAGE img2&: img2& = n&
END IF
PRINT #1, "U"; got&; rw&; rh&; _WIDTH(h&); _HEIGHT(h&)
_DELAY 0.7
PRINT #1, "V"; _RESIZE(h&); _RESIZEWIDTH(h&); _RESIZEHEIGHT(h&)

' 2: the harness moves the mouse through the main window and then the extra window
DO WHILE _MOUSEINPUT: LOOP
DO WHILE _MOUSEINPUT(h&): LOOP
state 2
t# = TIMER
DO
    DO WHILE _MOUSEINPUT
        PRINT #1, "Q"; 0; _MOUSEX; _MOUSEY; _MOUSEMOVEMENTX; _MOUSEMOVEMENTY; _MOUSEBUTTON(1)
    LOOP
    DO WHILE _MOUSEINPUT(h&)
        PRINT #1, "Q"; h&; _MOUSEX(h&); _MOUSEY(h&); _MOUSEMOVEMENTX(h&); _MOUSEMOVEMENTY(h&); _MOUSEBUTTON(1, h&)
    LOOP
    _LIMIT 200
LOOP UNTIL TIMER - t# > 4
PRINT #1, "END"
CLOSE #1
state 3
SYSTEM

eh:
errnum = ERR
RESUME NEXT

SUB state (n AS LONG)
    IF n < 3 THEN CLOSE #1: OPEN "log.txt" FOR APPEND AS #1 ' flush the log for the harness
    OPEN "state.txt" FOR OUTPUT AS #2: PRINT #2, n: CLOSE #2
    IF n < 3 THEN
        DO
            _LIMIT 50
            a$ = ""
            IF _FILEEXISTS("ack.txt") THEN OPEN "ack.txt" FOR INPUT AS #3: IF NOT EOF(3) THEN LINE INPUT #3, a$
            IF _FILEEXISTS("ack.txt") THEN CLOSE #3
        LOOP UNTIL VAL(a$) = n
    END IF
END SUB
