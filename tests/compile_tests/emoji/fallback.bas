$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'
CHDIR _STARTDIR$

CONST FONTS = "../../../internal/support/emoji/"
DIM AS LONG image, colorFont, monoFont, sans, mono, small, w, x, i
DIM AS STRING s
DIM positions(0 TO 10) AS LONG
image = _NEWIMAGE(400, 200, 32)
_DEST image

' The first font that has the emoji wins
colorFont = _LOADFONT(FONTS + "NotoColorEmoji-COLRv1.ttf", 16, "color")
monoFont = _LOADFONT(FONTS + "NotoEmoji-Mono.ttf", 16)
_FONTFALLBACK 16, monoFont
_FONTFALLBACK 16, colorFont
_FONTFALLBACK 16, colorFont ' again, which doesn't do anything
PRINT _EMOJI_ROCKET;
CheckEqual "mono font first", CountColorful&(image, 0, 0, 15, 15), 0
Check "mono font is drawn", Drawn&(image, 0, 0, 15, 15) > 40
CLS: PRINT _EMOJI_ROCKET + _EMOJI_STYLE_COLOR;
Check "color style picks the color font", CountColorful&(image, 0, 0, 15, 15) > 50

_FONTFALLBACK 16, 0
CheckEqual "cleared", _PRINTWIDTH(_EMOJI_ROCKET), 32
_FONTFALLBACK 16, colorFont
_FONTFALLBACK 16, monoFont
CLS: PRINT _EMOJI_ROCKET;
Check "color font first", CountColorful&(image, 0, 0, 15, 15) > 50
CLS: PRINT _EMOJI_ROCKET + _EMOJI_STYLE_MONO;
CheckEqual "mono style picks the mono font", CountColorful&(image, 0, 0, 15, 15), 0
Finish "Order"

' Freeing a font takes it off the lists
_FREEFONT colorFont
CLS: PRINT _EMOJI_ROCKET;
CheckEqual "color font is gone", CountColorful&(image, 0, 0, 15, 15), 0
Check "mono font is still there", Drawn&(image, 0, 0, 15, 15) > 40
_FREEFONT monoFont
CheckEqual "no fonts left", _PRINTWIDTH(_EMOJI_ROCKET), 32
Finish "_FREEFONT"

' The same color font without the color option uses the text color
colorFont = _LOADFONT(FONTS + "NotoColorEmoji-COLRv1.ttf", 16)
_FONTFALLBACK 16, colorFont
CLS: PRINT _EMOJI_ROCKET;
CheckEqual "no color option", CountColorful&(image, 0, 0, 15, 15), 0
Check "no color option is drawn", Drawn&(image, 0, 0, 15, 15) > 40
Check "no color option isn't a block", Drawn&(image, 0, 0, 15, 15) < 240
_FONTFALLBACK 16, 0
Finish "Color font in the text color"

' Characters that aren't emoji
sans = _LOADFONT("../font/LiberationSans-Regular.ttf", 16)
s = MKL$(ASC("a")) + MKL$(&H416~&) + MKL$(ASC("b")) ' the built-in font doesn't have the cyrillic letter
CLS: _UPRINTSTRING (0, 0), s, , 32
i = Drawn&(image, 8, 0, 15, 15)
_FONTFALLBACK 16, sans
CLS: _UPRINTSTRING (0, 0), s, , 32
Check "other font for a letter", Drawn&(image, 8, 0, 23, 15) > i
w = _UPRINTWIDTH(s, 32)
Check "stays on the columns", w = 24 OR w = 32
i = _UCHARPOS(s, positions(), 32)
CheckEqual "characters", i, 3
CheckEqual "second", positions(1), 8
CheckEqual "third", positions(2), w - 8
CheckEqual "end", positions(3), w
CheckEqual "PRINT doesn't change", _PRINTWIDTH("a" + CHR$(&HD0) + CHR$(&H96)), 24

' With a background, which has to be the same everywhere
COLOR _RGB32(255, 255, 255), _RGB32(0, 0, 255)
CLS , _RGB32(0, 128, 0)
_UPRINTSTRING (10, 10), s, , 32
_SOURCE image
FOR x = 10 TO 10 + w - 1
    Check "background at" + STR$(x), POINT(x, 25) = _RGB32(0, 0, 255)
NEXT
Check "nothing before", POINT(9, 25) = _RGB32(0, 128, 0)
Check "nothing after", POINT(10 + w, 25) = _RGB32(0, 128, 0)
_FONTFALLBACK 16, 0
Finish "Other characters"

' TrueType fonts as the first one
COLOR _RGB32(255, 255, 255), _RGB32(0, 0, 0): CLS
colorFont = _LOADFONT(FONTS + "NotoColorEmoji-COLRv1.ttf", 32, "color")
mono = _LOADFONT("../font/LiberationMono-Regular.ttf", 32, "monospace")
_FONTFALLBACK mono, colorFont
_FONT mono
CheckEqual "monospace width", _PRINTWIDTH("a" + _EMOJI_ROCKET), 3 * _FONTWIDTH
PRINT "a"; _EMOJI_ROCKET; "b";
CheckEqual "monospace POS", POS(0), 5
Check "monospace color", CountColorful&(image, _FONTWIDTH, 0, 3 * _FONTWIDTH - 1, 31) > 200
_FONT 16
_FREEFONT mono

' The size of the fallback font doesn't matter for emoji
small = _LOADFONT(FONTS + "NotoColorEmoji-COLRv1.ttf", 8, "color")
_FREEFONT sans
sans = _LOADFONT("../font/LiberationSans-Regular.ttf", 32)
_FONTFALLBACK sans, small
_FONT sans: CLS
CheckEqual "size", _PRINTWIDTH(_EMOJI_ROCKET), 32
_PRINTSTRING (0, 0), _EMOJI_ROCKET
Check "fills the line", CountColorful&(image, 0, 0, 31, 31) > 200

' An emoji that none of the fonts has
_FONTFALLBACK sans, 0
_FREEFONT small
small = _LOADFONT("../font/LiberationMono-Regular.ttf", 32)
_FONTFALLBACK sans, small
CLS: _PRINTSTRING (0, 0), _EMOJI_ROCKET
CheckEqual "missing width", _PRINTWIDTH(_EMOJI_ROCKET), 32
Check "missing is an empty box", Drawn&(image, 0, 0, 31, 31) > 60 AND Drawn&(image, 8, 8, 23, 23) = 0
Finish "TrueType fonts"
SYSTEM

FUNCTION Drawn& (image AS LONG, x1 AS LONG, y1 AS LONG, x2 AS LONG, y2 AS LONG)
    Drawn& = CountOther&(image, x1, y1, x2, y2, _RGB32(0, 0, 0))
END FUNCTION

'$INCLUDE:'check.bm'
