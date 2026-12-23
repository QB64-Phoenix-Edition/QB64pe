$CONSOLE:ONLY
OPTION _EXPLICIT

DIM x AS LONG, a(0 TO 15) AS LONG
x = NOT 7
CheckValue x, -8, "prefix NOT"
x = NOT NOT 7
CheckValue x, 7, "double NOT"
x = 15 AND NOT 7
CheckValue x, 8, "AND NOT"
x = 15 OR NOT 7
CheckValue x, -1, "OR NOT"
x = 15 XOR NOT 7
CheckValue x, -9, "XOR NOT"
x = (NOT 7)
CheckValue x, -8, "parenthesized NOT"
x = NOT (15 = 7)
CheckValue x, -1, "NOT comparison"
x = NOT (15 <> 7)
CheckValue x, 0, "NOT true comparison"
x = _MAX(15, NOT 7)
CheckValue x, 15, "NOT after argument separator"
a(0) = 42
x = a(NOT -1)
CheckValue x, 42, "NOT in array index"
x = 15 AnD nOt 7
CheckValue x, 8, "mixed case"
x = 15 _ANDALSO NOT 7
CheckValue x, -1, "short-circuit ANDALSO NOT"
x = 0
IF NOT 0 THEN x = 1
CheckValue x, 1, "IF NOT"
PRINT "PASS valid_expressions"
SYSTEM

SUB CheckValue (actualValue AS LONG, expectedValue AS LONG, caseText AS STRING)
    IF actualValue <> expectedValue THEN
        PRINT "FAIL "; caseText; ": got "; actualValue; " expected "; expectedValue
        SYSTEM 1
    END IF
END SUB
