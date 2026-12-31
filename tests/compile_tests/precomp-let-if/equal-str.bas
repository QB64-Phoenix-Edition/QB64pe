$CONSOLE:ONLY

'string variables
$LET VAR1 = A.B.C
$LET VAR2 = A.B.C

'defined/undefined checks
$IF VAR1 = DEFINED THEN
    PRINT "variable = defined"
$END IF
$IF DEFINED = VAR2 THEN
    PRINT "defined = variable"
$END IF
$IF VAR = UNDEFINED THEN
    PRINT "variable = undefined"
$END IF
$IF UNDEFINED = VAR THEN
    PRINT "undefined = variable"
$END IF

'check strings
$IF A.B.C = A.B.C THEN
    PRINT "literal string = literal string"
$END IF
$IF VAR1 = A.B.C THEN
    PRINT "variable = literal string"
$END IF
$IF A.B.C = VAR2 THEN
    PRINT "literal string = variable"
$END IF
$IF VAR1 = VAR2 THEN
    PRINT "variable = variable"
$END IF

SYSTEM

