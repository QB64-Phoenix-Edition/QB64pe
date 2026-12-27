SCREEN _NEWIMAGE(320, 240, 32)
_TITLE "MAIN"
CLS , _RGB32(255, 0, 0)
OPEN "log.txt" FOR OUTPUT AS #1
mainH& = 0 ' the main window is screen 0 (and _DEST 0 is its page)
' ---- single window behaviour first ----
Sync 1
' harness: click 30,40 and type q in main window
t# = TIMER: k$ = "": got = 0
DO
    WHILE _MOUSEINPUT
        IF _MOUSEBUTTON(1) THEN got = -1: mx = _MOUSEX: my = _MOUSEY
    WEND
    IF k$ = "" THEN k$ = INKEY$
    _LIMIT 100
LOOP UNTIL (got AND k$ <> "") OR TIMER - t# > 4
PRINT #1, "1 single: click="; got; mx; my; " key="; k$; " mousescreen=main "; (_MOUSESCREEN = mainH&); " top=main "; (_SCREENTOP = mainH&)
a& = _NEWIMAGE(200, 150, 32)
_DEST a&: CLS , _RGB32(0, 255, 0): _DEST 0
ha& = _NEWSCREEN(a&)
t0$ = _TITLE$(ha&) ' a new window starts with the main window's title
_TITLE "AAA", ha&
_SCREENMOVE 100, 50, ha&
_DELAY 0.5
PRINT #1, "2 title a="; _TITLE$(ha&); " first="; t0$; " x,y="; _SCREENX(ha&); _SCREENY(ha&)
PRINT #1, "2 title main="; _TITLE$; " "; _TITLE$(mainH&)
hid& = _NEWSCREEN(_NEWIMAGE(30, 30, 32), _HIDDEN OR _NOFOCUS)
PRINT #1, "2 hidden option "; _SCREENHIDE(hid&); " main "; _SCREENHIDE
Sync 2
_SCREENHIDE ha&: _DELAY 0.4
PRINT #1, "3 hidden "; _SCREENHIDE(ha&); " main "; _SCREENHIDE
Sync 3
_SCREENSHOW ha&: _DELAY 0.4
Sync 4
' harness clicks inside a at 150,100 (screen) -> image coords 50,50
t# = TIMER: got = 0
DO
    WHILE _MOUSEINPUT(ha&)
        IF _MOUSEBUTTON(1, ha&) THEN got = -1: mx = _MOUSEX(ha&): my = _MOUSEY(ha&): ms& = _MOUSESCREEN
    WEND
    _LIMIT 100
LOOP UNTIL got OR TIMER - t# > 4
n& = 0: WHILE _MOUSEINPUT: n& = n& + 1: WEND
PRINT #1, "5 click in a="; got; mx; my; " mousescreen=a "; (ms& = ha&); " top=a "; (_SCREENTOP = ha&); " main events="; n&
CLOSE #1
SYSTEM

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
