' Mixes several fonts in one text: a normal font, and emoji and symbols from other ones
OPTION _EXPLICIT
$EMBED:'./../../../internal/support/emoji/NotoColorEmoji-COLRv1.ttf','emoji'

DIM text AS LONG, emoji AS LONG
SCREEN _NEWIMAGE(800, 260, 32)
_TITLE "Font fallback"
CLS , _RGB32(250, 246, 235)
COLOR _RGB32(40, 40, 60), 0

text = FirstFont("DejaVuSerif.ttf,dejavu/DejaVuSerif.ttf,georgia.ttf,Supplemental/Georgia.ttf", 40)
emoji = _LOADFONT(_EMBEDDED$("emoji"), 40, "memory, color")
IF text = 0 THEN text = 16 ' the built-in font can have fallbacks too
_FONTFALLBACK text, emoji
_FONT text

PRINT "Liftoff "; _EMOJI_ROCKET; " to the "; _EMOJI_CRESCENT_MOON
PRINT "Flags "; _EMOJI_FLAG_JAPAN; _EMOJI_FLAG_BRAZIL; " and "; _EMOJI_WOMAN + _EMOJI_JOINER + _EMOJI_LAPTOP

' _UPRINTSTRING gets every character that the font doesn't have from the others, not just emoji
_UPRINTSTRING (0, 140), "UTF-8: caf" + CHR$(&HC3) + CHR$(&HA9) + " " + _EMOJI_HOT_BEVERAGE, , 8

' Returns the first font of a list that exists
FUNCTION FirstFont& (names AS STRING, size AS LONG)
    DIM p AS LONG, q AS LONG, f AS LONG
    p = 1
    DO
        q = INSTR(p, names, ",")
        IF q = 0 THEN q = LEN(names) + 1
        f = _LOADFONT(MID$(names, p, q - p), size)
        p = q + 1
    LOOP UNTIL f > 0 OR p > LEN(names)
    FirstFont = f
END FUNCTION
