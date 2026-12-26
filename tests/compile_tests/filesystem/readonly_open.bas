$CONSOLE:ONLY
OPTION _EXPLICIT

DIM SHARED ioError AS LONG, failures AS LONG

CONST modeInput = 1
CONST modeBinary = 2
CONST modeBinaryRead = 3
CONST modeRandom = 4
CONST modeRandomRead = 5
CONST modeBinaryRW = 6
CONST modeBinaryWrite = 7
CONST modeRandomRW = 8
CONST modeOutput = 9
CONST modeAppend = 10
CONST modePut = 11
CONST modePutNew = 12

DIM windowsOS AS LONG, shellResult AS LONG, attrFlags AS LONG
DIM workDir AS STRING, sep AS STRING, roFile AS STRING, rwFile AS STRING, absentFile AS STRING
DIM attempt AS LONG, createdDir AS LONG

ON ERROR GOTO CaptureIOError

windowsOS = INSTR(_OS$, "[WINDOWS]") <> 0
IF windowsOS THEN sep = CHR$(92) ELSE sep = "/"

' Keep all fixtures in a directory owned by this test, never overwrite a user file.
RANDOMIZE TIMER
FOR attempt = 1 TO 100
    workDir = "qb64pe_issue231_" + LTRIM$(STR$(INT(RND * 1000000000)))
    IF NOT _DIREXISTS(workDir) AND NOT _FILEEXISTS(workDir) THEN
        ioError = 0
        MKDIR workDir
        IF ioError = 0 THEN
            createdDir = -1
            EXIT FOR
        END IF
    END IF
NEXT
IF NOT createdDir THEN
    PRINT "FAIL: cannot create test directory"
    SYSTEM 1
END IF

roFile = workDir + sep + "readonly.dat"
rwFile = workDir + sep + "writable.dat"
absentFile = workDir + sep + "missing.dat"

' The same fixture and expectations are used on Windows, Linux and macOS.
' On Unix, run as an ordinary (non-root) user on a filesystem honoring chmod.
' Do not skip failures when write access is not actually restricted.
ioError = 0
_WRITEFILE roFile, "ABCD"
CheckResult ioError = 0, "create read-only fixture"

IF failures = 0 THEN
    ioError = 0
    IF windowsOS THEN
        shellResult = _SHELLHIDE("attrib +R " + CHR$(34) + roFile + CHR$(34))
    ELSE
        shellResult = _SHELLHIDE("chmod 444 " + CHR$(34) + roFile + CHR$(34))
    END IF
    CheckResult ioError = 0 AND shellResult = 0, "set read-only permissions"
    ioError = 0
    attrFlags = _GETATTR(roFile)
    CheckResult ioError = 0 AND (attrFlags AND 1) <> 0, "verify read-only attribute"
END IF

IF failures = 0 THEN
    CheckOpen roFile, modeInput, 0, "ABCD", "read-only INPUT"
    CheckOpen roFile, modeBinary, 0, "ABCD", "read-only BINARY"
    CheckOpen roFile, modeBinaryRead, 0, "ABCD", "read-only BINARY ACCESS READ"
    CheckOpen roFile, modeRandom, 0, "ABCD", "read-only RANDOM"
    CheckOpen roFile, modeRandomRead, 0, "ABCD", "read-only RANDOM ACCESS READ"

    CheckOpen roFile, modeBinaryRW, 70, "", "read-only BINARY ACCESS READ WRITE"
    CheckContents roFile, "ABCD", "contents after rejected BINARY READ WRITE"
    CheckOpen roFile, modeBinaryWrite, 70, "", "read-only BINARY ACCESS WRITE"
    CheckContents roFile, "ABCD", "contents after rejected BINARY WRITE"
    CheckOpen roFile, modeRandomRW, 70, "", "read-only RANDOM ACCESS READ WRITE"
    CheckContents roFile, "ABCD", "contents after rejected RANDOM READ WRITE"
    CheckOpen roFile, modeOutput, 70, "", "read-only OUTPUT"
    CheckContents roFile, "ABCD", "contents after rejected OUTPUT"
    CheckOpen roFile, modeAppend, 70, "", "read-only APPEND"
    CheckContents roFile, "ABCD", "contents after rejected APPEND"

    ' Implicit BINARY may open read-only, but PUT must not be allowed.
    CheckOpen roFile, modePut, 75, "", "PUT after implicit read-only fallback"
    CheckContents roFile, "ABCD", "contents after rejected PUT"

    ' A missing file still reports File not found and is not created by INPUT.
    CheckOpen absentFile, modeInput, 53, "", "missing INPUT"
    CheckResult _FILEEXISTS(absentFile) = 0, "missing INPUT does not create file"

    ' Verify normal file creation, read/write access, append and truncation.
    CheckOpen rwFile, modePutNew, 0, "", "create BINARY file"
    CheckContents rwFile, "ABCD", "new BINARY contents"
    CheckOpen rwFile, modeBinary, 0, "ABCD", "writable BINARY"
    CheckOpen rwFile, modeRandom, 0, "ABCD", "writable RANDOM"
    CheckOpen rwFile, modeBinaryRW, 0, "", "writable BINARY ACCESS READ WRITE"
    CheckOpen rwFile, modePut, 0, "", "writable PUT"
    CheckContents rwFile, "WXYZ", "contents after writable PUT"
    CheckOpen rwFile, modeAppend, 0, "", "writable APPEND"
    CheckContents rwFile, "WXYZWXYZ", "contents after writable APPEND"
    CheckOpen rwFile, modeOutput, 0, "", "writable OUTPUT"
    CheckContents rwFile, "WXYZ", "contents after writable OUTPUT"
END IF

' Restore permissions and remove only the files and directory we created.
IF _FILEEXISTS(roFile) THEN
    ioError = 0
    IF windowsOS THEN
        shellResult = _SHELLHIDE("attrib -R " + CHR$(34) + roFile + CHR$(34))
    ELSE
        shellResult = _SHELLHIDE("chmod 644 " + CHR$(34) + roFile + CHR$(34))
    END IF
    CheckResult ioError = 0 AND shellResult = 0, "restore permissions"
    ioError = 0
    KILL roFile
    CheckResult ioError = 0, "remove read-only fixture"
END IF
IF _FILEEXISTS(rwFile) THEN
    ioError = 0
    KILL rwFile
    CheckResult ioError = 0, "remove writable fixture"
END IF
IF _FILEEXISTS(absentFile) THEN
    ioError = 0
    KILL absentFile
    CheckResult ioError = 0, "remove unexpected missing fixture"
END IF
ioError = 0
RMDIR workDir
CheckResult ioError = 0, "remove test directory"

IF failures THEN SYSTEM 1
PRINT "PASS readonly_open"
SYSTEM

CaptureIOError:
IF ioError = 0 THEN ioError = ERR
RESUME NEXT

SUB CheckResult (condition AS LONG, caseName AS STRING)
    IF NOT condition THEN
        PRINT "FAIL: "; caseName
        failures = failures + 1
    END IF
END SUB

SUB CheckContents (fileSpec AS STRING, expectedText AS STRING, caseName AS STRING)
    DIM actualText AS STRING
    ioError = 0
    actualText = _READFILE$(fileSpec)
    CheckResult ioError = 0 AND actualText = expectedText, caseName
END SUB

SUB CheckOpen (fileSpec AS STRING, testMode AS LONG, expectedError AS LONG, expectedText AS STRING, caseName AS STRING)
    DIM fileNumber AS LONG, actualError AS LONG
    DIM actualText AS STRING, dataChunk AS STRING * 4

    actualText = ""
    fileNumber = FREEFILE
    ioError = 0

    SELECT CASE testMode
        CASE modeInput
            OPEN fileSpec FOR INPUT AS #fileNumber
        CASE modeBinary, modePut, modePutNew
            OPEN fileSpec FOR BINARY AS #fileNumber
        CASE modeBinaryRead
            OPEN fileSpec FOR BINARY ACCESS READ AS #fileNumber
        CASE modeRandom
            OPEN fileSpec FOR RANDOM AS #fileNumber LEN = 4
        CASE modeRandomRead
            OPEN fileSpec FOR RANDOM ACCESS READ AS #fileNumber LEN = 4
        CASE modeBinaryRW
            OPEN fileSpec FOR BINARY ACCESS READ WRITE AS #fileNumber
        CASE modeBinaryWrite
            OPEN fileSpec FOR BINARY ACCESS WRITE AS #fileNumber
        CASE modeRandomRW
            OPEN fileSpec FOR RANDOM ACCESS READ WRITE AS #fileNumber LEN = 4
        CASE modeOutput
            OPEN fileSpec FOR OUTPUT AS #fileNumber
        CASE modeAppend
            OPEN fileSpec FOR APPEND AS #fileNumber
    END SELECT

    IF ioError = 0 THEN
        SELECT CASE testMode
            CASE modeInput
                LINE INPUT #fileNumber, actualText
            CASE modeBinary, modeBinaryRead, modeRandom, modeRandomRead
                GET #fileNumber, 1, dataChunk
                actualText = dataChunk
            CASE modePut
                dataChunk = "WXYZ"
                PUT #fileNumber, 1, dataChunk
            CASE modePutNew
                dataChunk = "ABCD"
                PUT #fileNumber, 1, dataChunk
            CASE modeOutput, modeAppend
                PRINT #fileNumber, "WXYZ";
        END SELECT
        ' Even after a failed PUT, the file was opened and must be closed.
        CLOSE #fileNumber
    END IF

    actualError = ioError
    IF actualError <> expectedError THEN
        PRINT "FAIL: "; caseName; " expected error"; expectedError; ", got"; actualError
        failures = failures + 1
    ELSEIF expectedError = 0 THEN
        CheckResult actualText = expectedText, caseName + " data"
    END IF
END SUB
