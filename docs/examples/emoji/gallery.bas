' Shows what emoji can do on a 32-bit screen. The fonts are a part of the program, so it looks the same everywhere
OPTION _EXPLICIT
$EMBED:'./../../../internal/support/emoji/NotoColorEmoji-COLRv1.ttf','color'
$EMBED:'./../../../internal/support/emoji/NotoEmoji-Mono.ttf','mono'

DIM colorFont AS LONG, monoFont AS LONG
colorFont = _LOADFONT(_EMBEDDED$("color"), 16, "memory, color")
monoFont = _LOADFONT(_EMBEDDED$("mono"), 16, "memory")
_FONTFALLBACK 16, colorFont
_FONTFALLBACK 16, monoFont ' for _EMOJI_STYLE_MONO, or if the first one doesn't have an emoji

DIM i AS LONG, x AS LONG, f AS LONG, s AS STRING
SCREEN _NEWIMAGE(800, 600, 32)
_TITLE "Emoji gallery"
COLOR _RGB32(230, 230, 240), _RGB32(24, 24, 40)
CLS

Heading 1, "Emoji are a part of the text " + _EMOJI_SPARKLES
PRINT "Coffee "; _EMOJI_HOT_BEVERAGE; ", rocket "; _EMOJI_ROCKET; ", party "; _EMOJI_PARTY_POPPER; " and pizza "; _EMOJI_PIZZA

Heading 5, "One color, or all of them"
FOR i = 0 TO 11
    COLOR _HSB32(i * 30, 80, 100)
    PRINT _EMOJI_ROCKET + _EMOJI_STYLE_MONO; " "; _EMOJI_ROCKET; "  ";
NEXT

Heading 9, "Skin tones"
PRINT _EMOJI_THUMBS_UP; " ";
PRINT _EMOJI_THUMBS_UP + _EMOJI_SKIN_TONE_LIGHT; " ";
PRINT _EMOJI_THUMBS_UP + _EMOJI_SKIN_TONE_MEDIUM_LIGHT; " ";
PRINT _EMOJI_THUMBS_UP + _EMOJI_SKIN_TONE_MEDIUM; " ";
PRINT _EMOJI_THUMBS_UP + _EMOJI_SKIN_TONE_MEDIUM_DARK; " ";
PRINT _EMOJI_THUMBS_UP + _EMOJI_SKIN_TONE_DARK

Heading 13, "Joined emoji, flags and keycaps"
PRINT _EMOJI_WOMAN + _EMOJI_JOINER + _EMOJI_LAPTOP; " "; _EMOJI_MAN + _EMOJI_JOINER + _EMOJI_ROCKET; "   ";
PRINT _EMOJI_FLAG_JAPAN; " "; _EMOJI_FLAG_BRAZIL; " "; _EMOJI_FLAG_GERMANY; " "; _EMOJI_RAINBOW_FLAG; "   ";
PRINT _EMOJI_KEYCAP_1; " "; _EMOJI_KEYCAP_2; " "; _EMOJI_KEYCAP_3

Heading 17, "As large as the font"
x = 8
FOR i = 1 TO 6
    f = _LOADFONT(_EMBEDDED$("mono"), i * 20, "memory")
    IF f <= 0 THEN EXIT FOR
    _FONTFALLBACK f, colorFont
    _FONT f
    s = _EMOJI_SMILING_FACE_WITH_SUNGLASSES
    _PRINTMODE _KEEPBACKGROUND
    _PRINTSTRING (x, 430 - i * 20), s
    x = x + _PRINTWIDTH(s) + 10
    _FONT 16
    _FREEFONT f
NEXT

' _PUTIMAGE can turn an emoji into a sprite
DIM sprite AS LONG
sprite = _NEWIMAGE(16, 16, 32)
_DEST sprite
_PRINTMODE _KEEPBACKGROUND
_PRINTSTRING (0, 0), _EMOJI_ALIEN_MONSTER
_DEST 0
FOR i = 0 TO 11
    _PUTIMAGE (8 + i * 66, 500 + 20 * SIN(i))-STEP(47, 47), sprite
NEXT
_FREEIMAGE sprite

SUB Heading (row AS LONG, text AS STRING)
    COLOR _RGB32(255, 210, 90)
    LOCATE row + 1, 2: PRINT text
    COLOR _RGB32(230, 230, 240)
    LOCATE row + 2, 2
END SUB
