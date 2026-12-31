$CONSOLE:ONLY

'number variables, various notations
$LET VAR1 = 3
$LET VAR2 = 4
$LET VAR3 = 5

'defined/undefined checks
$IF VERSION >= 4 THEN
    PRINT "version >= literal number"
$END IF
$IF VAR1 <= VERSION THEN
    PRINT "variable <= version"
$END IF
$IF 1 <= VAR3 THEN
    PRINT "literal number <= variable"
$END IF
$IF VAR3 >= 4.95 THEN
    PRINT "variable >= literal number"
$END IF
$IF VAR1 < VAR2 AND VAR3 > VAR2 THEN
    PRINT "variable < variable AND variable > variable"
$END IF

SYSTEM

