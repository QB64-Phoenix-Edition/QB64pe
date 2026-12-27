$CONSOLE:ONLY
OPTION _EXPLICIT
'$INCLUDE:'check.bi'

' Windows and macOS always have an emoji font. Others might not, and then this has to fail like any other missing font
DIM AS LONG f, image, i, needed
$IF WIN OR MAC THEN
    needed = -1
$END IF
image = _NEWIMAGE(320, 200, 32)
_DEST image

FOR i = 1 TO 2
    IF i = 1 THEN f = _LOADFONT("", 32, "systememoji, color") ELSE f = _LOADFONT("", 32, "SystemEmoji")
    Check "loads", f > 0 OR needed = 0
    IF f > 0 THEN
        _FONTFALLBACK 16, f
        CLS: PRINT _EMOJI_SMILEY; _EMOJI_RED_HEART; "|";
        CheckEqual "width", POS(0), 6
        Check "drawn", CountOther&(image, 0, 0, 15, 15, _RGB32(0, 0, 0)) > 40
        Check "not a block", CountOther&(image, 0, 0, 15, 15, _RGB32(0, 0, 0)) < 256
        IF i = 1 THEN
            Check "color", CountColorful&(image, 0, 0, 15, 15) > 50
        ELSE
            CheckEqual "text color", CountColorful&(image, 0, 0, 31, 15), 0
        END IF
        _FONT f
        CLS: _UPRINTSTRING (0, 0), _EMOJI_SMILEY, , 8
        Check "on its own", CountOther&(image, 0, 0, 31, 31, _RGB32(0, 0, 0)) > 150
        _FONT 16
        _FONTFALLBACK 16, 0
        _FREEFONT f
    END IF
NEXT
Finish "System emoji"
SYSTEM

'$INCLUDE:'check.bm'
