' mw8: _SCREENICON [windowHandle&], program-wide _ICON and _MOUSEHIDE/_MOUSESHOW.
' Driven by harness8.py under fakewm.c (minimize/restore need a window manager).
DIM SHARED errnum AS LONG
SCREEN _NEWIMAGE(300, 200, 32)
_SCREENMOVE 20, 60
OPEN "log.txt" FOR OUTPUT AS #1
ON ERROR GOTO eh
a& = _NEWSCREEN(_NEWIMAGE(200, 150, 32)): _DEST a&: _SCREENMOVE 360, 60: _DEST _DISPLAY
b& = _NEWSCREEN(_NEWIMAGE(160, 120, 32)): _DEST b&: _SCREENMOVE 600, 60: _DEST _DISPLAY
ic& = _NEWIMAGE(32, 32, 32): _DEST ic&: CLS , _RGB32(255, 0, 0): _DEST _DISPLAY
_ICON ic&
c& = _NEWSCREEN(_NEWIMAGE(120, 90, 32)): _DEST c&: _SCREENMOVE 800, 60: _DEST _DISPLAY ' opened after _ICON
_DELAY 0.7
PRINT #1, "H"; _DISPLAY; a&; b&; c&

' 1: _SCREENICON minimizes the whole program as a group
_SCREENICON
_DELAY 0.7
PRINT #1, "I1"; _SCREENICON; _SCREENICON(a&); _SCREENICON(_DISPLAY)
state 1 ' harness: all iconic; the user restores A from the taskbar
_DELAY 0.7
PRINT #1, "I2"; _SCREENICON; _SCREENICON(_DISPLAY); _SCREENICON(b&); _SCREENICON(c&)
state 2 ' harness: the whole group is back

' 3: _SCREENICON b& minimizes just B
_SCREENICON b&
_DELAY 0.7
PRINT #1, "I3"; _SCREENICON; _SCREENICON(b&); _SCREENICON(a&)
state 3 ' harness: only B iconic; the user restores B (only B) and minimizes A himself
_DELAY 0.7
PRINT #1, "I4"; _SCREENICON(a&); _SCREENICON(b&); _SCREENICON(_DISPLAY)

' 4: the group leaves out A, which the user minimized on his own
_SCREENICON
_DELAY 0.7
state 4 ' harness: all iconic; the user restores the main window
_DELAY 0.7
PRINT #1, "I5"; _SCREENICON(_DISPLAY); _SCREENICON(a&); _SCREENICON(b&); _SCREENICON(c&)

errnum = 0: _SCREENICON 5: PRINT #1, "E1"; errnum
_CLOSESCREEN c&
errnum = 0: _SCREENICON c&: PRINT #1, "E2"; errnum
errnum = 0: z& = _SCREENICON(c&): PRINT #1, "E3"; z&; errnum
errnum = 0: z& = _SCREENICON(5): PRINT #1, "E4"; errnum

' 5..8: the mouse pointer is program-wide
_MOUSEHIDE
_DELAY 0.3
state 5 ' harness: restores A (user), pointer hidden over main, A, B
_MOUSESHOW "CROSSHAIR"
d& = _NEWSCREEN(_NEWIMAGE(100, 80, 32)): _DEST d&: _SCREENMOVE 360, 400: _DEST _DISPLAY
_DELAY 0.7
state 6 ' harness: the same crosshair over main, A, D (opened after _MOUSESHOW)
_MOUSEHIDE
e& = _NEWSCREEN(_NEWIMAGE(90, 70, 32)): _DEST e&: _SCREENMOVE 600, 400: _DEST _DISPLAY
_DELAY 0.7
state 7 ' harness: hidden over A and E (opened while hidden); icons of D and E
_MOUSESHOW
_DELAY 0.3
state 8 ' harness: visible again over main, A, E, with the shape kept (crosshair)
cur& = _NEWIMAGE(16, 16, 32): _DEST cur&: CLS , _RGB32(255, 0, 0): _DEST _DISPLAY
_MOUSECURSOR cur&
_DELAY 0.5
state 9 ' harness: the same 16x16 custom pointer over main, A, E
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
