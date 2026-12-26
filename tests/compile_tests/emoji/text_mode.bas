$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'
$EMOJI

DIM text AS LONG, other AS LONG, image AS LONG, i AS LONG
text = _NEWIMAGE(80, 25, 0)
other = _NEWIMAGE(80, 25, 0)
image = _NEWIMAGE(640, 400, 32)

_DEST text
CheckEqual "width", _PRINTWIDTH(EMOJI_SMILEY + "ab"), 4
PRINT EMOJI_SMILEY; "ab"
CheckEqual "CSRLIN", CSRLIN, 2
Check "color", At&(1, 1) > 50
CheckEqual "text has no color", CountColorful&(image, 16, 0, 31, 15), 0
Finish "Print"

LOCATE 1, 1: PRINT "x";
CheckEqual "first half overwritten", At&(1, 1), 0
LOCATE 1, 1: PRINT EMOJI_SMILEY;
Check "printed again", At&(1, 1) > 50
LOCATE 1, 2: PRINT "x";
CheckEqual "second half overwritten", At&(1, 1), 0
LOCATE 1, 1: PRINT EMOJI_SMILEY;
LOCATE 1, 2: PRINT EMOJI_ROCKET;
Check "overlapping, new one", At&(1, 2) > 50
CLS
CheckEqual "CLS", At&(1, 1), 0
Finish "Overwrite"

LOCATE 1, 80: PRINT EMOJI_SMILEY;
CheckEqual "wraps", CSRLIN, 2
CheckEqual "wraps, last column", CountColorful&(image, 632, 0, 639, 15), 0
Check "wraps, next line", At&(2, 1) > 50
CLS
LOCATE 10, 5: PRINT EMOJI_SMILEY;
LOCATE 25, 1: PRINT: PRINT
Check "scrolled up", At&(8, 5) > 50
CheckEqual "not at the old place", At&(10, 5), 0
VIEW PRINT 5 TO 12
LOCATE 12, 1: PRINT: PRINT
Check "scrolled in a view", At&(6, 5) > 50
VIEW PRINT
Finish "Scrolling"

CLS: LOCATE 3, 3: PRINT EMOJI_SMILEY;
_PUTIMAGE , text, other
_DEST other
Check "_PUTIMAGE to a text screen", AtOf&(other, 3, 3) > 50
_DEST text
i = _COPYIMAGE(text)
CLS
Check "_COPYIMAGE", AtOf&(i, 3, 3) > 50
CheckEqual "the original", At&(3, 3), 0
_FREEIMAGE i
Finish "Copies"

' Text attributes
COLOR 12, 1
LOCATE 1, 1: PRINT EMOJI_SMILEY + EMOJI_STYLE_MONO;
_PUTIMAGE , text, image
_SOURCE image
DIM x AS LONG, y AS LONG, greens AS LONG
Check "background", POINT(0, 0) = _PALETTECOLOR(1, text)
FOR y = 0 TO 15: FOR x = 0 TO 15
        IF _GREEN32(POINT(x, y)) > 90 THEN greens = greens + 1
NEXT: NEXT
CheckEqual "only text color", greens, 0
Check "drawn", CountOther&(image, 0, 0, 15, 15, _PALETTECOLOR(1, text)) > 40
_PRINTSTRING (5, 5), EMOJI_ROCKET
Check "_PRINTSTRING", At&(5, 5) > 50
Finish "Attributes"
SYSTEM

' Colorful pixels of the two characters at a position
FUNCTION At& (row AS LONG, column AS LONG)
    At& = AtOf&(_DEST, row, column)
END FUNCTION

FUNCTION AtOf& (source AS LONG, row AS LONG, column AS LONG)
    SHARED image AS LONG
    _PUTIMAGE , source, image
    AtOf& = CountColorful&(image, (column - 1) * 8, (row - 1) * 16, (column + 1) * 8 - 1, row * 16 - 1)
END FUNCTION

'$INCLUDE:'check.bm'
