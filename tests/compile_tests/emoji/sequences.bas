$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'
$EMOJI

' Everything here is one emoji
DIM image AS LONG: image = _NEWIMAGE(400, 200, 32)
_DEST image
CheckEqual "flag", _PRINTWIDTH(EMOJI_FLAG_JAPAN), 16
CheckEqual "keycap", _PRINTWIDTH(EMOJI_KEYCAP_1), 16
CheckEqual "skin tone", _PRINTWIDTH(EMOJI_THUMBS_UP + EMOJI_SKIN_TONE_DARK), 16
CheckEqual "joined", _PRINTWIDTH(EMOJI_WOMAN + EMOJI_JOINER + EMOJI_LAPTOP), 16
CheckEqual "mono", _PRINTWIDTH(EMOJI_RED_HEART + EMOJI_STYLE_MONO), 16
CheckEqual "color", _PRINTWIDTH(EMOJI_RED_HEART + EMOJI_STYLE_COLOR), 16
CheckEqual "two", _PRINTWIDTH(EMOJI_FLAG_JAPAN + EMOJI_FLAG_JAPAN), 32
CheckEqual "digits are text", _PRINTWIDTH("123#*"), 40
CheckEqual "incomplete", _PRINTWIDTH(LEFT$(EMOJI_SMILEY, 3)), 24
Finish "Widths"

' Skin tones are different from each other
_PRINTSTRING (0, 0), EMOJI_THUMBS_UP
_PRINTSTRING (16, 0), EMOJI_THUMBS_UP + EMOJI_SKIN_TONE_DARK
DIM x AS LONG, y AS LONG, different AS LONG
_SOURCE image
FOR y = 0 TO 15: FOR x = 0 TO 15
        IF POINT(x, y) <> POINT(x + 16, y) THEN different = different + 1
NEXT: NEXT
Check "skin tone is visible", different > 50
Finish "Skin tones"
SYSTEM

'$INCLUDE:'check.bm'
