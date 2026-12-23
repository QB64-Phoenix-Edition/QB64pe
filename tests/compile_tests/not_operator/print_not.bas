$CONSOLE:ONLY
OPTION _EXPLICIT

DIM x AS LONG, a(0 TO 15) AS LONG
x = 15
a(1) = 15

' Use delimiters so significant numeric PRINT spacing is visible and
' no expected output line has trailing whitespace.
PRINT "original|"; 15 NOT 7; "|"
PRINT "explicit|"; 15; NOT 7; "|"
PRINT "variable|"; x NOT 7; "|"
PRINT "paren|"; (15) NOT 7; "|"
PRINT "function|"; ABS(15) NOT 7; "|"
PRINT "nested function|"; _MAX(15, ABS(-7)) NOT 7; "|"
PRINT "array|"; a(1) NOT 7; "|"
PRINT "multiple|"; 15 NOT 7 NOT 3; "|"
PRINT "double NOT|"; 15 NOT NOT 7; "|"
pRiNt "mixed|"; 15 nOt 7; "|"
IF 1 THEN PRINT "IF|"; 15 NOT 7; "|"
PRINT "colon|"; 15 NOT 7; "|": x = 1
PRINT "trailing|"; 15 NOT 7;
PRINT "|"
PRINT "string|"; "abc" NOT 7; "|"
PRINT "mixed string|"; "abc"123 NOT 7; "|"
PRINT "AND NOT|"; 15 AND NOT 7; "|"
PRINT "OR NOT|"; 15 OR NOT 7; "|"
PRINT "nested valid|"; (15 AND NOT 7); "|"
PRINT "after nested|"; (15 AND NOT 7) NOT 3; "|"
PRINT "comparison NOT|"; 15 = NOT 7; "|"
PRINT "prefix|"; NOT 7; "|"
PRINT "NOT first|"; NOT 7 NOT 3; "|"
PRINT "with parens|"; 15 NOT (7); "|"
PRINT "negative|"; -15 NOT 7; "|"
PRINT "literal|"; "15 NOT 7"; "|"; "NOT"; "|"
PRINT "string comparison|"; "abc" = "def"; "|"
PRINT "old comparison|"; INT("hello" <> "world"); "|"
PRINT "AND|"; 15 AND 7; "|"
? "shorthand|"; 15 NOT 7; "|"
PRINT "reset|"; 15 NOT 7; "|"
PRINT "reset|"; 15 NOT 7; "|"
SYSTEM
