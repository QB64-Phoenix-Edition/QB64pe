$CONSOLE:ONLY
' A plain recursive SUB has to reach a few thousand levels on every platform.
' On macOS the program thread used to get the default stack of a secondary
' pthread (512 KB), and libqb_check_stack() keeps 256 KB of that in reserve,
' so this stopped with "Out of stack space" between 2,000 and 3,000 levels.
' Windows x64 (1 MB thread stack) gets past 6,000 at the same optimization.
CONST DEPTH = 4000

DIM SHARED total AS LONG

Recurse DEPTH

IF total = DEPTH THEN PRINT "PASS" ELSE PRINT "FAIL"; total
SYSTEM

SUB Recurse (n AS LONG)
    DIM label AS STRING

    label = "level" + STR$(n)
    IF n > 1 THEN Recurse n - 1

    ' Work after the call keeps the recursion from becoming a loop
    IF LEN(label) > 0 THEN total = total + 1
END SUB
