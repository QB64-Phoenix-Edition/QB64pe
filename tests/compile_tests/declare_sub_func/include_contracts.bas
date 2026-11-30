$CONSOLE:ONLY
'$INCLUDE:'contracts_nested.bi'
'$INCLUDE:'contracts.bi'
DECLARE SUB DoWork (other&)
DECLARE FUNCTION MakeValue (v AS LONG) AS IncludeRecord
DECLARE FUNCTION Twice& (other&)
DIM n AS LONG, result AS IncludeRecord
n = 20
DoWork n
result = MakeValue(n)
IF Twice(result.Value) <> 42 THEN PRINT "FAIL include result": SYSTEM
IF AnyText("OK") <> 42 THEN PRINT "FAIL include ANY": SYSTEM
PRINT "PASS include_contracts"
SYSTEM
'$INCLUDE:'contracts.bm'
