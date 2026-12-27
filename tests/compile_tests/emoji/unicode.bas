$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'
CHDIR _STARTDIR$

DIM emojiFont AS LONG
emojiFont = _LOADFONT("../../../internal/support/emoji/NotoColorEmoji-COLRv1.ttf", 16, "color")
_FONTFALLBACK 16, emojiFont

DIM image AS LONG, f AS LONG, i AS LONG, w AS LONG, s AS STRING
DIM positions(0 TO 10) AS LONG
image = _NEWIMAGE(400, 200, 32)
_DEST image

' Unicode functions
CheckEqual "_UPRINTWIDTH", _UPRINTWIDTH(_EMOJI_SMILEY + "ab"), 32
_UPRINTSTRING (0, 0), "a" + _EMOJI_SMILEY + "b"
CheckEqual "a", CountColorful&(image, 0, 0, 7, 15), 0
Check "emoji", CountColorful&(image, 8, 0, 23, 15) > 50
CheckEqual "b", CountColorful&(image, 24, 0, 39, 15), 0
Check "b is drawn", CountOther&(image, 24, 0, 31, 15, POINTAT~&(image, 300, 100)) > 10
Finish "Built-in font"

s = MKL$(&H1F603) ' UTF-32
CLS
_UPRINTSTRING (0, 0), s, , 32
Check "UTF-32", CountColorful&(image, 0, 0, 15, 15) > 50
CheckEqual "UTF-32 width", _UPRINTWIDTH(s, 32), 16
s = MKI$(&HD83D) + MKI$(&HDE03) ' UTF-16
CLS
_UPRINTSTRING (0, 0), s, , 16
Check "UTF-16", CountColorful&(image, 0, 0, 15, 15) > 50
CheckEqual "UTF-16 width", _UPRINTWIDTH(s, 16), 16
Finish "Encodings"

i = _UCHARPOS("a" + _EMOJI_SMILEY + "b", positions(), 8)
CheckEqual "characters", i, 3
CheckEqual "first", positions(0), 0
CheckEqual "second", positions(1), 8
CheckEqual "third", positions(2), 24
CheckEqual "end", positions(3), 32
i = _UCHARPOS("a" + _EMOJI_SMILEY + "b", positions()) ' one position for every byte
CheckEqual "bytes", i, 6
CheckEqual "last byte", positions(5), 24
CheckEqual "end of bytes", positions(6), 32
Finish "_UCHARPOS"

' A TrueType font
f = _LOADFONT("../font/LiberationSans-Regular.ttf", 32)
_FONTFALLBACK f, emojiFont
_FONT f
CLS
w = _PRINTWIDTH("Hi ")
CheckEqual "width", _PRINTWIDTH("Hi " + _EMOJI_SMILEY), w + _FONTHEIGHT
CheckEqual "unicode width", _UPRINTWIDTH("Hi " + _EMOJI_SMILEY), _UPRINTWIDTH("Hi ") + _FONTHEIGHT
_PRINTSTRING (0, 0), "Hi " + _EMOJI_SMILEY
CheckEqual "text", CountColorful&(image, 0, 0, w - 1, 31), 0
Check "emoji", CountColorful&(image, w, 0, w + 31, 31) > 300
CLS
PRINT "Hi "; _EMOJI_SMILEY
Check "PRINT", CountColorful&(image, w, 0, w + 31, 31) > 300
CLS
_UPRINTSTRING (0, 0), "Hi " + _EMOJI_SMILEY
Check "_UPRINTSTRING", CountColorful&(image, w, 0, w + 31, 31) > 300
Finish "TrueType font"
SYSTEM

FUNCTION POINTAT~& (image AS LONG, x AS LONG, y AS LONG)
    DIM oldSource AS LONG
    oldSource = _SOURCE
    _SOURCE image
    POINTAT~& = POINT(x, y)
    _SOURCE oldSource
END FUNCTION

'$INCLUDE:'check.bm'
