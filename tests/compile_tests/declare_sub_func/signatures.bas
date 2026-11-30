$CONSOLE:ONLY
' Basic declarations, repeated signatures, suffixes, implicit types and optional DECLARE.
DEFINT Z-Z
DECLARE SUB WorkValue (v AS INTEGER)
DECLARE SUB workvalue (other%)
DECLARE SUB NoArgs
DECLARE SUB NoArgs ()
DECLARE FUNCTION Twice& (v AS LONG)
DECLARE FUNCTION Twice (other&) AS LONG
DECLARE FUNCTION TextResult$ (v AS STRING)
DECLARE FUNCTION TextResult (other$) AS STRING
DECLARE FUNCTION ZCalc (zValue)
DECLARE FUNCTION ZCalc% (v AS INTEGER)
DECLARE FUNCTION Unused& (v AS LONG)
DECLARE SUB UnusedSub (v AS LONG)
DECLARE FUNCTION NextPrefix AS LONG
DECLARE FUNCTION NextSuffix() AS LONG
DECLARE SUB Work.Part (v AS LONG)
DECLARE FUNCTION WideValue (v AS _UNSIGNED LONG) AS _UNSIGNED LONG
DECLARE FUNCTION WideValue~& (other~&)
DIM n AS LONG, smallValue AS INTEGER, s AS STRING, wide AS _UNSIGNED LONG
smallValue = 40: CALL WorkValue(smallValue)
VerifyDeclareCase smallValue = 42, "duplicate SUB"
NoArgs
VerifyDeclareCase Twice(21&) = 42, "function AS/suffix"
VerifyDeclareCase TextResult("O") = "OK", "string return"
VerifyDeclareCase ZCalc(21) = 42, "implicit DEFINT"
VerifyDeclareCase WithoutDeclare(21&) = 42, "optional DECLARE"
VerifyDeclareCase NextPrefix = 1, "STATIC prefix first call"
VerifyDeclareCase NextPrefix = 2, "STATIC prefix second call"
VerifyDeclareCase NextSuffix = 1, "STATIC suffix first call"
VerifyDeclareCase NextSuffix = 2, "STATIC suffix second call"
n = 40: Work.Part n
VerifyDeclareCase n = 42, "dotted name"
n = 41: Later n
VerifyDeclareCase n = 42, "declaration after definition"
wide = 4000000000~&
VerifyDeclareCase WideValue(wide) = wide, "unsigned return"
$LET DECLARE_SKIP = 0
$IF DECLARE_SKIP THEN
    DECLARE SUB Broken (v AS UnknownType)
$END IF
PRINT "PASS signatures"
SYSTEM

SUB WorkValue (v AS INTEGER)
    v = v + 2
END SUB
SUB NoArgs
END SUB
FUNCTION Twice (v AS LONG) AS LONG
    Twice = v * 2
END FUNCTION
FUNCTION TextResult (v AS STRING) AS STRING
    TextResult = v + "K"
END FUNCTION
FUNCTION ZCalc% (v AS INTEGER)
    ZCalc% = v * 2
END FUNCTION
FUNCTION WithoutDeclare (v AS LONG) AS LONG
    WithoutDeclare = v * 2
END FUNCTION
STATIC FUNCTION NextPrefix AS LONG
    DIM n AS LONG
    n = n + 1
    NextPrefix = n
END FUNCTION
FUNCTION NextSuffix AS LONG STATIC
    DIM n AS LONG
    n = n + 1
    NextSuffix = n
END FUNCTION
SUB Work.Part (v AS LONG)
    v = v + 2
END SUB
SUB Later (v AS LONG)
    v = v + 1
END SUB
DECLARE SUB Later (other&)
FUNCTION WideValue (v AS _UNSIGNED LONG) AS _UNSIGNED LONG
    WideValue = v
END FUNCTION
SUB VerifyDeclareCase (ok AS LONG, caseName AS STRING)
    IF NOT ok THEN PRINT "FAIL "; caseName: SYSTEM
END SUB
