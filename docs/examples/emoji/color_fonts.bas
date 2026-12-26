' Draws text with a color font. This doesn't need $EMOJI, any font with colors works:
' just add "color" to the options of _LOADFONT
OPTION _EXPLICIT
$EMBED:'../../../internal/support/emoji/NotoColorEmoji-COLRv1.ttf','font'

DIM f AS LONG
SCREEN _NEWIMAGE(640, 300, 32)
_TITLE "Color fonts"
CLS , _RGB32(250, 246, 235)
COLOR _RGB32(40, 40, 60), 0

f = _LOADFONT(_EMBEDDED$("font"), 128, "memory, color")
IF f <= 0 THEN PRINT "The font did not load": END
_FONT f

' UTF-32 needs no special characters in the source code: dragon, octopus, butterfly, rainbow
_UPRINTSTRING (20, 10), MKL$(&H1F409) + MKL$(&H1F419) + MKL$(&H1F98B) + MKL$(&H1F308), , 32

' A sequence is drawn as one emoji if the font has it, here a pirate flag: black flag, joiner, skull and crossbones
_UPRINTSTRING (20, 150), MKL$(&H1F3F4) + MKL$(&H200D) + MKL$(&H2620), , 32

_FONT 16
_FREEFONT f
_PRINTSTRING (200, 210), "One glyph made of three characters"
