' CLOCK.BAS - a borderless, see-through analog clock (multi-window transparency sample)
'
' The clock is an extra window opened with _BORDERLESS OR _TRANSPARENT OR _ALWAYSONTOP: only the
' pixels with alpha > 0 are drawn, so the desktop shows around and through the clock face.
' The main window is a small control panel (the main window itself can not be transparent). It starts
' hidden: click the clock to show it next to the clock, click again (or use its close box) to hide it.
'
' Clock: click it to show / hide the panel, drag it with the left mouse button, right-click it to quit.
' Keys (in either window): + / - opacity, T always on top on/off, Esc quits.
' Needs a compositing desktop (Windows 10/11, most Linux desktops) for the transparency; elsewhere the
' clock shows on a black square and the panel says so.

CONST SIZE = 260 ' clock image size in pixels
CONST PI = 3.14159265358979

$SCREENHIDE
SCREEN _NEWIMAGE(360, 140, 32) ' the control panel (hidden until the clock is clicked)
_TITLE "Clock control"

DIM SHARED face AS LONG
face = _NEWIMAGE(SIZE, SIZE, 32)
DIM clk AS LONG, opacity AS LONG, onTop AS LONG
DIM dragging AS LONG, grabX AS LONG, grabY AS LONG, k AS LONG, quit AS LONG
DIM moved AS LONG, mx AS LONG, my AS LONG, pressX AS LONG, pressY AS LONG, released AS LONG

opacity = 255: onTop = -1
clk = _NEWSCREEN(face, _BORDERLESS OR _TRANSPARENT OR _ALWAYSONTOP)
IF clk = -1 THEN PRINT "Could not open the clock window.": END
_SCREENMOVE _DESKTOPWIDTH - SIZE - 40, 40, clk
_TITLE "Clock", clk ' shown in the taskbar / window list
DrawClock
_DISPLAY clk ' from here on the clock window only changes when we say so (no flicker)
ShowPanel clk

DO
    ' ---- mouse on the clock: drag to move, right-click to quit ----
    ' (only the newest event of each frame moves the window: older events were measured
    '  before the last move and would make it jump)
    moved = 0: released = 0
    WHILE _MOUSEINPUT(clk)
        IF _MOUSEBUTTON(2, clk) THEN quit = -1
        IF _MOUSEBUTTON(1, clk) THEN
            IF NOT dragging THEN ' button pressed: remember where the clock was grabbed and where it was
                dragging = -1: grabX = _MOUSEX(clk): grabY = _MOUSEY(clk)
                pressX = _SCREENX(clk): pressY = _SCREENY(clk)
            END IF
            moved = -1: mx = _MOUSEX(clk): my = _MOUSEY(clk)
        ELSEIF dragging THEN
            dragging = 0: moved = 0: released = -1
        END IF
    WEND
    IF dragging AND moved THEN
        IF mx <> grabX OR my <> grabY THEN _SCREENMOVE _SCREENX(clk) + mx - grabX, _SCREENY(clk) + my - grabY, clk
    END IF
    IF released THEN ' a click (the clock did not move): show / hide the panel
        IF ABS(_SCREENX(clk) - pressX) + ABS(_SCREENY(clk) - pressY) < 4 THEN
            IF _SCREENHIDE THEN ShowPanelAt clk ELSE _SCREENHIDE
        END IF
    END IF
    WHILE _MOUSEINPUT: WEND ' the panel's own mouse events (unused)

    ' ---- keys typed into either window ----
    k = _KEYHIT
    IF k = 0 THEN k = _KEYHIT(clk)
    SELECT CASE k
        CASE 27: quit = -1
        CASE 43, 61 ' + or =
            opacity = opacity + 15: IF opacity > 255 THEN opacity = 255
            _SCREENOPACITY clk, opacity: ShowPanel clk
        CASE 45 ' -
            opacity = opacity - 15: IF opacity < 45 THEN opacity = 45
            _SCREENOPACITY clk, opacity: ShowPanel clk
        CASE 84, 116 ' T
            onTop = NOT onTop
            IF onTop THEN
                _SCREENSTYLE clk, _SCREENSTYLE(clk) OR _ALWAYSONTOP
            ELSE
                _SCREENSTYLE clk, _SCREENSTYLE(clk) AND NOT _ALWAYSONTOP
            END IF
            ShowPanel clk
    END SELECT

    IF _EXIT(clk) THEN quit = -1 ' Alt+F4 on the clock
    IF _EXIT THEN _SCREENHIDE ' close box of the panel: hide it (the clock keeps running)

    DrawClock
    _DISPLAY clk
    _LIMIT 30
LOOP UNTIL quit

_FREESCREEN clk
_FREEIMAGE face
SYSTEM

' shows the panel next to the clock (left of it, or right of it near the left edge of the desktop)
SUB ShowPanelAt (clk AS LONG)
    DIM x AS LONG, y AS LONG
    x = _SCREENX(clk) - _WIDTH(0) - 20
    IF x < 0 THEN x = _SCREENX(clk) + SIZE + 20
    y = _SCREENY(clk) + (SIZE - _HEIGHT(0)) \ 2
    IF y < 0 THEN y = 0
    _SCREENMOVE x, y
    _SCREENSHOW
    ShowPanel clk
END SUB

' the control panel (main window)
SUB ShowPanel (clk AS LONG)
    CLS , _RGB32(30, 30, 40)
    COLOR _RGB32(230, 230, 230), _RGB32(30, 30, 40)
    PRINT " Click the clock to hide this panel."
    PRINT " Drag it to move it. Right-click: quit."
    PRINT " +/- opacity:"; _SCREENOPACITY(clk); "  T always on top: ";
    IF _SCREENSTYLE(clk) AND _ALWAYSONTOP THEN PRINT "on" ELSE PRINT "off"
    PRINT
    IF _SCREENSTYLE(clk) AND _TRANSPARENT THEN
        COLOR _RGB32(120, 220, 120): PRINT " Per-pixel transparency: active"
    ELSE
        COLOR _RGB32(240, 160, 80): PRINT " Per-pixel transparency: not available"
        PRINT " (no compositing desktop)"
    END IF
END SUB

' a filled circle in one colour (LINE spans: no PAINT, so it works on a see-through background)
SUB Disc (cx AS SINGLE, cy AS SINGLE, r AS SINGLE, c AS _UNSIGNED LONG)
    DIM y AS LONG, x AS SINGLE
    FOR y = -r TO r
        x = SQR(r * r - y * y)
        LINE (cx - x, cy + y)-(cx + x, cy + y), c
    NEXT
END SUB

' a hand: a thick line from the centre at an angle (0 = 12 o'clock, clockwise)
SUB Hand (angle AS SINGLE, length AS SINGLE, thick AS SINGLE, c AS _UNSIGNED LONG)
    DIM cx AS SINGLE, cy AS SINGLE, ex AS SINGLE, ey AS SINGLE, t AS SINGLE
    cx = SIZE / 2: cy = SIZE / 2
    ex = cx + SIN(angle) * length: ey = cy - COS(angle) * length
    FOR t = -thick / 2 TO thick / 2 STEP 0.25
        LINE (cx + COS(angle) * t, cy + SIN(angle) * t)-(ex + COS(angle) * t, ey + SIN(angle) * t), c
    NEXT
END SUB

SUB DrawClock
    DIM r AS SINGLE, c AS SINGLE, i AS LONG, a AS SINGLE, r1 AS SINGLE
    DIM h AS SINGLE, m AS SINGLE, s AS SINGLE, t AS DOUBLE
    c = SIZE / 2: r = SIZE / 2 - 4
    _DEST face
    _DONTBLEND ' write the alpha values as given: the corners stay fully see-through
    CLS , _RGBA32(0, 0, 0, 0)
    Disc c, c, r, _RGBA32(240, 240, 255, 230) ' rim
    Disc c, c, r - 6, _RGBA32(15, 20, 40, 150) ' dark, half see-through face
    _BLEND
    FOR i = 0 TO 59 ' minute and hour marks
        a = i * PI / 30
        IF i MOD 5 = 0 THEN r1 = r - 26 ELSE r1 = r - 16
        LINE (c + SIN(a) * r1, c - COS(a) * r1)-(c + SIN(a) * (r - 10), c - COS(a) * (r - 10)), _RGBA32(255, 255, 255, 220)
    NEXT
    t = TIMER ' seconds since midnight
    s = t - INT(t / 60) * 60
    m = (t / 60) - INT(t / 3600) * 60
    h = (t / 3600) - INT(t / 43200) * 12
    Hand h * PI / 6, r * 0.5, 7, _RGBA32(255, 255, 255, 255)
    Hand m * PI / 30, r * 0.75, 4, _RGBA32(220, 230, 255, 255)
    Hand INT(s) * PI / 30, r * 0.85, 1, _RGBA32(255, 80, 60, 255)
    Disc c, c, 6, _RGBA32(255, 80, 60, 255)
    _DEST 0
END SUB
