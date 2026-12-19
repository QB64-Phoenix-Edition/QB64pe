' mw5: _SCREENRESIZE, _RESIZE(handle) / _RESIZEWIDTH(handle) / _RESIZEHEIGHT(handle),
'      _MOUSEEVENTSCREEN and _MOUSEMOVEMENTX/Y across windows. Driven by harness5.py.
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 0, 0
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh

img& = _NEWIMAGE(200, 150, 32)
_DEST img&
CLS , _RGB32(10, 20, 30)
PSET (5, 5), _RGB32(255, 0, 0)
_DEST 0
h& = _NEWSCREEN(img&, , _SIZEABLE)
_DEST h&: _SCREENMOVE 400, 0: _DEST 0
_DELAY 0.5
PRINT #1, "D"; _DISPLAY; h&

DIM m AS _MEM
m = _MEMIMAGE(img&)
PRINT #1, "T"; _MEMEXISTS(m)
_SCREENRESIZE h&, 320, 100
PRINT #1, "W"; _WIDTH(h&); _HEIGHT(h&)
_SOURCE h&
PRINT #1, "P"; (POINT(5, 5) = _RGB32(255, 0, 0)); (POINT(250, 50) = 0); (POINT(100, 99) = _RGB32(10, 20, 30))
_SOURCE 0
PRINT #1, "M"; _MEMEXISTS(m)
_DELAY 0.7
PRINT #1, "R"; _RESIZE(h&); _RESIZEWIDTH(h&); _RESIZEHEIGHT(h&)

errnum = 0: _SCREENRESIZE _DISPLAY, 10, 10: PRINT #1, "E1"; errnum
errnum = 0: x& = _RESIZE(5): PRINT #1, "E2"; errnum
t& = _NEWIMAGE(10, 10, 0)
errnum = 0: _SCREENRESIZE t&, 20, 20: PRINT #1, "E3"; errnum
errnum = 0: _SCREENRESIZE h&, 0, 10: PRINT #1, "E4"; errnum
o& = _NEWIMAGE(10, 10, 256)
_DEST o&: PSET (1, 1), 4: _DEST 0
_SCREENRESIZE o&, 30, 40
_SOURCE o&: PRINT #1, "O"; _WIDTH(o&); _HEIGHT(o&); POINT(1, 1): _SOURCE 0
PRINT #1, "N"; _RESIZE(_DISPLAY); _RESIZE

' 1: the harness resizes the extra window (as a user dragging its border would)
state 1
got& = 0
t# = TIMER
DO
    IF _RESIZE(h&) THEN got& = -1: rw& = _RESIZEWIDTH(h&): rh& = _RESIZEHEIGHT(h&)
    _LIMIT 100
LOOP UNTIL got& OR TIMER - t# > 3
IF got& THEN _SCREENRESIZE h&, rw&, rh&
PRINT #1, "U"; got&; rw&; rh&; _WIDTH(h&); _HEIGHT(h&)
_DELAY 0.7
PRINT #1, "V"; _RESIZE(h&); _RESIZEWIDTH(h&); _RESIZEHEIGHT(h&)

' 2: the harness moves the mouse through the main window and then the extra window
DO WHILE _MOUSEINPUT: LOOP
state 2
t# = TIMER
DO
    DO WHILE _MOUSEINPUT
        PRINT #1, "Q"; _MOUSEEVENTSCREEN; _MOUSEX; _MOUSEY; _MOUSEMOVEMENTX; _MOUSEMOVEMENTY; _MOUSEBUTTON(1)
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
