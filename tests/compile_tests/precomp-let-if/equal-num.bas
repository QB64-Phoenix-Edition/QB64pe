$CONSOLE:ONLY

'number variables, various notations
$LET VAR1 = &B1100
$LET VAR2 = 1.2E+1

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

'check numbers, various notations
$IF 12 = &HC THEN
    PRINT "literal number = literal number"
$END IF
$IF VAR1 = &HC THEN
    PRINT "variable = literal number"
$END IF
$IF &O14 = VAR2 THEN
    PRINT "literal number = variable"
$END IF
$IF VAR1 = VAR2 THEN
    PRINT "variable = variable"
$END IF

SYSTEM

