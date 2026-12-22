' ORBIT.BAS - "Image Sample Orbitor", a QB64-PE multiple windows demo
'
' Pick a folder with at least 2 pictures. Three 512x384 windows then orbit the centre of the
' desktop, 120 degrees apart, one full orbit every 10 seconds. Each window shows a picture from
' the folder, centred and at the picture's own aspect ratio:
'   - the main window: opaque, with the title bar "Image Sample Orbitor"
'   - two borderless windows: opacity 150 and 200
' With more than 5 pictures in the folder, every window gets the next picture every 7 seconds.
' Quit with Esc or by closing the main window. Cancelling the folder dialog quits at once.
'
' Optional: pass a folder on the command line to skip the dialog, e.g.  orbit /home/me/Pictures
'
' Opacity needs a compositing desktop (Windows 10/11, most Linux desktops). Elsewhere the two
' borderless windows are shown solid.

OPTION _EXPLICIT
' no window until a folder has been chosen
$SCREENHIDE

CONST WIN_W = 512, WIN_H = 384
CONST ORBIT_SECONDS = 10 ' one full orbit
CONST CHANGE_SECONDS = 7 ' picture change interval (only with more than 5 pictures)
CONST IMAGE_TYPES = "|png|jpg|jpeg|bmp|gif|tga|psd|pic|pnm|ppm|pgm|qoi|pcx|ico|cur|svg|hdr|sgi|"
CONST TWO_PI = 6.283185307179586#

REDIM SHARED pics(1 TO 1) AS STRING ' full paths of the pictures in the folder
DIM SHARED picCount AS LONG
DIM SHARED sep AS STRING

DIM folder AS STRING, i AS LONG, k AS LONG
DIM win(0 TO 2) AS LONG ' the image each window shows
DIM scr(0 TO 2) AS LONG ' screen handles: 0 = main window, 1 and 2 = borderless windows
DIM key1 AS LONG, key2 AS LONG, key3 AS LONG
DIM showing(0 TO 2) AS LONG ' which picture each window shows (index into pics())
DIM nextPic AS LONG
DIM cx AS LONG, cy AS LONG, radius AS LONG
DIM t0 AS DOUBLE, t AS DOUBLE, lastChange AS DOUBLE, angle AS DOUBLE

IF INSTR(_OS$, "[WINDOWS]") THEN sep = "\" ELSE sep = "/"

'---- 1. choose the folder --------------------------------------------------------------------
folder = COMMAND$
IF LEN(folder) = 0 THEN folder = _SELECTFOLDERDIALOG$("Image Sample Orbitor - choose a folder of pictures")
IF LEN(folder) = 0 THEN SYSTEM ' dialog cancelled
IF RIGHT$(folder, 1) <> "/" AND RIGHT$(folder, 1) <> "\" THEN folder = folder + sep

FindPictures folder
IF picCount < 2 THEN
    _MESSAGEBOX "Image Sample Orbitor", "The folder needs at least 2 picture files." + CHR$(10) + folder, "warning"
    SYSTEM
END IF

'---- 2. the three windows ---------------------------------------------------------------------
win(0) = _NEWIMAGE(WIN_W, WIN_H, 32)
SCREEN win(0)
_SCREENSHOW
DO: _LIMIT 30: LOOP UNTIL _SCREENEXISTS
_TITLE "Image Sample Orbitor"
win(0) = _DISPLAY ' the main window's image
scr(0) = 0

win(1) = _NEWIMAGE(WIN_W, WIN_H, 32)
win(2) = _NEWIMAGE(WIN_W, WIN_H, 32)
scr(1) = _NEWSCREEN(win(1), _ONBOTTOM OR _BORDERLESS, 150)
scr(2) = _NEWSCREEN(win(2), _ONBOTTOM OR _BORDERLESS, 200)
IF scr(1) = -1 OR scr(2) = -1 THEN
    _MESSAGEBOX "Image Sample Orbitor", "Could not open the orbiting windows.", "error"
    SYSTEM
END IF

' first pictures: 0, 1, 2 (with only 2 pictures, the third window shows the first one again)
FOR k = 0 TO 2
    showing(k) = k MOD picCount
    ShowPicture win(k), pics(showing(k) + 1)
NEXT
nextPic = 3 MOD picCount

' orbit around the desktop centre, as wide as the desktop allows (windows may overlap on small screens)
cx = _DESKTOPWIDTH \ 2: cy = _DESKTOPHEIGHT \ 2
radius = cy - WIN_H \ 2 - 40
IF cx - WIN_W \ 2 - 40 < radius THEN radius = cx - WIN_W \ 2 - 40
IF radius > 420 THEN radius = 420 ' far enough apart not to overlap, close enough to look like a group
IF radius < 50 THEN radius = 50

_AUTODISPLAY
t0 = TIMER(0.001): lastChange = t0

'---- 3. orbit ---------------------------------------------------------------------------------
DO
    t = TIMER(0.001)
    IF t < t0 THEN t0 = t0 - 86400: lastChange = lastChange - 86400 ' TIMER wrapped at midnight

    ' every window keeps 120 degrees from the others; the whole group turns once per ORBIT_SECONDS
    angle = (t - t0) / ORBIT_SECONDS * TWO_PI
    FOR k = 0 TO 2
        _SCREENMOVE cx + CLNG(radius * COS(angle + k * TWO_PI / 3)) - WIN_W \ 2, _
                    cy + CLNG(radius * SIN(angle + k * TWO_PI / 3)) - WIN_H \ 2, scr(k)
    NEXT

    ' new pictures every CHANGE_SECONDS, but only when the folder has more than 5
    IF picCount > 5 AND t - lastChange >= CHANGE_SECONDS THEN
        lastChange = t
        FOR k = 0 TO 2
            showing(k) = nextPic
            nextPic = (nextPic + 1) MOD picCount
            ShowPicture win(k), pics(showing(k) + 1)
        NEXT
    END IF

    _LIMIT 60
    key1 = _KEYHIT: key2 = _KEYHIT(scr(1)): key3 = _KEYHIT(scr(2)) ' Esc works in any of the three windows
LOOP UNTIL key1 = 27 OR key2 = 27 OR key3 = 27 OR _EXIT

'---- 4. clean up ------------------------------------------------------------------------------
' (images shown by a window can not be freed while it is open; SYSTEM closes the windows and releases everything)
SYSTEM


' Collect the picture files in folder$ into pics(), sorted by name
SUB FindPictures (folder AS STRING)
    DIM f AS STRING, i AS LONG, j AS LONG, tmp AS STRING
    picCount = 0
    f = _FILES$(folder)
    DO WHILE LEN(f)
        IF RIGHT$(f, 1) <> "/" AND RIGHT$(f, 1) <> "\" THEN ' skip folders
            IF IsPicture(f) THEN
                picCount = picCount + 1
                IF picCount > UBOUND(pics) THEN REDIM _PRESERVE pics(1 TO picCount * 2) AS STRING
                pics(picCount) = folder + f
            END IF
        END IF
        f = _FILES$
    LOOP
    FOR i = 2 TO picCount ' insertion sort, case-insensitive
        tmp = pics(i): j = i - 1
        DO WHILE j >= 1
            IF LCASE$(pics(j)) <= LCASE$(tmp) THEN EXIT DO
            pics(j + 1) = pics(j): j = j - 1
        LOOP
        pics(j + 1) = tmp
    NEXT
END SUB

FUNCTION IsPicture%% (f AS STRING)
    DIM d AS LONG
    d = _INSTRREV(f, ".")
    IF d = 0 THEN EXIT FUNCTION
    IsPicture%% = (INSTR(IMAGE_TYPES, "|" + LCASE$(MID$(f, d + 1)) + "|") > 0)
END FUNCTION

' Draw file$ into a window's image: centred, as large as fits, at the picture's own aspect ratio.
' The loaded picture is freed straight away, so only the three window images stay in memory.
SUB ShowPicture (dest AS LONG, file AS STRING)
    DIM src AS LONG, sw AS LONG, sh AS LONG, dw AS LONG, dh AS LONG, x AS LONG, y AS LONG, d AS LONG
    DIM oldDest AS LONG
    oldDest = _DEST
    _DEST dest
    CLS , _RGB32(0, 0, 0)
    src = _LOADIMAGE(file, 32)
    IF src < -1 THEN
        sw = _WIDTH(src): sh = _HEIGHT(src)
        IF sw * WIN_H > sh * WIN_W THEN ' wider than the window: fit the width
            dw = WIN_W: dh = (sh * WIN_W) \ sw
        ELSE '                            taller: fit the height
            dh = WIN_H: dw = (sw * WIN_H) \ sh
        END IF
        IF dw < 1 THEN dw = 1
        IF dh < 1 THEN dh = 1
        x = (WIN_W - dw) \ 2: y = (WIN_H - dh) \ 2
        _PUTIMAGE (x, y)-(x + dw - 1, y + dh - 1), src, dest
        _FREEIMAGE src
    ELSE
        d = _INSTRREV(file, sep)
        COLOR _RGB32(255, 120, 120), _RGB32(0, 0, 0)
        _PRINTSTRING (8, 8), "Can't load " + MID$(file, d + 1)
    END IF
    _DEST oldDest
END SUB
