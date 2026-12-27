$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'
CHDIR _STARTDIR$

DIM emojiFont AS LONG
emojiFont = _LOADFONT("../../../internal/support/emoji/NotoColorEmoji-COLRv1.ttf", 16, "color")
_FONTFALLBACK 8, emojiFont: _FONTFALLBACK 14, emojiFont: _FONTFALLBACK 16, emojiFont

DIM modes(1 TO 13) AS LONG, i AS LONG, image AS LONG, fw AS LONG, fh AS LONG, w AS LONG, columns AS LONG, x AS LONG
DIM n AS STRING, colors AS LONG, screenColors AS LONG
FOR i = 1 TO 13: READ modes(i): NEXT
DATA 1,2,7,8,9,10,11,12,13,256,32,33,34

FOR i = 1 TO 13
    SELECT CASE modes(i)
        CASE 32: image = _NEWIMAGE(320, 200, 32)
        CASE 33: image = _NEWIMAGE(320, 200, 32) ' _FONT 8
        CASE 34: image = _NEWIMAGE(320, 200, 32) ' _FONT 14
        CASE 256: image = _NEWIMAGE(320, 200, 256)
        CASE ELSE: image = _NEWIMAGE(320, 200, modes(i))
    END SELECT
    _DEST image
    IF modes(i) = 33 THEN _FONT 8
    IF modes(i) = 34 THEN _FONT 14
    n = "mode" + STR$(modes(i))
    fw = _FONTWIDTH: fh = _FONTHEIGHT

    ' An emoji is square, so it is as wide as two characters if those are narrow
    columns = 1: IF fh > fw * 1.25 THEN columns = 2
    w = columns * fw
    CheckEqual n + " width", _PRINTWIDTH(_EMOJI_SMILEY), w
    CheckEqual n + " width with text", _PRINTWIDTH("a" + _EMOJI_SMILEY + "bc"), w + 3 * fw

    PRINT _EMOJI_SMILEY;
    CheckEqual n + " POS", POS(0), columns + 1
    PRINT "|"
    CheckEqual n + " CSRLIN", CSRLIN, 2

    Check n + " is drawn", CountOther&(image, 0, 0, w - 1, fh - 1, POINTAT~&(image, 319, 199)) > fh
    CheckEqual n + " stays inside", CountOther&(image, w + fw, 0, 319, fh - 1, POINTAT~&(image, 319, 199)), 0

    ' Screens with only a few colors use the text color
    screenColors = CountColorful&(image, 0, 0, w - 1, fh - 1)
    SELECT CASE modes(i)
        CASE 1, 2, 10, 11: CheckEqual n + " has no color", screenColors, 0
        CASE ELSE: Check n + " has color", screenColors > fh
    END SELECT

    ' The mono style only uses the text color, and the background
    CLS
    PRINT _EMOJI_SMILEY + _EMOJI_STYLE_MONO;
    CheckEqual n + " mono has no color", CountColorful&(image, 0, 0, w - 1, fh - 1), 0
    Check n + " mono is drawn", CountOther&(image, 0, 0, w - 1, fh - 1, POINTAT~&(image, 319, 199)) > 8

    _DEST _CONSOLE
    _FREEIMAGE image
NEXT
Finish "Screen modes"

' Mono emoji follow COLOR
image = _NEWIMAGE(320, 200, 32)
_DEST image: _SOURCE image
COLOR _RGB32(255, 0, 0), _RGB32(0, 0, 255)
PRINT _EMOJI_SMILEY + _EMOJI_STYLE_MONO;
DIM c AS _UNSIGNED LONG, y AS LONG, reds AS LONG, blues AS LONG, others AS LONG
FOR y = 0 TO 15: FOR x = 0 TO 15
        c = POINT(x, y)
        IF _GREEN32(c) > 0 THEN others = others + 1
        IF _RED32(c) > 100 THEN reds = reds + 1
        IF _BLUE32(c) = 255 THEN blues = blues + 1
NEXT: NEXT
Check "red lines", reds > 10
Check "blue background", blues > 50
CheckEqual "no other colors", others, 0
Finish "Text color"

' Print modes
DIM green AS _UNSIGNED LONG: green = _RGB32(0, 128, 0)
COLOR _RGB32(255, 255, 255), _RGB32(0, 0, 255)
CLS , green: _PRINTMODE _KEEPBACKGROUND: _PRINTSTRING (0, 0), _EMOJI_SMILEY
Check "keep background corner", POINT(0, 0) = green
Check "keep background center", POINT(8, 8) <> green
CLS , green: _PRINTMODE _ONLYBACKGROUND: _PRINTSTRING (0, 0), _EMOJI_SMILEY
Check "only background corner", POINT(0, 0) = _RGB32(0, 0, 255)
Check "only background center", POINT(8, 8) = green
CLS , green: _PRINTMODE _FILLBACKGROUND: _PRINTSTRING (0, 0), _EMOJI_SMILEY
Check "fill background corner", POINT(0, 0) = _RGB32(0, 0, 255)
Check "fill background center", _RED32(POINT(8, 8)) > 100
Finish "Print modes"

' At the edges
_PRINTSTRING (-8, -8), _EMOJI_SMILEY
_PRINTSTRING (312, 192), _EMOJI_SMILEY
_PRINTSTRING (5000, 5000), _EMOJI_SMILEY
CLS , green
FOR i = 1 TO 20: PRINT _EMOJI_SMILEY; _EMOJI_ROCKET: NEXT
Check "after scrolling", CountColorful&(image, 0, 150, 31, 170) > 100
CLS: LOCATE 1, 40
PRINT _EMOJI_SMILEY;
CheckEqual "wraps to the next line", CSRLIN, 2
Check "nothing cut off", CountOther&(image, 312, 0, 319, 15, POINT(100, 100)) = 0
Finish "Edges"
SYSTEM

FUNCTION POINTAT~& (image AS LONG, x AS LONG, y AS LONG)
    DIM oldSource AS LONG
    oldSource = _SOURCE
    _SOURCE image
    POINTAT~& = POINT(x, y)
    _SOURCE oldSource
END FUNCTION

'$INCLUDE:'check.bm'
