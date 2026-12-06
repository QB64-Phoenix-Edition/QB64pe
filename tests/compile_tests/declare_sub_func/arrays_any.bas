$CONSOLE:ONLY
' Array rank compatibility and declaration-only ANY wildcard.
TYPE InputRecord
    Value AS LONG
END TYPE
TYPE ResultRecord
    Value AS LONG
END TYPE
DECLARE SUB ReadOne (v(2) AS LONG)
DECLARE SUB ReadTwo (v(1) AS LONG)
DECLARE SUB ReadTwo (v() AS LONG)
DECLARE FUNCTION ArrayResult (v(1) AS LONG) AS ResultRecord
DECLARE FUNCTION ArrayResult (v(2) AS LONG) AS ResultRecord
DECLARE SUB AnyValue (v AS ANY)
DECLARE SUB AnyValue (v AS LONG)
DECLARE SUB AnyValue (v AS ANY)
DECLARE SUB AnyArray (v() AS ANY)
DECLARE FUNCTION AnyText (v AS ANY) AS LONG
DECLARE FUNCTION AnyRecord (v AS ANY) AS ResultRecord
DECLARE SUB AnyFixed (v AS ANY)
DECLARE SUB AnyPair (a AS ANY, b AS LONG)
DECLARE SUB AnyPair (a AS STRING, b AS ANY)
DECLARE FUNCTION AnyRepeat& (v AS ANY)
DECLARE FUNCTION AnyRepeat& (other AS ANY)
DECLARE SUB AnyRecordArray (v() AS ANY)
DECLARE FUNCTION UnusedAny& (v AS INTEGER)
DECLARE FUNCTION UnusedAny& (v AS ANY)
DIM a(1 TO 2) AS LONG, b(1 TO 2, 1 TO 2) AS LONG
DIM n AS LONG, txt AS STRING, fixedText AS STRING * 4
DIM inputValue AS InputRecord, result AS ResultRecord, records(1) AS InputRecord
DIM smallValue AS INTEGER
a(1) = 40: ReadOne a()
VerifyDeclareCase a(1) = 42, "1D rank"
b(2, 2) = 40: ReadTwo b()
VerifyDeclareCase b(2, 2) = 42, "2D rank"
result = ArrayResult(b())
VerifyDeclareCase result.Value = 42, "array function UDT return"
n = 41: AnyValue n
VerifyDeclareCase n = 42, "any concrete merge"
a(1) = 41: AnyArray a()
VerifyDeclareCase a(1) = 42, "any array"
txt = "OK": VerifyDeclareCase AnyText(txt) = 42, "any string"
inputValue.Value = 42: result = AnyRecord(inputValue)
VerifyDeclareCase result.Value = 42, "any UDT"
fixedText = "ABCD": AnyFixed fixedText
VerifyDeclareCase fixedText = "DONE", "any fixed string"
n = 41: AnyPair txt, n
VerifyDeclareCase n = 42, "multiple wildcard slots"
smallValue = 42: VerifyDeclareCase AnyRepeat&(smallValue) = 42, "repeated any"
records(1).Value = 41: AnyRecordArray records()
VerifyDeclareCase records(1).Value = 42, "any UDT array"
PRINT "PASS arrays_any"
SYSTEM

SUB ReadOne (v(1) AS LONG)
    v(1) = v(1) + 2
END SUB
SUB ReadTwo (v(2) AS LONG)
    v(2, 2) = v(2, 2) + 2
END SUB
FUNCTION ArrayResult (v() AS LONG) AS ResultRecord
    ArrayResult.Value = v(2, 2)
END FUNCTION
SUB AnyValue (v AS LONG)
    v = v + 1
END SUB
SUB AnyArray (v() AS LONG)
    v(1) = v(1) + 1
END SUB
FUNCTION AnyText (v AS STRING) AS LONG
    IF v = "OK" THEN AnyText = 42
END FUNCTION
FUNCTION AnyRecord (v AS InputRecord) AS ResultRecord
    AnyRecord.Value = v.Value
END FUNCTION
SUB AnyFixed (v AS STRING * 4)
    IF v = "ABCD" THEN v = "DONE"
END SUB
SUB AnyPair (a AS STRING, b AS LONG)
    IF a = "OK" THEN b = b + 1
END SUB
FUNCTION AnyRepeat& (v AS INTEGER)
    AnyRepeat& = v
END FUNCTION
SUB AnyRecordArray (v() AS InputRecord)
    v(1).Value = v(1).Value + 1
END SUB
FUNCTION UnusedAny& (v AS INTEGER)
    UnusedAny& = v
END FUNCTION
SUB VerifyDeclareCase (ok AS LONG, caseName AS STRING)
    IF NOT ok THEN PRINT "FAIL "; caseName: SYSTEM
END SUB
