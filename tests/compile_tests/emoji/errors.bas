$CONSOLE:ONLY
OPTION _EXPLICIT
CHDIR _STARTDIR$

DIM f AS LONG, what AS STRING
ON ERROR GOTO failed
f = _LOADFONT("../font/LiberationSans-Regular.ttf", 16)

what = "no such font": _FONTFALLBACK 1000, f
what = "no such fallback": _FONTFALLBACK 16, 1000
what = "negative": _FONTFALLBACK 16, -1
what = "built-in fallback": _FONTFALLBACK f, 16
what = "itself": _FONTFALLBACK f, f
what = "text font": _FONTFALLBACK 17, f
what = "nothing to clear": _FONTFALLBACK 16, 0
what = "system emoji with a name": f = _LOADFONT("something.ttf", 16, "systememoji")
what = "system emoji size": f = _LOADFONT("", 0, "systememoji")
PRINT "done"
SYSTEM

failed:
PRINT what; ":"; ERR
RESUME NEXT
