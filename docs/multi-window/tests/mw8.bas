' mw8: _SCREENICON [screenHandle&], _ICON and the mouse pointer per window.
' Driven by harness8.py under fakewm.c (minimize/restore need a window manager).
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 20, 60
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh
a& = _NEWSCREEN(_NEWIMAGE(200, 150, 32)): _SCREENMOVE 360, 60, a&
b& = _NEWSCREEN(_NEWIMAGE(160, 120, 32)): _SCREENMOVE 600, 60, b&
ic& = _NEWIMAGE(48, 48, 32): _DEST ic&: CLS , _RGB32(255, 0, 0): _DEST _DISPLAY
_ICON ic& ' the main window only
c& = _NEWSCREEN(_NEWIMAGE(120, 90, 32)): _SCREENMOVE 800, 60, c& ' opened after _ICON: starts with the main window's icon
ic2& = _NEWIMAGE(64, 64, 32)
_ICON ic2&, , b& ' just B
mn& = _NEWSCREEN(_NEWIMAGE(70, 50, 32), "MINIMIZED")
_DELAY 0.7
PRINT #1, "H"; 0; a&; b&; c&
PRINT #1, "N"; _SCREENICON(mn&)

' 1: _SCREENICON minimizes the whole program as a group
_SCREENICON
_DELAY 0.7
PRINT #1, "I1"; _SCREENICON; _SCREENICON(a&); _SCREENICON(0)
state 1 ' harness: all iconic; the user restores A from the taskbar
_DELAY 0.7
PRINT #1, "I2"; _SCREENICON; _SCREENICON(0); _SCREENICON(b&); _SCREENICON(c&)
state 2 ' harness: the whole group is back

' 3: _SCREENICON b& minimizes just B
_SCREENICON b&
_DELAY 0.7
PRINT #1, "I3"; _SCREENICON; _SCREENICON(b&); _SCREENICON(a&)
state 3 ' harness: only B iconic; the user restores B (only B) and minimizes A himself
_DELAY 0.7
PRINT #1, "I4"; _SCREENICON(a&); _SCREENICON(b&); _SCREENICON(0)

' 4: the group leaves out A, which the user minimized on his own
_SCREENICON
_DELAY 0.7
state 4 ' harness: all iconic; the user restores the main window
_DELAY 0.7
PRINT #1, "I5"; _SCREENICON(0); _SCREENICON(a&); _SCREENICON(b&); _SCREENICON(c&)

errnum = 0: _SCREENICON 5: PRINT #1, "E1"; errnum
_FREESCREEN c&
errnum = 0: _SCREENICON c&: PRINT #1, "E2"; errnum
errnum = 0: z& = _SCREENICON(c&): PRINT #1, "E3"; z&; errnum
errnum = 0: z& = _SCREENICON(5): PRINT #1, "E4"; errnum

' 5..9: the mouse pointer settings belong to each window
_MOUSEHIDE
_DELAY 0.3
state 5 ' harness: restores A (user), pointer hidden over main only
_MOUSESHOW "CROSSHAIR", a&
_MOUSEHIDE , b&
d& = _NEWSCREEN(_NEWIMAGE(100, 80, 32)): _SCREENMOVE 360, 400, d&
_DELAY 0.7
PRINT #1, "C6"; _MOUSEHIDDEN; _MOUSEHIDDEN(a&); _MOUSEHIDDEN(b&); _MOUSEHIDDEN(d&)
state 6 ' harness: main hidden, A crosshair, B hidden, D the standard arrow
cur& = _NEWIMAGE(16, 16, 32): _DEST cur&: CLS , _RGB32(255, 0, 0): _DEST _DISPLAY
_MOUSECURSOR cur&, d&
_DELAY 0.5
state 7 ' harness: D has the 16x16 custom pointer, A keeps the crosshair, main hidden
_MOUSESHOW
_DELAY 0.3
state 8 ' harness: main visible again (standard arrow), B still hidden
PRINT #1, "END"
CLOSE #1
state 10
SYSTEM

eh:
errnum = ERR
RESUME NEXT

SUB state (n AS LONG)
    IF n < 10 THEN CLOSE #1: OPEN "log.txt" FOR APPEND AS #1 ' flush the log for the harness
    OPEN "state.txt" FOR OUTPUT AS #2: PRINT #2, n: CLOSE #2
    IF n < 10 THEN
        DO
            _LIMIT 50
            a$ = ""
            IF _FILEEXISTS("ack.txt") THEN OPEN "ack.txt" FOR INPUT AS #3: IF NOT EOF(3) THEN LINE INPUT #3, a$
            IF _FILEEXISTS("ack.txt") THEN CLOSE #3
        LOOP UNTIL VAL(a$) = n
    END IF
END SUB
