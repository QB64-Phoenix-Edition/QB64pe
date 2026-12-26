' Shows what $EMOJI can do on a 32-bit screen
$EMOJI
OPTION _EXPLICIT
$EMBED:'../../../internal/support/emoji/NotoEmoji-Mono.ttf','font' ' any font would do

DIM i AS LONG, x AS LONG, f AS LONG, s AS STRING
SCREEN _NEWIMAGE(800, 600, 32)
_TITLE "$EMOJI gallery"
COLOR _RGB32(230, 230, 240), _RGB32(24, 24, 40)
CLS

Heading 1, "Emoji are a part of the text " + EMOJI_SPARKLES
PRINT "Coffee "; EMOJI_HOT_BEVERAGE; ", rocket "; EMOJI_ROCKET; ", party "; EMOJI_PARTY_POPPER; " and pizza "; EMOJI_PIZZA

Heading 5, "One color, or all of them"
FOR i = 0 TO 11
    COLOR _HSB32(i * 30, 80, 100)
    PRINT EMOJI_ROCKET + EMOJI_STYLE_MONO; " "; EMOJI_ROCKET; "  ";
NEXT

Heading 9, "Skin tones"
PRINT EMOJI_THUMBS_UP; " ";
PRINT EMOJI_THUMBS_UP + EMOJI_SKIN_TONE_LIGHT; " ";
PRINT EMOJI_THUMBS_UP + EMOJI_SKIN_TONE_MEDIUM_LIGHT; " ";
PRINT EMOJI_THUMBS_UP + EMOJI_SKIN_TONE_MEDIUM; " ";
PRINT EMOJI_THUMBS_UP + EMOJI_SKIN_TONE_MEDIUM_DARK; " ";
PRINT EMOJI_THUMBS_UP + EMOJI_SKIN_TONE_DARK

Heading 13, "Joined emoji, flags and keycaps"
PRINT EMOJI_WOMAN + EMOJI_JOINER + EMOJI_LAPTOP; " "; EMOJI_MAN + EMOJI_JOINER + EMOJI_ROCKET; "   ";
PRINT EMOJI_FLAG_JAPAN; " "; EMOJI_FLAG_BRAZIL; " "; EMOJI_FLAG_GERMANY; " "; EMOJI_RAINBOW_FLAG; "   ";
PRINT EMOJI_KEYCAP_1; " "; EMOJI_KEYCAP_2; " "; EMOJI_KEYCAP_3

Heading 17, "As large as the font"
x = 8
FOR i = 1 TO 6
    f = _LOADFONT(_EMBEDDED$("font"), i * 20, "memory")
    IF f <= 0 THEN EXIT FOR
    _FONT f
    s = EMOJI_SMILING_FACE_WITH_SUNGLASSES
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
_PRINTSTRING (0, 0), EMOJI_ALIEN_MONSTER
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
