$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'
CHDIR _STARTDIR$

DIM emojiFont AS LONG
emojiFont = _LOADFONT("../../../internal/support/emoji/NotoColorEmoji-COLRv1.ttf", 16, "color")
_FONTFALLBACK 16, emojiFont

DIM image AS LONG, text AS LONG
image = _NEWIMAGE(640, 400, 32)
_DEST image
PRINT USING "& costs $$##.##"; _EMOJI_PIZZA; 9.5
Check "PRINT USING", CountColorful&(image, 0, 0, 15, 15) > 50
CheckEqual "PRINT USING text", CountColorful&(image, 16, 0, 639, 15), 0
LOCATE 2, 1: WRITE _EMOJI_PIZZA
Check "WRITE", CountColorful&(image, 8, 16, 23, 31) > 50 ' after the quote
LOCATE 3, 1: PRINT TAB(10); _EMOJI_PIZZA; SPC(2); _EMOJI_PIZZA
Check "TAB", CountColorful&(image, 72, 32, 87, 47) > 50
Check "SPC", CountColorful&(image, 104, 32, 119, 47) > 50
Finish "Print statements"

' Text screens don't have emoji, so there every byte is a character
text = _NEWIMAGE(80, 25, 0)
_DEST text: _SOURCE text
CheckEqual "text screen width", _PRINTWIDTH(_EMOJI_PIZZA), 4
PRINT _EMOJI_PIZZA;
CheckEqual "text screen POS", POS(0), 5
CheckEqual "text screen character", SCREEN(1, 1), &HF0
_PRINTSTRING (10, 1), _EMOJI_PIZZA
CheckEqual "text screen _PRINTSTRING", SCREEN(1, 13), ASC(_EMOJI_PIZZA, 4)
_PUTIMAGE , text, image
CheckEqual "text screen color", CountColorful&(image, 0, 0, 639, 399), 0
Finish "Text screen"
SYSTEM

'$INCLUDE:'check.bm'
