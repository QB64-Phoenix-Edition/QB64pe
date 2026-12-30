
' Helpers for the debugger to tell which statement of a line is the next one.
'
' A statement is identified by the number of separators (a colon, THEN or ELSE)
' that follow its start. Counting from the end of the line means labels and
' anything else dropped from the start of a line don't matter.

' Used by the compiler: counts the separators in elements$ from element
' firstElement on. sep$ is the character between elements.
FUNCTION SeparatorsFrom& (elements$, firstElement AS LONG, sep$)
    DIM AS LONG position, nextSep, elementNumber, count, colonsAtEnd
    DIM element AS STRING

    position = 1
    DO WHILE position <= LEN(elements$)
        nextSep = INSTR(position, elements$, sep$)
        IF nextSep = 0 THEN nextSep = LEN(elements$) + 1
        element = UCASE$(MID$(elements$, position, nextSep - position))
        IF element = "'" THEN EXIT DO 'placeholder for a comment, or added after a colon at the end
        elementNumber = elementNumber + 1
        IF elementNumber >= firstElement THEN
            IF element = ":" THEN
                'only counted once something comes after them
                colonsAtEnd = colonsAtEnd + 1
            ELSE
                count = count + colonsAtEnd
                colonsAtEnd = 0
                IF element = "THEN" OR element = "ELSE" THEN count = count + 1
            END IF
        END IF
        position = nextSep + 1
    LOOP

    SeparatorsFrom& = count
END FUNCTION

' Used by the IDE: finds the first and last characters of the statement with
' that many separators after its start. firstChar is 0 if there isn't one.
SUB FindStatement (text$, separators AS LONG, firstChar AS LONG, lastChar AS LONG)
    DIM AS LONG i, wordStart, codeEnd, count, wanted, segment, segmentStart, segmentEnd
    DIM word AS STRING, previousWord AS STRING, char AS STRING
    REDIM AS LONG sepFirst(LEN(text$) + 1), sepLast(LEN(text$) + 1)
    REDIM isThen(LEN(text$) + 1) AS _BYTE

    firstChar = 0: lastChar = 0

    codeEnd = LEN(text$)
    i = 1
    DO WHILE i <= LEN(text$)
        char = MID$(text$, i, 1)
        SELECT CASE char
            CASE CHR$(34)
                i = INSTR(i + 1, text$, CHR$(34))
                IF i = 0 THEN EXIT DO
                previousWord = ""
            CASE "'"
                codeEnd = i - 1
                EXIT DO
            CASE ":"
                count = count + 1
                sepFirst(count) = i: sepLast(count) = i
                previousWord = ""
            CASE "A" TO "Z", "a" TO "z", "0" TO "9", "_", ".", "$"
                wordStart = i
                DO WHILE i < LEN(text$)
                    SELECT CASE MID$(text$, i + 1, 1)
                        CASE "A" TO "Z", "a" TO "z", "0" TO "9", "_", ".", "$": i = i + 1
                        CASE ELSE: EXIT DO
                    END SELECT
                LOOP
                word = UCASE$(MID$(text$, wordStart, i - wordStart + 1))
                IF word = "REM" THEN codeEnd = wordStart - 1: EXIT DO
                IF word = "THEN" OR (word = "ELSE" AND previousWord <> "CASE") THEN
                    count = count + 1
                    sepFirst(count) = wordStart: sepLast(count) = i
                    isThen(count) = (word = "THEN")
                END IF
                previousWord = word
            CASE " ", CHR$(9)
            CASE ELSE
                previousWord = ""
        END SELECT
        i = i + 1
    LOOP

    'colons with nothing after them don't count
    DO
        codeEnd = LEN(RTRIM$(LEFT$(text$, codeEnd)))
        IF count = 0 THEN EXIT DO
        IF sepFirst(count) <> codeEnd OR MID$(text$, sepFirst(count), 1) <> ":" THEN EXIT DO
        codeEnd = codeEnd - 1
        count = count - 1
    LOOP

    wanted = count - separators
    IF wanted < 0 OR separators < 0 THEN EXIT SUB

    segmentStart = 1
    IF wanted > 0 THEN segmentStart = sepLast(wanted) + 1
    segment = wanted + 1
    IF segment > count THEN
        segmentEnd = codeEnd
    ELSEIF isThen(segment) THEN
        segmentEnd = sepLast(segment)
    ELSE
        segmentEnd = sepFirst(segment) - 1
    END IF

    DO WHILE segmentStart <= segmentEnd
        IF MID$(text$, segmentStart, 1) <> " " THEN EXIT DO
        segmentStart = segmentStart + 1
    LOOP
    DO WHILE segmentEnd >= segmentStart
        IF MID$(text$, segmentEnd, 1) <> " " THEN EXIT DO
        segmentEnd = segmentEnd - 1
    LOOP
    IF segmentEnd < segmentStart THEN EXIT SUB

    firstChar = segmentStart
    lastChar = segmentEnd
END SUB
