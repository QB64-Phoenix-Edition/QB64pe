'=====================================================================================
' CUBES3.BAS - multi-window test app (in the spirit of Mesa's glthreads)
' Needs QB64-PE 4.7.0-GLFW with the native video + multiple windows additions.
'
' One solid 3-D cube is rendered in software into an off-screen image every frame and
' blitted (_PUTIMAGE) into three windows: the main window and two _NEWSCREEN windows.
' The windows sit side by side, each a little lower than the one on its left.
'
' Keys (any window):  Esc = quit   S = snap on/off   O = outline on/off   Space = pause   R = re-arrange
' Mouse: drag any window by its title bar - with snap on the other two follow it.
' The close box of an extra window frees just that window (_EXIT(handle) + _FREESCREEN); the main window's
' close box quits.
'=====================================================================================
OPTION _EXPLICIT

CONST W = 512, H = 384 '        window / image size
CONST NWIN = 3 '                number of windows
CONST GAPX = 16 '               gap between windows (leaves room for the window frames)
CONST STAGGERY = 40 '           each window this much lower than the one on its left
CONST SETTLE = 8 '              frames to ignore a window after the program moved it

DIM SHARED vx(7) AS SINGLE, vy(7) AS SINGLE, vz(7) AS SINGLE ' cube corners
DIM SHARED rx(7) AS SINGLE, ry(7) AS SINGLE, rz(7) AS SINGLE ' rotated corners
DIM SHARED sx(7) AS SINGLE, sy(7) AS SINGLE '                  projected corners
DIM SHARED fc(5, 3) AS INTEGER '                               4 corners per face
DIM SHARED fnx(5) AS SINGLE, fny(5) AS SINGLE, fnz(5) AS SINGLE ' face normals
DIM SHARED fcol(5) AS _UNSIGNED LONG '                         face colours
DIM SHARED tex(5) AS LONG '                                    2x2 solid colour image per face
DIM SHARED ax AS SINGLE, ay AS SINGLE, az AS SINGLE '          rotation angles
DIM SHARED outline AS LONG '                                   draw darker face edges (O key)

DIM win(1 TO NWIN) AS LONG '                 screen handles; win(1) = 0 = main window
DIM surf(1 TO NWIN) AS LONG '                the image each screen shows
DIM lastX(1 TO NWIN) AS LONG, lastY(1 TO NWIN) AS LONG
DIM ignore(1 TO NWIN) AS LONG
DIM frameImg AS LONG, i AS LONG, j AS LONG, k$
DIM baseX AS LONG, baseY AS LONG, x AS LONG, y AS LONG, mover AS LONG, anyOpen AS LONG
DIM snapOn AS LONG, paused AS LONG, frames AS LONG, fps AS LONG, t0 AS DOUBLE, lastT AS DOUBLE, dt AS DOUBLE

' ---- cube data ---------------------------------------------------------------------
RESTORE cubeData
FOR i = 0 TO 7: READ vx(i), vy(i), vz(i): NEXT
FOR i = 0 TO 5
    FOR j = 0 TO 3: READ fc(i, j): NEXT
    READ fnx(i), fny(i), fnz(i)
NEXT
fcol(0) = _RGB32(230, 40, 40) '   front  red
fcol(1) = _RGB32(40, 200, 60) '   back   green
fcol(2) = _RGB32(50, 90, 230) '   right  blue
fcol(3) = _RGB32(240, 220, 40) '  left   yellow
fcol(4) = _RGB32(230, 120, 30) '  top    orange
fcol(5) = _RGB32(170, 60, 210) '  bottom purple
FOR i = 0 TO 5: tex(i) = _NEWIMAGE(2, 2, 32): NEXT

' ---- windows -----------------------------------------------------------------------
SCREEN _NEWIMAGE(W, H, 32)
DO: _LIMIT 30: LOOP UNTIL _SCREENEXISTS ' wait until the main window is up
win(1) = 0: surf(1) = _DISPLAY
FOR i = 2 TO NWIN
    surf(i) = _NEWIMAGE(W, H, 32)
    win(i) = _NEWSCREEN(surf(i))
    IF win(i) = -1 THEN PRINT "Could not open window"; i: END
NEXT
frameImg = _NEWIMAGE(W, H, 32) ' the cube is rendered here once per frame

snapOn = -1
outline = 0
baseX = 60: baseY = 60
Arrange win(), lastX(), lastY(), ignore(), baseX, baseY
SetTitles win(), snapOn
_DISPLAY ' manual display from here on: one _DISPLAY per window and frame
FOR i = 2 TO NWIN: _DISPLAY win(i): NEXT

t0 = TIMER(.001): lastT = t0
DO
    ' ---- keys: every window has its own keys (INKEY$ = main window, INKEY$(handle) = that window)
    k$ = UCASE$(INKEY$)
    FOR i = 2 TO NWIN
        IF _SCREENEXISTS(win(i)) THEN
            IF k$ = "" THEN k$ = UCASE$(INKEY$(win(i)))
        END IF
    NEXT
    SELECT CASE k$
        CASE CHR$(27): EXIT DO
        CASE " ": paused = NOT paused
        CASE "S"
            snapOn = NOT snapOn
            SetTitles win(), snapOn
            IF snapOn THEN Rebase win(), baseX, baseY: Arrange win(), lastX(), lastY(), ignore(), baseX, baseY
        CASE "O": outline = NOT outline
        CASE "R": baseX = 60: baseY = 60: Arrange win(), lastX(), lastY(), ignore(), baseX, baseY
    END SELECT
    IF _EXIT THEN EXIT DO ' close box of the main window
    FOR i = 2 TO NWIN ' close box of an extra window: it stays open until the program frees it
        IF _SCREENEXISTS(win(i)) THEN
            IF _EXIT(win(i)) THEN _FREESCREEN win(i): _FREEIMAGE surf(i)
        END IF
    NEXT

    ' ---- snap: if one window was moved, the others follow ------------------------------
    mover = 0
    FOR i = 1 TO NWIN
        IF _SCREENEXISTS(win(i)) THEN
            GetPos win(i), x, y
            IF ignore(i) > 0 THEN
                ignore(i) = ignore(i) - 1
                IF ignore(i) = 0 THEN lastX(i) = x: lastY(i) = y ' adopt where the desktop actually put it
            ELSEIF ABS(x - lastX(i)) > 2 OR ABS(y - lastY(i)) > 2 THEN
                IF mover = 0 THEN mover = i
                lastX(i) = x: lastY(i) = y
            END IF
        END IF
    NEXT
    IF mover <> 0 AND snapOn THEN
        GetPos win(mover), x, y
        baseX = x - (mover - 1) * (W + GAPX)
        baseY = y - (mover - 1) * STAGGERY
        FOR i = 1 TO NWIN
            IF i <> mover AND _SCREENEXISTS(win(i)) THEN
                MoveWin win(i), baseX + (i - 1) * (W + GAPX), baseY + (i - 1) * STAGGERY
                lastX(i) = baseX + (i - 1) * (W + GAPX): lastY(i) = baseY + (i - 1) * STAGGERY
                ignore(i) = SETTLE
            END IF
        NEXT
    END IF

    ' ---- render once ------------------------------------------------------------------
    dt = TIMER(.001) - lastT: lastT = TIMER(.001)
    IF dt < 0 OR dt > .5 THEN dt = 1 / 60 ' midnight / stall
    IF NOT paused THEN ax = ax + .9 * dt: ay = ay + 1.3 * dt: az = az + .4 * dt
    RenderCube frameImg

    ' ---- blit into every open window + a small label ------------------------------------
    anyOpen = 0
    FOR i = 1 TO NWIN
        IF _SCREENEXISTS(win(i)) THEN
            anyOpen = -1
            _PUTIMAGE (0, 0), frameImg, surf(i)
            _DEST win(i) ' _DEST bound to the window: draws into the image it shows
            COLOR _RGB32(255, 255, 255): _PRINTMODE _KEEPBACKGROUND
            _PRINTSTRING (4, 4), "Window" + STR$(i) + "  " + LTRIM$(STR$(fps)) + " fps"
            IF paused THEN _PRINTSTRING (4, H - 20), "paused"
            IF outline THEN _PRINTSTRING (W - 100, 4), "outline"
        END IF
    NEXT
    _DEST 0
    FOR i = 1 TO NWIN ' show the new frame in every open window
        IF _SCREENEXISTS(win(i)) THEN _DISPLAY win(i)
    NEXT
    IF NOT anyOpen THEN EXIT DO

    frames = frames + 1
    IF TIMER(.001) - t0 >= 1 OR TIMER(.001) < t0 THEN fps = frames: frames = 0: t0 = TIMER(.001)
    _LIMIT 60
LOOP
SYSTEM

cubeData:
' corners x, y, z
DATA -1,-1,-1,  1,-1,-1,  1,1,-1,  -1,1,-1
DATA -1,-1,1,   1,-1,1,   1,1,1,   -1,1,1
' faces: 4 corners, then the outward normal
DATA 4,5,6,7, 0,0,1
DATA 1,0,3,2, 0,0,-1
DATA 5,1,2,6, 1,0,0
DATA 0,4,7,3, -1,0,0
DATA 7,6,2,3, 0,1,0
DATA 0,1,5,4, 0,-1,0

'-------------------------------------------------------------------------------------
' Software renderer: rotate, project, cull back faces, shade, fill with _MAPTRIANGLE
'-------------------------------------------------------------------------------------
SUB RenderCube (dest AS LONG)
    CONST DIST = 5, LX = .35, LY = .55, LZ = .76 ' camera distance, light direction (unit)
    DIM i AS LONG, f AS LONG, a AS LONG, b AS LONG, c AS LONG, d AS LONG
    DIM fov AS SINGLE, depth AS SINGLE, nx AS SINGLE, ny AS SINGLE, nz AS SINGLE
    DIM cx AS SINGLE, cy AS SINGLE, cz AS SINGLE, lit AS SINGLE, oldDest AS LONG
    DIM rr AS LONG, gg AS LONG, bb AS LONG
    oldDest = _DEST
    fov = H * .85 ' keeps every corner inside the window at any angle
    FOR i = 0 TO 7
        Rotate vx(i), vy(i), vz(i), rx(i), ry(i), rz(i)
        depth = DIST - rz(i)
        sx(i) = W / 2 + rx(i) * fov / depth
        sy(i) = H / 2 - ry(i) * fov / depth
    NEXT

    _DEST dest
    CLS , _RGB32(16, 20, 40)
    FOR f = 0 TO 5
        Rotate fnx(f), fny(f), fnz(f), nx, ny, nz
        a = fc(f, 0): b = fc(f, 1): c = fc(f, 2): d = fc(f, 3)
        cx = (rx(a) + rx(c)) / 2: cy = (ry(a) + ry(c)) / 2: cz = (rz(a) + rz(c)) / 2
        IF nx * (0 - cx) + ny * (0 - cy) + nz * (DIST - cz) > 0 THEN ' faces the camera
            lit = nx * LX + ny * LY + nz * LZ
            IF lit < 0 THEN lit = 0
            lit = .35 + .65 * lit
            rr = _RED32(fcol(f)) * lit: gg = _GREEN32(fcol(f)) * lit: bb = _BLUE32(fcol(f)) * lit
            _DEST tex(f): CLS , _RGB32(rr, gg, bb): _DEST dest
            ' _SEAMLESS: the two triangles share their diagonal without gaps and without drawing it twice
            _MAPTRIANGLE _SEAMLESS(0, 0)-(1, 0)-(1, 1), tex(f) TO(sx(a), sy(a))-(sx(b), sy(b))-(sx(c), sy(c)), dest
            _MAPTRIANGLE _SEAMLESS(0, 0)-(1, 1)-(0, 1), tex(f) TO(sx(a), sy(a))-(sx(c), sy(c))-(sx(d), sy(d)), dest
            IF outline THEN ' optional darker edges (O key) - looks only, not needed to hide seams
                LINE (sx(a), sy(a))-(sx(b), sy(b)), _RGB32(rr \ 2, gg \ 2, bb \ 2)
                LINE -(sx(c), sy(c)), _RGB32(rr \ 2, gg \ 2, bb \ 2)
                LINE -(sx(d), sy(d)), _RGB32(rr \ 2, gg \ 2, bb \ 2)
                LINE -(sx(a), sy(a)), _RGB32(rr \ 2, gg \ 2, bb \ 2)
            END IF
        END IF
    NEXT
    _DEST oldDest
END SUB

SUB Rotate (x AS SINGLE, y AS SINGLE, z AS SINGLE, ox AS SINGLE, oy AS SINGLE, oz AS SINGLE)
    DIM y1 AS SINGLE, z1 AS SINGLE, x2 AS SINGLE, z2 AS SINGLE
    y1 = y * COS(ax) - z * SIN(ax): z1 = y * SIN(ax) + z * COS(ax) '   about X
    x2 = x * COS(ay) + z1 * SIN(ay): z2 = -x * SIN(ay) + z1 * COS(ay) ' about Y
    ox = x2 * COS(az) - y1 * SIN(az): oy = x2 * SIN(az) + y1 * COS(az) ' about Z
    oz = z2
END SUB

'-------------------------------------------------------------------------------------
' Window helpers
'-------------------------------------------------------------------------------------
SUB GetPos (h AS LONG, x AS LONG, y AS LONG)
    x = _SCREENX(h): y = _SCREENY(h)
END SUB

SUB MoveWin (h AS LONG, x AS LONG, y AS LONG)
    _SCREENMOVE x, y, h
END SUB

' place every open window in the side-by-side, staggered layout
SUB Arrange (win() AS LONG, lastX() AS LONG, lastY() AS LONG, ignore() AS LONG, baseX AS LONG, baseY AS LONG)
    DIM i AS LONG
    FOR i = LBOUND(win) TO UBOUND(win)
        IF _SCREENEXISTS(win(i)) THEN
            MoveWin win(i), baseX + (i - 1) * (W + GAPX), baseY + (i - 1) * STAGGERY
            lastX(i) = baseX + (i - 1) * (W + GAPX): lastY(i) = baseY + (i - 1) * STAGGERY
            ignore(i) = SETTLE
        END IF
    NEXT
END SUB

' layout origin taken from the first open window (used when snap is switched back on)
SUB Rebase (win() AS LONG, baseX AS LONG, baseY AS LONG)
    DIM i AS LONG, x AS LONG, y AS LONG
    FOR i = LBOUND(win) TO UBOUND(win)
        IF _SCREENEXISTS(win(i)) THEN
            GetPos win(i), x, y
            baseX = x - (i - 1) * (W + GAPX): baseY = y - (i - 1) * STAGGERY
            EXIT SUB
        END IF
    NEXT
END SUB

SUB SetTitles (win() AS LONG, snapOn AS LONG)
    DIM i AS LONG, s$
    IF snapOn THEN s$ = " - snap ON (S)" ELSE s$ = " - snap OFF (S)"
    FOR i = LBOUND(win) TO UBOUND(win)
        IF _SCREENEXISTS(win(i)) THEN _TITLE "Cube window" + STR$(i) + s$, win(i)
    NEXT
END SUB
