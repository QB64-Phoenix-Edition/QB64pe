' VIEWER.BAS - a simple picture viewer using QB64-PE multiple windows
'
' Window 1 (the main window): a file tree, driven by keyboard or mouse.
' Window 2 (_NEWSCREEN):      the picture. About 5/8 of the desktop height;
'                             the width follows the picture's aspect ratio.
'
' Keys (work in either window):
'   Up/Down, PgUp/PgDn, Home/End  move the cursor (pictures show as you move)
'   Right / Enter                 open a folder (Enter on a picture shows it)
'   Left                          close a folder, or jump to its parent folder
'   Backspace                     make the parent folder the top of the tree
'   F5                            re-read the tree
'   Esc                           quit
' Mouse: click to select, double-click a folder to open/close it, wheel scrolls.
'
' Images: every picture is loaded, scaled into the view image and freed straight away.
' When a picture needs a different window size, a new view image is made, the picture
' window is switched to it with _SCREENSURFACE (the window takes its size) and the old
' image is freed, so nothing is left behind.

OPTION _EXPLICIT
$RESIZE:OFF

CONST TREE_W = 420 ' tree window width in pixels
CONST ROW_H = 16 ' text row height (default 8x16 font)
CONST TOP_ROWS = 2 ' header rows above the tree
CONST BOTTOM_ROWS = 3 ' help/status rows below the tree
CONST IMAGE_TYPES = "|png|jpg|jpeg|bmp|gif|tga|psd|pic|pnm|ppm|pgm|qoi|pcx|ico|cur|svg|hdr|sgi|"

' ---- tree storage (one entry per visible line) ----
REDIM SHARED nodeName(1 TO 1) AS STRING ' text shown
REDIM SHARED nodePath(1 TO 1) AS STRING ' full path (folders end with the separator)
REDIM SHARED nodeDepth(1 TO 1) AS INTEGER
REDIM SHARED nodeIsDir(1 TO 1) AS _BYTE
REDIM SHARED nodeOpen(1 TO 1) AS _BYTE
DIM SHARED nodeCount AS LONG
DIM SHARED rootPath AS STRING
DIM SHARED sep AS STRING

' ---- view window ----
DIM SHARED viewImg AS LONG ' image shown in the second window (0 = none)
DIM SHARED viewScr AS LONG ' screen handle of the second window (0 = none)
DIM SHARED shownPath AS STRING ' picture currently shown
DIM SHARED statusText AS STRING

DIM SHARED cursor AS LONG, topLine AS LONG, visRows AS LONG
DIM SHARED treeImg AS LONG, needDraw AS _BYTE

DIM k AS LONG, wheel AS LONG, mx AS LONG, my AS LONG, row AS LONG
DIM lastClickRow AS LONG, lastClickTime AS DOUBLE, mouseWasDown AS _BYTE
DIM moved AS _BYTE, previewDue AS DOUBLE, pick AS STRING

IF INSTR(_OS$, "[WINDOWS]") THEN sep = "\" ELSE sep = "/"

' tree window: same 5/8 desktop height as the picture window
visRows = (_DESKTOPHEIGHT * 5 \ 8) \ ROW_H - TOP_ROWS - BOTTOM_ROWS
IF visRows < 10 THEN visRows = 10
treeImg = _NEWIMAGE(TREE_W, (visRows + TOP_ROWS + BOTTOM_ROWS) * ROW_H, 32)
SCREEN treeImg
DO: _LIMIT 60: LOOP UNTIL _SCREENEXISTS
_KEYSOURCE _FOLLOWFOCUS ' keys work in either window
_TITLE "Picture Viewer - files"
_SCREENMOVE 20, 40

rootPath = _STARTDIR$
IF RIGHT$(rootPath, 1) <> sep THEN rootPath = rootPath + sep
BuildTree
statusText = "Select a picture."
needDraw = -1

DO
    ' --- close box of the tree (main) window: quit ---
    IF _SCREENEXISTS(0) = 0 OR _EXIT THEN EXIT DO
    ' --- the user closed the picture window: forget it (free its image) ---
    IF viewScr THEN
        IF _SCREENEXISTS(viewScr) = 0 THEN _FREEIMAGE viewImg: viewImg = 0: viewScr = 0: shownPath = ""
    END IF

    ' --- mouse (only events from the tree window) ---
    wheel = 0
    DO WHILE _MOUSEINPUT
        IF _MOUSESCREEN = 0 THEN wheel = wheel + _MOUSEWHEEL
    LOOP
    IF wheel THEN
        topLine = topLine + wheel * 3
        ClampView
        needDraw = -1
    END IF
    IF _MOUSEBUTTON(1) AND _MOUSESCREEN = 0 THEN
        IF mouseWasDown = 0 THEN
            mx = _MOUSEX: my = _MOUSEY
            row = my \ ROW_H - TOP_ROWS
            IF row >= 0 AND row < visRows AND topLine + row <= nodeCount THEN
                row = topLine + row
                IF row = lastClickRow AND TIMER(0.001) - lastClickTime < 0.4 THEN
                    Activate row ' double click
                    lastClickTime = 0
                ELSE
                    lastClickRow = row: lastClickTime = TIMER(0.001)
                END IF
                IF row <= nodeCount THEN cursor = row
                moved = -1
            END IF
        END IF
        mouseWasDown = -1
    ELSE
        mouseWasDown = 0
    END IF

    ' --- keyboard ---
    DO
        k = _KEYHIT
        SELECT CASE k
            CASE 0: EXIT DO
            CASE 18432: cursor = cursor - 1: moved = -1 ' Up
            CASE 20480: cursor = cursor + 1: moved = -1 ' Down
            CASE 18688: cursor = cursor - (visRows - 1): moved = -1 ' PgUp
            CASE 20736: cursor = cursor + (visRows - 1): moved = -1 ' PgDn
            CASE 18176: cursor = 1: moved = -1 ' Home
            CASE 20224: cursor = nodeCount: moved = -1 ' End
            CASE 19712 ' Right: open folder
                IF nodeCount THEN
                    IF nodeIsDir(cursor) AND nodeOpen(cursor) = 0 THEN ExpandNode cursor
                END IF
                needDraw = -1
            CASE 19200 ' Left: close folder or go to parent
                IF nodeCount THEN
                    IF nodeIsDir(cursor) AND nodeOpen(cursor) THEN
                        CollapseNode cursor
                    ELSE
                        cursor = ParentOf(cursor)
                    END IF
                    moved = -1
                END IF
            CASE 13: IF nodeCount THEN Activate cursor: moved = -1 ' Enter
            CASE 8: GoUpRoot: moved = -1 ' Backspace
            CASE 16128: BuildTree: moved = -1 ' F5
            CASE 27: EXIT DO ' Esc
        END SELECT
    LOOP
    IF k = 27 THEN EXIT DO

    IF moved THEN
        moved = 0
        IF cursor > nodeCount THEN cursor = nodeCount
        IF cursor < 1 THEN cursor = 1
        IF cursor < topLine THEN topLine = cursor
        IF cursor >= topLine + visRows THEN topLine = cursor - visRows + 1
        ClampView
        needDraw = -1
        previewDue = TIMER(0.001) + 0.15 ' show the picture once the cursor rests
    END IF

    ' --- show the picture under the cursor (after a short pause, so holding Down stays quick) ---
    IF previewDue > 0 AND TIMER(0.001) >= previewDue THEN
        previewDue = 0
        IF nodeCount THEN
            IF nodeIsDir(cursor) = 0 AND nodePath(cursor) <> shownPath THEN
                pick = nodePath(cursor)
                ShowPicture pick
                needDraw = -1
            END IF
        END IF
    END IF

    IF needDraw THEN DrawTree: needDraw = 0
    _LIMIT 60
LOOP

' ---- clean up: free everything we made ----
' (an image can't be freed while a window shows it, so close the picture window first)
IF viewScr THEN
    IF _SCREENEXISTS(viewScr) AND _SCREENEXISTS(0) THEN _CLOSESCREEN viewScr
END IF
IF viewImg THEN
    IF viewScr = 0 OR _SCREENEXISTS(viewScr) = 0 THEN _FREEIMAGE viewImg
END IF
SYSTEM


' =====================================================================
' Tree building
' =====================================================================

SUB BuildTree
    nodeCount = 0
    cursor = 1: topLine = 1
    InsertChildren rootPath, 0, 0
END SUB

' Read folder$ and insert its folders and pictures after line afterLine, at depth.
' Returns nothing; nodeCount grows by the number of entries inserted.
SUB InsertChildren (folder$, afterLine AS LONG, depth AS INTEGER)
    DIM f AS STRING, n AS LONG, i AS LONG, j AS LONG, isDir AS _BYTE
    REDIM tName(1 TO 64) AS STRING, tDir(1 TO 64) AS _BYTE

    f = _FILES$(folder$)
    DO WHILE LEN(f)
        isDir = (RIGHT$(f, 1) = "/" OR RIGHT$(f, 1) = "\")
        IF isDir THEN f = LEFT$(f, LEN(f) - 1)
        IF LEFT$(f, 1) <> "." THEN ' skip . .. and hidden entries
            IF isDir OR IsPicture(f) THEN
                n = n + 1
                IF n > UBOUND(tName) THEN
                    REDIM _PRESERVE tName(1 TO n * 2) AS STRING
                    REDIM _PRESERVE tDir(1 TO n * 2) AS _BYTE
                END IF
                tName(n) = f: tDir(n) = isDir
            END IF
        END IF
        f = _FILES$
    LOOP
    IF n = 0 THEN EXIT SUB

    ' sort: folders first, then case-insensitive by name (insertion sort)
    FOR i = 2 TO n
        f = tName(i): isDir = tDir(i)
        j = i - 1
        DO WHILE j >= 1
            IF SortsBefore(f, isDir, tName(j), tDir(j)) = 0 THEN EXIT DO
            tName(j + 1) = tName(j): tDir(j + 1) = tDir(j)
            j = j - 1
        LOOP
        tName(j + 1) = f: tDir(j + 1) = isDir
    NEXT

    ' make room after afterLine
    MakeRoom afterLine, n
    FOR i = 1 TO n
        j = afterLine + i
        nodeName(j) = tName(i)
        nodeDepth(j) = depth
        nodeIsDir(j) = tDir(i)
        nodeOpen(j) = 0
        IF tDir(i) THEN nodePath(j) = folder$ + tName(i) + sep ELSE nodePath(j) = folder$ + tName(i)
    NEXT
END SUB

FUNCTION SortsBefore%% (a$, aDir AS _BYTE, b$, bDir AS _BYTE)
    IF aDir <> bDir THEN SortsBefore%% = (aDir <> 0): EXIT FUNCTION
    SortsBefore%% = (LCASE$(a$) < LCASE$(b$))
END FUNCTION

FUNCTION IsPicture%% (f$)
    DIM d AS LONG
    d = _INSTRREV(f$, ".")
    IF d = 0 THEN EXIT FUNCTION
    IsPicture%% = (INSTR(IMAGE_TYPES, "|" + LCASE$(MID$(f$, d + 1)) + "|") > 0)
END FUNCTION

' Insert n empty lines after line afterLine
SUB MakeRoom (afterLine AS LONG, n AS LONG)
    DIM i AS LONG
    IF nodeCount + n > UBOUND(nodeName) THEN
        i = (nodeCount + n) * 2
        REDIM _PRESERVE nodeName(1 TO i) AS STRING
        REDIM _PRESERVE nodePath(1 TO i) AS STRING
        REDIM _PRESERVE nodeDepth(1 TO i) AS INTEGER
        REDIM _PRESERVE nodeIsDir(1 TO i) AS _BYTE
        REDIM _PRESERVE nodeOpen(1 TO i) AS _BYTE
    END IF
    FOR i = nodeCount TO afterLine + 1 STEP -1
        nodeName(i + n) = nodeName(i): nodePath(i + n) = nodePath(i)
        nodeDepth(i + n) = nodeDepth(i): nodeIsDir(i + n) = nodeIsDir(i): nodeOpen(i + n) = nodeOpen(i)
    NEXT
    nodeCount = nodeCount + n
END SUB

SUB ExpandNode (i AS LONG)
    DIM folder AS STRING
    folder = nodePath(i) ' copy: InsertChildren may resize the arrays
    nodeOpen(i) = -1
    InsertChildren folder, i, nodeDepth(i) + 1
END SUB

SUB CollapseNode (i AS LONG)
    DIM j AS LONG, n AS LONG
    nodeOpen(i) = 0
    j = i + 1
    DO WHILE j <= nodeCount
        IF nodeDepth(j) <= nodeDepth(i) THEN EXIT DO
        j = j + 1
    LOOP
    n = j - i - 1
    IF n = 0 THEN EXIT SUB
    FOR j = i + 1 TO nodeCount - n
        nodeName(j) = nodeName(j + n): nodePath(j) = nodePath(j + n)
        nodeDepth(j) = nodeDepth(j + n): nodeIsDir(j) = nodeIsDir(j + n): nodeOpen(j) = nodeOpen(j + n)
    NEXT
    nodeCount = nodeCount - n
END SUB

FUNCTION ParentOf& (i AS LONG)
    DIM j AS LONG
    ParentOf& = i
    FOR j = i - 1 TO 1 STEP -1
        IF nodeDepth(j) < nodeDepth(i) THEN ParentOf& = j: EXIT FUNCTION
    NEXT
END FUNCTION

' Enter / double click: open or close a folder, or show a picture now
SUB Activate (i AS LONG)
    DIM file AS STRING
    IF i < 1 OR i > nodeCount THEN EXIT SUB
    IF nodeIsDir(i) THEN
        IF nodeOpen(i) THEN CollapseNode i ELSE ExpandNode i
    ELSE
        file = nodePath(i)
        ShowPicture file
    END IF
    needDraw = -1
END SUB

' Backspace: the parent folder becomes the top of the tree
SUB GoUpRoot
    DIM p AS STRING, d AS LONG, oldRoot AS STRING
    oldRoot = rootPath
    p = LEFT$(rootPath, LEN(rootPath) - 1) ' drop the trailing separator
    d = _INSTRREV(p, sep)
    IF d = 0 THEN EXIT SUB ' already at the top (e.g. "C:\" or "/")
    rootPath = LEFT$(p, d)
    BuildTree
    ' put the cursor on the folder we came from
    FOR d = 1 TO nodeCount
        IF nodePath(d) = oldRoot THEN cursor = d: EXIT FOR
    NEXT
END SUB

SUB ClampView
    IF topLine > nodeCount - visRows + 1 THEN topLine = nodeCount - visRows + 1
    IF topLine < 1 THEN topLine = 1
END SUB


' =====================================================================
' Picture window
' =====================================================================

SUB ShowPicture (file$)
    DIM src AS LONG, sw AS LONG, sh AS LONG, vw AS LONG, vh AS LONG, maxW AS LONG
    DIM oldImg AS LONG, d AS LONG

    src = _LOADIMAGE(file$, 32)
    IF src >= -1 THEN statusText = "Can't load that picture.": EXIT SUB
    sw = _WIDTH(src): sh = _HEIGHT(src)

    ' height = 5/8 of the desktop, width from the aspect ratio
    vh = _DESKTOPHEIGHT * 5 \ 8
    vw = (vh * sw) \ sh
    ' very wide pictures: fit beside the tree window instead (height shrinks to keep the aspect)
    maxW = _DESKTOPWIDTH - TREE_W - 80
    IF vw > maxW THEN vw = maxW: vh = (vw * sh) \ sw
    IF vw < 1 THEN vw = 1
    IF vh < 1 THEN vh = 1

    ' new size? make a new view image and show it in the picture window (opened the first time)
    IF viewImg = 0 OR _WIDTH(viewImg) <> vw OR _HEIGHT(viewImg) <> vh THEN
        oldImg = viewImg
        viewImg = _NEWIMAGE(vw, vh, 32)
        IF viewScr THEN
            _SCREENSURFACE viewScr, viewImg ' same window (and position), new size
        ELSE
            viewScr = _NEWSCREEN(viewImg)
            IF viewScr = 0 THEN
                _FREEIMAGE viewImg: viewImg = 0
                _FREEIMAGE src
                statusText = "Could not open the picture window."
                EXIT SUB
            END IF
            _DEST viewScr: _SCREENMOVE 20 + TREE_W + 30, 40
        END IF
        IF oldImg THEN _FREEIMAGE oldImg ' no longer shown by any window
    END IF

    ' scale the picture into the view image, then free the loaded picture
    _DEST viewImg
    CLS , _RGB32(0, 0, 0)
    _PUTIMAGE (0, 0)-(vw - 1, vh - 1), src, viewImg
    d = _INSTRREV(file$, sep)
    _TITLE MID$(file$, d + 1) + "  (" + _TRIM$(STR$(sw)) + " x " + _TRIM$(STR$(sh)) + ")"
    _DEST _DISPLAY
    _FREEIMAGE src

    shownPath = file$
    statusText = MID$(file$, d + 1) + "  " + _TRIM$(STR$(sw)) + "x" + _TRIM$(STR$(sh)) + _
                 "  shown at " + _TRIM$(STR$(vw)) + "x" + _TRIM$(STR$(vh))
END SUB


' =====================================================================
' Drawing the tree window
' =====================================================================

SUB DrawTree
    DIM r AS LONG, i AS LONG, y AS LONG, t AS STRING, cols AS LONG, mark AS STRING
    DIM barTop AS LONG, barH AS LONG, areaH AS LONG
    cols = TREE_W \ 8
    _DEST _DISPLAY
    CLS , _RGB32(24, 26, 32)

    ' header: the top folder
    COLOR _RGB32(255, 220, 120), _RGB32(40, 44, 56)
    LINE (0, 0)-(TREE_W - 1, TOP_ROWS * ROW_H - 1), _RGB32(40, 44, 56), BF
    _PRINTSTRING (4, 0), FitEnd$(rootPath, cols - 1)
    COLOR _RGB32(150, 160, 180), _RGB32(40, 44, 56)
    _PRINTSTRING (4, ROW_H), Fit$(_TRIM$(STR$(nodeCount)) + " items", cols - 1)

    ' tree lines
    FOR r = 0 TO visRows - 1
        i = topLine + r
        IF i > nodeCount THEN EXIT FOR
        y = (r + TOP_ROWS) * ROW_H
        IF nodeIsDir(i) THEN
            IF nodeOpen(i) THEN mark = "- " ELSE mark = "+ "
        ELSE
            mark = "  "
        END IF
        t = SPACE$(nodeDepth(i) * 2) + mark + nodeName(i)
        IF i = cursor THEN
            LINE (0, y)-(TREE_W - 1, y + ROW_H - 1), _RGB32(60, 100, 170), BF
            COLOR _RGB32(255, 255, 255), _RGB32(60, 100, 170)
        ELSEIF nodeIsDir(i) THEN
            COLOR _RGB32(140, 200, 255), _RGB32(24, 26, 32)
        ELSEIF nodePath(i) = shownPath THEN
            COLOR _RGB32(160, 255, 160), _RGB32(24, 26, 32)
        ELSE
            COLOR _RGB32(220, 220, 220), _RGB32(24, 26, 32)
        END IF
        _PRINTSTRING (4, y), Fit$(t, cols - 1)
    NEXT
    IF nodeCount = 0 THEN
        COLOR _RGB32(180, 180, 180), _RGB32(24, 26, 32)
        _PRINTSTRING (4, TOP_ROWS * ROW_H), "(no folders or pictures here)"
    END IF

    ' scroll bar
    IF nodeCount > visRows THEN
        areaH = visRows * ROW_H
        barH = areaH * visRows \ nodeCount: IF barH < 8 THEN barH = 8
        barTop = TOP_ROWS * ROW_H + (areaH - barH) * (topLine - 1) \ (nodeCount - visRows)
        LINE (TREE_W - 5, barTop)-(TREE_W - 2, barTop + barH - 1), _RGB32(110, 120, 140), BF
    END IF

    ' status + help
    y = (visRows + TOP_ROWS) * ROW_H
    LINE (0, y)-(TREE_W - 1, _HEIGHT - 1), _RGB32(40, 44, 56), BF
    COLOR _RGB32(160, 255, 160), _RGB32(40, 44, 56)
    _PRINTSTRING (4, y), Fit$(statusText, cols - 1)
    COLOR _RGB32(150, 160, 180), _RGB32(40, 44, 56)
    _PRINTSTRING (4, y + ROW_H), Fit$("Arrows/PgUp/PgDn/Home/End move, Enter open", cols - 1)
    _PRINTSTRING (4, y + ROW_H * 2), Fit$("Left close/parent, Bksp up a level, Esc quit", cols - 1)
    _DISPLAY
END SUB

' Shorten text to n characters, keeping the start
FUNCTION Fit$ (t$, n AS LONG)
    IF LEN(t$) <= n THEN Fit$ = t$ ELSE Fit$ = LEFT$(t$, n - 1) + "~"
END FUNCTION

' Shorten text to n characters, keeping the end (for long paths)
FUNCTION FitEnd$ (t$, n AS LONG)
    IF LEN(t$) <= n THEN FitEnd$ = t$ ELSE FitEnd$ = "~" + RIGHT$(t$, n - 1)
END FUNCTION
