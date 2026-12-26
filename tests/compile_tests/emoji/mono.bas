$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'
$EMOJI:MONO

DIM image AS LONG: image = _NEWIMAGE(320, 200, 32)
_DEST image
PRINT EMOJI_SMILEY;
CheckEqual "default", CountColorful&(image, 0, 0, 15, 15), 0
Check "drawn", CountOther&(image, 0, 0, 15, 15, _RGB32(0, 0, 0)) > 40
PRINT EMOJI_SMILEY + EMOJI_STYLE_COLOR;
Check "color on request", CountColorful&(image, 16, 0, 31, 15) > 50
Finish "$EMOJI:MONO"
SYSTEM

'$INCLUDE:'check.bm'
