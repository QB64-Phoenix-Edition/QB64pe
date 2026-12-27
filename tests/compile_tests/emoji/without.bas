$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'

' Without a fallback list there is no change to how text works
DIM image AS LONG, smiley AS STRING
smiley = CHR$(&HF0) + CHR$(&H9F) + CHR$(&H98) + CHR$(&H83)
image = _NEWIMAGE(320, 200, 32)
_DEST image
CheckEqual "width", _PRINTWIDTH(smiley), 32
PRINT smiley;
CheckEqual "POS", POS(0), 5
CheckEqual "no color", CountColorful&(image, 0, 0, 319, 199), 0
Finish "No fallback"
SYSTEM

'$INCLUDE:'check.bm'
