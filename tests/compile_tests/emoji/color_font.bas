$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'
CHDIR _STARTDIR$

' See tests/fonts/make_color_fonts.py for what the glyphs look like
CONST RED = &HFFFF0000~&, GREEN = &HFF00FF00~&, BLUE = &HFF0000FF~&, YELLOW = &HFFFFFF00~&, WHITE = &HFFFFFFFF~&, BLACK = &HFF000000~&
CONST TEXTCOLOR = &HFF204060~&

DIM names(1 TO 4) AS STRING, i AS LONG, f AS LONG, image AS LONG, path AS STRING, n AS STRING, b AS _UNSIGNED LONG
names(1) = "colr0": names(2) = "colr1": names(3) = "cbdt": names(4) = "sbix"

FOR i = 1 TO 4
    n = names(i)
    path = "../../fonts/color-" + n + ".ttf"
    b = WHITE: IF i < 3 THEN b = TEXTCOLOR ' only the COLR fonts can use the text color

    image = _NEWIMAGE(320, 200, 32)
    _DEST image
    _DONTBLEND image
    f = _LOADFONT(path, 32, "color")
    Check n + " loads", f > 0
    _FONT f
    COLOR TEXTCOLOR, BLACK
    CheckEqual n + " height", _FONTHEIGHT, 32
    CheckEqual n + " width", _PRINTWIDTH("AB"), 64

    _PRINTSTRING (0, 0), "AB"
    CheckHalves n + " A", image, 0, 0, RED, GREEN
    CheckHalves n + " B", image, 32, 0, BLUE, b
    CLS
    PRINT "AB";
    CheckHalves n + " PRINT A", image, 0, 0, RED, GREEN
    CheckHalves n + " PRINT B", image, 32, 0, BLUE, b
    CLS
    _UPRINTSTRING (0, 0), "ACA"
    CheckHalves n + " ligature", image, 0, 0, YELLOW, YELLOW
    CheckHalves n + " after the ligature", image, 32, 0, RED, GREEN
    CheckEqual n + " _UPRINTWIDTH", _UPRINTWIDTH("ACA"), 64
    CLS
    _PRINTSTRING (0, 0), "C"
    ' FreeType ignores the outlines of fonts that have bitmaps
    b = BLACK: IF i < 3 THEN b = TEXTCOLOR
    CheckHalves n + " glyph without color", image, 0, 0, b, b
    _FONT 16: _FREEFONT f

    ' Color is only used if the program asks for it
    IF i < 3 THEN
        f = _LOADFONT(path, 32): _FONT f
        CLS
        _PRINTSTRING (0, 0), "A"
        CheckHalves n + " without COLOR", image, 0, 0, TEXTCOLOR, TEXTCOLOR
        _FONT 16: _FREEFONT f
    END IF

    ' Together with other options, and case doesn't matter
    f = _LOADFONT(path, 32, "Monospace, Color")
    _FONT f
    CheckEqual n + " monospace", _FONTWIDTH, 32
    CLS
    PRINT "A";
    CheckHalves n + " monospace A", image, 0, 0, RED, GREEN
    CheckEqual n + " POS", POS(0), 2
    _FONT 16: _FREEFONT f

    ' From memory
    DIM contents AS STRING
    contents = _READFILE$(path)
    f = _LOADFONT(contents, 32, "memory, color"): _FONT f
    CLS
    _PRINTSTRING (0, 0), "A"
    CheckHalves n + " from memory", image, 0, 0, RED, GREEN
    _FONT 16
    _DEST _CONSOLE
    _FREEIMAGE image

    ' With a palette
    image = _NEWIMAGE(320, 200, 256)
    _DEST image: _FONT f
    COLOR 15
    _PRINTSTRING (0, 0), "A"
    CheckHalves n + " 256 colors", image, 0, 0, _PALETTECOLOR(_RGB(255, 0, 0, image), image), _PALETTECOLOR(_RGB(0, 255, 0, image), image)
    _FONT 16
    _DEST _CONSOLE
    _FREEIMAGE image

    ' Two colors aren't enough, so it is normal text there
    image = _NEWIMAGE(640, 200, 2)
    _DEST image: _FONT f
    _PRINTSTRING (0, 0), "A"
    CheckHalves n + " SCREEN 2", image, 0, 0, _PALETTECOLOR(1, image), _PALETTECOLOR(1, image)
    _FONT 8
    _DEST _CONSOLE
    _FREEIMAGE image
    _FREEFONT f
    Finish n
NEXT

' A font with glyphs that are higher than its lines. These must not be cut off
f = _LOADFONT("../../fonts/color-tall.ttf", 32, "color")
image = _NEWIMAGE(320, 200, 32)
_DEST image: _FONT f
_PRINTSTRING (0, 0), "A"
CheckEqual "tall width", _PRINTWIDTH("A"), 32
CheckHalves "tall", image, 0, 0, RED, GREEN
_FONT 16: _DEST _CONSOLE
_FREEIMAGE image: _FREEFONT f
Finish "Tall font"

' The option doesn't do anything for a normal font
f = _LOADFONT("../font/LiberationMono-Regular.ttf", 16, "monospace, color")
Check "normal font", f > 0
image = _NEWIMAGE(320, 200, 32)
_DEST image: _FONT f
PRINT "Hello";
CheckEqual "normal font has no color", CountColorful&(image, 0, 0, 319, 199), 0
Finish "Normal font"
SYSTEM

SUB CheckHalves (what AS STRING, image AS LONG, x AS LONG, y AS LONG, lft AS _UNSIGNED LONG, rght AS _UNSIGNED LONG)
    DIM oldSource AS LONG
    oldSource = _SOURCE
    _SOURCE image
    CheckColor what + " (left)", image, POINT(x + 4, y + 16), lft
    CheckColor what + " (right)", image, POINT(x + 28, y + 16), rght
    _SOURCE oldSource
END SUB

SUB CheckColor (what AS STRING, image AS LONG, actual AS _UNSIGNED LONG, expected AS _UNSIGNED LONG)
    DIM c AS _UNSIGNED LONG, ok AS LONG
    c = _RGB32(_RED(actual, image), _GREEN(actual, image), _BLUE(actual, image))
    ' Scaled bitmaps are not exact
    ok = ABS(_RED32(c) - _RED32(expected)) <= 4 AND ABS(_GREEN32(c) - _GREEN32(expected)) <= 4 AND ABS(_BLUE32(c) - _BLUE32(expected)) <= 4
    Check what + ": expected " + HEX$(expected) + ", got " + HEX$(c), ok
END SUB

'$INCLUDE:'check.bm'
