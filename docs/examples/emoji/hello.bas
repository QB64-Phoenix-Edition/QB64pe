' The shortest emoji program. It uses the emoji font of the system, so there is nothing to ship with it
SCREEN _NEWIMAGE(640, 200, 32)
emoji& = _LOADFONT("", 16, "systememoji, color")
IF emoji& = 0 THEN PRINT "There is no emoji font on this system": END

_FONTFALLBACK 16, emoji& ' whatever the normal font (16) doesn't have comes from the emoji font
PRINT "Hello "; _EMOJI_WAVING_HAND; " world "; _EMOJI_GLOBE_SHOWING_EUROPE_AFRICA; "!"
PRINT

COLOR _RGB32(255, 255, 80)
PRINT _EMOJI_SMILEY; " in its own colors, or in the current COLOR: ";
FOR i = 0 TO 6
    COLOR _HSB32(i * 50, 80, 100)
    PRINT _EMOJI_SMILEY + _EMOJI_STYLE_MONO; " ";
NEXT
COLOR _RGB32(255, 255, 255)
PRINT
