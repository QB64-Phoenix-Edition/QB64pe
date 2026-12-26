' The shortest emoji program. This works in every screen mode, including this one: SCREEN 0
$EMOJI

PRINT "Hello "; EMOJI_WAVING_HAND; " world "; EMOJI_GLOBE_SHOWING_EUROPE_AFRICA; "!"
PRINT

COLOR 14
PRINT EMOJI_SMILEY; " in its own colors, or in the current COLOR: ";
FOR i = 9 TO 15
    COLOR i
    PRINT EMOJI_SMILEY + EMOJI_STYLE_MONO; " ";
NEXT
COLOR 7
PRINT
