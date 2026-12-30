' Tests the $DEBUG protocol without the IDE. The program starts copies of itself
' to be debugged, and plays the part of the IDE over the debugger's TCP connection.
'
' The parent runs detached, as QB64DEBUGPORT isn't set when it starts. Lines are
' found through their '@name markers, so this file can be edited freely.
$CONSOLE:ONLY
$DEBUG

DIM SHARED AS LONG host, client, port, n, lastStop, statement
DIM SHARED AS STRING buffer, text, value, errorText
DIM start AS DOUBLE, doneFile AS STRING

IF COMMAND$(1) = "debuggee" THEN
    CHDIR _STARTDIR$
    start = TIMER(.001)
    SELECT CASE COMMAND$(2)
        CASE "oneline"
            DO: _LIMIT 1000: LOOP UNTIL ABS(TIMER(.001) - start) > 5 '@oneline
        CASE "detach"
            DO
                n = n + 1
                _LIMIT 1000
            LOOP UNTIL ABS(TIMER(.001) - start) > 1
            OPEN COMMAND$(3) FOR OUTPUT AS #1
            CLOSE #1
        CASE "handled"
            ON ERROR GOTO handler
            ERROR 5
            n = 2 '@afterhandled
        CASE "unhandled"
            host = 1234 'the first global variable, see ReadHost$
            n = Same&(1) + ASC("") '@unhandled
            n = 1 '@afterunhandled
        CASE "runto"
            n = 1
            n = 2 '@ontheway
            n = 3
            n = 4 '@target
        CASE "statements"
            n = 0 '@before
            n = 1: n = 2: IF n = 2 THEN n = 3 '@several
            n = 4 '@after
        CASE "names"
            n = 0 '@start
            text = "a:b": IF n = 0 THEN n = 1 ELSE n = 2: REM x: y '@if
            here: n = 3: SELECT CASE n: CASE 1: n = 5: CASE ELSE: n = 6: END SELECT: '@case
            n = 7: n = _
                8: n = 9 '@continued
            n = 10
            DO: n = n + 1: LOOP UNTIL n > 11 '@loop
            n = 0
    END SELECT
    SYSTEM
END IF

' Paths are relative to the folder we were started from. The test script gives a
' folder for files.
CHDIR _STARTDIR$
doneFile = COMMAND$(1) + "/" + COMMAND$(2) + "-detached.txt"
IF _FILEEXISTS(doneFile) THEN KILL doneFile

port = 28500
DO
    port = port + 1
    host = _OPENHOST("TCP/IP:" + _TOSTR$(port))
LOOP UNTIL host <> 0 OR port = 28600
IF host = 0 THEN PRINT "No free port": SYSTEM 1
ENVIRON "QB64DEBUGPORT=" + _TOSTR$(port)
ENVIRON "QB64PE_NOPROMPT=y"

PRINT "Pause a loop that fits in one line: ";
Launch "oneline", "", "", "run"
_DELAY .5
Send "break"
PRINT NextStop$(2, "oneline")
Send "free"
CLOSE #client

PRINT "Detach from a running program: ";
Launch "detach", doneFile, "", "run"
_DELAY .3
Send "free"
PRINT NextStop$(.6, "");
start = TIMER(.001)
DO UNTIL _FILEEXISTS(doneFile) OR ABS(TIMER(.001) - start) > 5
    _LIMIT 50
LOOP
IF _FILEEXISTS(doneFile) THEN PRINT ", ran to the end" ELSE PRINT ", did not finish"
CLOSE #client
IF _FILEEXISTS(doneFile) THEN KILL doneFile

PRINT "Error caught by ON ERROR: ";
Launch "handled", "", "afterhandled", "run"
PRINT NextStop$(5, "afterhandled")
Send "run"
PRINT "Then: "; NextStop$(5, "")
CLOSE #client

PRINT "Error that is not caught: ";
Launch "unhandled", "", "", "run"
PRINT NextStop$(5, "unhandled"); ", "; errorText
PRINT "Read a variable after the error: "; ReadHost$
PRINT "Set next line is ignored after an error: ";
Send "set next line:" + MKL$(LineOf&("afterunhandled"))
PRINT NextStop$(.5, "")
PRINT "Go on after the error: ";
Send "run"
PRINT NextStop$(5, "")
CLOSE #client

PRINT "The IDE is gone while the program is paused: ";
Launch "detach", doneFile, "", "break"
text = NextStop$(5, "")
CLOSE #client
start = TIMER(.001)
DO UNTIL _FILEEXISTS(doneFile) OR ABS(TIMER(.001) - start) > 5
    _LIMIT 50
LOOP
IF _FILEEXISTS(doneFile) THEN PRINT "ran to the end" ELSE PRINT "did not finish"

PRINT "Run to line with a breakpoint on the way: ";
Launch "runto", "", "ontheway", "break"
text = NextStop$(5, "")
Send "run to line:" + MKL$(LineOf&("target"))
PRINT NextStop$(5, "ontheway")

PRINT "Command split across two packets: ";
text = "run to line:" + MKL$(LineOf&("target"))
text = MKL$(LEN(text)) + text
value = LEFT$(text, LEN(text) - 2)
PUT #client, , value
_DELAY .2
value = RIGHT$(text, 2)
PUT #client, , value
PRINT NextStop$(5, "target")
Send "run"
CLOSE #client

PRINT "Step through the statements of a line: ";
Launch "statements", "", "before", "run"
text = NextStop$(5, "before")
FOR n = 1 TO 5
    Send "step"
    IF n > 1 THEN PRINT ", ";
    PRINT NextStop$(5, "");
    IF lastStop = LineOf&("after") THEN EXIT FOR
NEXT
PRINT " after"; n; "steps"
Send "run"
CLOSE #client

PRINT "Step over goes by whole lines: ";
Launch "statements", "", "several", "run"
text = NextStop$(5, "several")
Send "step over"
PRINT NextStop$(5, "after")
Send "run"
CLOSE #client

PRINT "Step past a skipped line: ";
Launch "statements", "", "before", "run"
text = NextStop$(5, "before")
Send "set skip line:" + MKL$(LineOf&("several"))
Send "step"
PRINT NextStop$(5, "after")
Send "run"
CLOSE #client

PRINT "Name each statement:"
Launch "names", "", "start", "run"
text = NextStop$(5, "start")
DO
    Send "step"
    text = NextStop$(5, "")
    IF lastStop > LineOf&("loop") OR LEFT$(text, 11) <> "line number" THEN EXIT DO
    PRINT "  "; StatementText$
LOOP
PRINT "End: "; text
Send "run"
CLOSE #client

CLOSE #host
IF _FILEEXISTS(doneFile) THEN KILL doneFile
SYSTEM

handler:
RESUME NEXT

' Starts a debuggee and does the handshake. breakAt$ is the marker of a line to
' set a breakpoint on, and mode$ is either "run" or "break".
SUB Launch (test$, argument$, breakAt$, mode$)
    DIM cmd AS STRING, started AS DOUBLE

    cmd = CHR$(34) + COMMAND$(0) + CHR$(34) + " debuggee " + test$
    IF LEN(argument$) THEN cmd = cmd + " " + CHR$(34) + argument$ + CHR$(34)
    ' keep what the debuggee prints out of this program's output
    $IF WIN THEN
        cmd = CHR$(34) + cmd + " >nul 2>&1" + CHR$(34)
    $ELSE
        cmd = cmd + " >/dev/null 2>&1"
    $END IF
    SHELL _DONTWAIT cmd

    buffer = ""
    started = TIMER(.001)
    DO
        client = _OPENCONNECTION(host)
        _LIMIT 100
    LOOP UNTIL client <> 0 OR ABS(TIMER(.001) - started) > 20
    IF client = 0 THEN PRINT "The debuggee did not connect": SYSTEM 1

    Send "vwatch:ok"
    Send "line count:" + MKL$(1000)
    IF LEN(breakAt$) THEN
        Send "breakpoint count:" + MKL$(1)
        Send "breakpoint list:" + MKL$(LineOf&(breakAt$))
    END IF
    Send mode$
END SUB

' Being in a function makes its last line the most recent one
FUNCTION Same& (number AS LONG)
    Same& = number
END FUNCTION

' Reads the debuggee's variable "host", number 0 in the list of global variables
FUNCTION ReadHost$
    DIM message AS STRING, started AS DOUBLE
    ' index, is array, line, index in the list, size of array indexes, size of
    ' array elements, element, offset, size, storage slot, scope and type
    Send "get global var:" + MKL$(1) + CHR$(0) + MKL$(0) + MKL$(0) + MKL$(0) + MKL$(0) + MKL$(0) + MKL$(0) + _
        MKL$(4) + MKL$(1) + MKI$(0) + MKI$(4) + "LONG"
    started = TIMER(.001)
    DO
        IF Receive%%(message) THEN
            IF LEFT$(message, 13) = "address read:" THEN ReadHost$ = _TOSTR$(CVL(RIGHT$(message, 4))): EXIT FUNCTION
        ELSE
            _LIMIT 200
        END IF
    LOOP UNTIL ABS(TIMER(.001) - started) > 5
    ReadHost$ = "nothing received"
END FUNCTION

SUB Send (message$)
    DIM packet AS STRING
    packet = MKL$(LEN(message$)) + message$
    PUT #client, , packet
END SUB

' Reads one message, FALSE if there isn't a complete one yet
FUNCTION Receive%% (message AS STRING)
    DIM chunk AS STRING, size AS LONG
    GET #client, , chunk
    buffer = buffer + chunk
    IF LEN(buffer) < 4 THEN EXIT FUNCTION
    size = CVL(LEFT$(buffer, 4))
    IF LEN(buffer) < size + 4 THEN EXIT FUNCTION
    message = MID$(buffer, 5, size)
    buffer = MID$(buffer, size + 5)
    Receive%% = _TRUE
END FUNCTION

' Waits for the debuggee to pause, fail or quit, and says where it was compared
' to the line with the marker expected$
FUNCTION NextStop$ (timeout!, expected$)
    DIM message AS STRING, kind AS STRING, started AS DOUBLE, stoppedAt AS LONG

    started = TIMER(.001)
    DO
        IF Receive%%(message) THEN
            kind = LEFT$(message, INSTR(message + ":", ":") - 1)
            SELECT CASE kind
                CASE "line number", "breakpoint", "error"
                    stoppedAt = CVL(RIGHT$(message, 4))
                    lastStop = stoppedAt
                    IF expected$ = "" THEN
                        NextStop$ = kind
                    ELSEIF stoppedAt = LineOf&(expected$) THEN
                        NextStop$ = kind + " at " + expected$
                    ELSE
                        NextStop$ = kind + " at the wrong line," + STR$(stoppedAt)
                    END IF
                    EXIT FUNCTION
                CASE "error text"
                    errorText = MID$(message, INSTR(message, ":") + 1)
                CASE "statement"
                    statement = CVL(RIGHT$(message, 4))
                CASE "quit"
                    NextStop$ = message
                    EXIT FUNCTION
            END SELECT
        ELSE
            IF _CONNECTED(client) = 0 THEN NextStop$ = "disconnected": EXIT FUNCTION
            _LIMIT 200
        END IF
    LOOP UNTIL ABS(TIMER(.001) - started) > timeout!
    NextStop$ = "nothing received"
END FUNCTION

FUNCTION LineOf& (marker$)
    DIM sourceLine AS STRING, count AS LONG, f AS LONG
    f = FREEFILE
    OPEN "protocol.bas" FOR INPUT AS #f
    DO UNTIL EOF(f)
        LINE INPUT #f, sourceLine
        count = count + 1
        IF RIGHT$(sourceLine, LEN(marker$) + 2) = "'@" + marker$ THEN LineOf& = count: EXIT DO
    LOOP
    CLOSE #f
END FUNCTION

' The source of the statement the debuggee is about to run
FUNCTION StatementText$
    DIM AS STRING sourceLine, whole
    DIM AS LONG f, count, firstChar, lastChar
    f = FREEFILE
    OPEN "protocol.bas" FOR INPUT AS #f
    DO
        LINE INPUT #f, sourceLine
        count = count + 1
        IF RIGHT$(sourceLine, 2) = " _" THEN
            whole = whole + LEFT$(sourceLine, LEN(sourceLine) - 1)
        ELSE
            whole = whole + sourceLine
            IF count >= lastStop THEN EXIT DO
            whole = ""
        END IF
    LOOP UNTIL EOF(f)
    CLOSE #f
    FindStatement whole, statement, firstChar, lastChar
    IF firstChar THEN StatementText$ = MID$(whole, firstChar, lastChar - firstChar + 1) ELSE StatementText$ = "not found"
END FUNCTION

'$INCLUDE:'../../../source/utilities/statement_position.bas'
