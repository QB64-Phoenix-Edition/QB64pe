$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'
$EMOJI

DIM image AS LONG, text AS LONG, m AS _MEM
image = _NEWIMAGE(640, 400, 32)
_DEST image
PRINT USING "& costs $$##.##"; EMOJI_PIZZA; 9.5
Check "PRINT USING", CountColorful&(image, 0, 0, 15, 15) > 50
CheckEqual "PRINT USING text", CountColorful&(image, 16, 0, 639, 15), 0
LOCATE 2, 1: WRITE EMOJI_PIZZA
Check "WRITE", CountColorful&(image, 8, 16, 23, 31) > 50 ' after the quote
LOCATE 3, 1: PRINT TAB(10); EMOJI_PIZZA; SPC(2); EMOJI_PIZZA
Check "TAB", CountColorful&(image, 72, 32, 87, 47) > 50
Check "SPC", CountColorful&(image, 104, 32, 119, 47) > 50
Finish "Print statements"

text = _NEWIMAGE(80, 25, 0)
_DEST text: _SOURCE text
PRINT EMOJI_PIZZA;
CheckEqual "first placeholder", SCREEN(1, 1), 1
CheckEqual "second placeholder", SCREEN(1, 2), 255
m = _MEMIMAGE(text)
_MEMPUT m, m.OFFSET + 1, 64 + 7 AS _UNSIGNED _BYTE ' the attribute
_PUTIMAGE , text, image
Check "changed attribute", CountColorful&(image, 0, 0, 7, 15) > 25
_MEMPUT m, m.OFFSET, 65 AS _UNSIGNED _BYTE ' the character
_MEMPUT m, m.OFFSET + 1, 7 AS _UNSIGNED _BYTE
_PUTIMAGE , text, image
CheckEqual "changed character", CountColorful&(image, 0, 0, 15, 15), 0
_MEMFREE m
Finish "Text memory"
SYSTEM

'$INCLUDE:'check.bm'
