$CONSOLE:ONLY
$UNSTABLE:TYPEFIELDS
TYPE InputRecord
    Value AS LONG
END TYPE
TYPE ResultRecord
    Text AS STRING
    Value AS LONG
END TYPE
TYPE DynamicRecord
    Nums(0 TO 1) _Dynamic AS LONG
    Text AS STRING
END TYPE
DECLARE FUNCTION MakeResult (v AS InputRecord) AS ResultRecord
DECLARE FUNCTION MakeResult (other AS inputrecord) AS resultrecord
DECLARE FUNCTION MakeZero AS ResultRecord
DECLARE FUNCTION MakeZero() AS ResultRecord
DECLARE FUNCTION Build.Part (v AS LONG) AS ResultRecord
DECLARE FUNCTION MakeDynamic (v AS LONG) AS DynamicRecord
DECLARE FUNCTION Unused AS ResultRecord
DIM inputValue AS InputRecord, result AS ResultRecord, dynResult AS DynamicRecord, other AS DynamicRecord
inputValue.Value = 42
result = MakeResult(inputValue)
VerifyDeclareCase result.Value = 42 AND result.Text = "OK", "distinct UDT argument and return"
result = MakeZero
VerifyDeclareCase result.Value = 42 AND result.Text = "ZERO", "zero argument UDT"
result = Build.Part(42&)
VerifyDeclareCase result.Value = 42, "dotted UDT function"
dynResult = MakeDynamic(42&)
VerifyDeclareCase dynResult.Nums(1) = 42 AND dynResult.Text = "OK", "dynamic UDT"
other = MakeBaseline(43&)
VerifyDeclareCase other.Nums(1) = 43 AND other.Text = "BASE", "dynamic UDT without DECLARE"
VerifyDeclareCase dynResult.Nums(1) = 42 AND dynResult.Text = "OK", "independent ownership"
PRINT "PASS udt_returns"
SYSTEM

FUNCTION MakeResult (v AS InputRecord) AS ResultRecord
    MakeResult.Value = v.Value
    MakeResult.Text = "OK"
END FUNCTION
DECLARE FUNCTION MakeResult (v AS InputRecord) AS ResultRecord
FUNCTION MakeZero AS ResultRecord
    MakeZero.Value = 42
    MakeZero.Text = "ZERO"
END FUNCTION
FUNCTION Build.Part (v AS LONG) AS ResultRecord
    Build.Part.Value = v
END FUNCTION
FUNCTION MakeDynamic (v AS LONG) AS DynamicRecord
    MakeDynamic.Nums(1) = v
    MakeDynamic.Text = "OK"
END FUNCTION
FUNCTION MakeBaseline (v AS LONG) AS DynamicRecord
    MakeBaseline.Nums(1) = v
    MakeBaseline.Text = "BASE"
END FUNCTION
SUB VerifyDeclareCase (ok AS LONG, caseName AS STRING)
    IF NOT ok THEN PRINT "FAIL "; caseName: SYSTEM
END SUB
