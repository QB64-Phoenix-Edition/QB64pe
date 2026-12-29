'Apply indentation to layout$ as per settings and remove control characters.
FUNCTION apply_layout_indent$ (original$)
    layout2$ = layout$
    'previous line was OK, so use layout if available

    IF LEN(layout2$) THEN

        'calculate recommended indent level
        l = LEN(layout2$)
        FOR i = 1 TO l
            IF ASC(layout2$, i) <> 32 OR i = l THEN
                IF ASC(layout2$, i) = 32 THEN
                    layout2$ = "": indent = i
                ELSE
                    indent = i - 1
                    layout2$ = RIGHT$(layout2$, LEN(layout2$) - i + 1)
                END IF
                EXIT FOR
            END IF
        NEXT

        layout3$ = layout2$: i2 = 1
        ignoresp = 0
        FOR i = 1 TO LEN(layout2$)
            a = ASC(layout2$, i)
            IF a = 34 THEN
                ignoresp = ignoresp + 1: IF ignoresp = 2 THEN ignoresp = 0
            END IF
            IF ignoresp = 0 THEN
                IF a = sp_asc THEN ASC(layout3$, i2) = 32: i2 = i2 + 1: GOTO skipchar
                IF a = sp2_asc THEN GOTO skipchar
            END IF
            ASC(layout3$, i2) = a: i2 = i2 + 1
            skipchar:
        NEXT
        layout2$ = LEFT$(layout3$, i2 - 1)

        IF IDEAutoIndent = 0 THEN
            'note: can assume auto-format
            'calculate old indent (if any)
            indent = 0
            l = LEN(original$)
            FOR i = 1 TO l
                IF ASC(original$, i) <> 32 OR i = l THEN
                    indent = i - 1
                    EXIT FOR
                END IF
            NEXT
            indent$ = SPACE$(indent)
        ELSE
            indent$ = SPACE$(indent * IDEAutoIndentSize)
        END IF

        olay$ = layout2$ 'save layouted line
        IF IDEAutoLayout = 0 THEN
            'note: can assume auto-indent
            l = LEN(original$)
            layout2$ = ""
            FOR i = 1 TO l
                IF ASC(original$, i) <> 32 OR i = l THEN
                    layout2$ = RIGHT$(original$, l - i + 1)
                    EXIT FOR
                END IF
            NEXT
        END IF

        IF layout2$ <> olay$ THEN layout2$ = MergeLayoutCase$(layout2$, olay$)

        IF LEN(layout2$) THEN
            apply_layout_indent$ = indent$ + layout2$
        END IF
    END IF 'len(layout2$)

END FUNCTION

'Used when auto single-spacing is off: returns typed$ with its own spacing, but with the
'keyword case (and ? expanded to PRINT) taken from formatted$, the auto-formatted version
'of the same line. A closing quote added by the formatter is added here too.
'The formatter may also rewrite numbers (01 -> 1) or insert semicolons (PRINT a$ b$), so
'both lines are brought back in step after such differences. Strings are never altered.
FUNCTION MergeLayoutCase$ (typed$, formatted$)
    DIM result$, ps$, nextChar$
    DIM t AS LONG, f AS LONG, tc AS LONG, fc AS LONG, quotes AS LONG, i AS LONG

    result$ = typed$

    'an unclosed string always runs to the end of the line, so that's where the quote goes
    FOR i = 1 TO LEN(formatted$)
        IF ASC(formatted$, i) = 34 THEN quotes = quotes + 1
    NEXT
    FOR i = 1 TO LEN(typed$)
        IF ASC(typed$, i) = 34 THEN quotes = quotes - 1
    NEXT
    IF quotes > 0 THEN result$ = result$ + CHR$(34)

    t = 1: f = 1
    DO WHILE t <= LEN(result$) AND f <= LEN(formatted$)
        tc = ASC(result$, t): fc = ASC(formatted$, f)

        IF tc = fc THEN
            t = t + 1: f = f + 1
        ELSEIF tc = 32 THEN 'skip spacing diff
            t = t + 1
        ELSEIF fc = 32 THEN
            f = f + 1
        ELSEIF tc = 63 AND UCASE$(MID$(formatted$, f, 5)) = "PRINT" THEN '? = PRINT, case is applied next
            ps$ = "print": nextChar$ = MID$(result$, t + 1, 1)
            IF nextChar$ <> " " AND nextChar$ <> "" THEN ps$ = ps$ + " "
            result$ = LEFT$(result$, t - 1) + ps$ + MID$(result$, t + 1)
        ELSEIF tc = 34 OR fc = 34 THEN 'out of step, continue at the start of the string
            t = INSTR(t, result$, CHR$(34))
            f = INSTR(f, formatted$, CHR$(34))
            IF t = 0 OR f = 0 THEN EXIT DO
        ELSEIF fc = 59 THEN 'inserted semicolon
            f = f + 1
        ELSEIF IsNumberChar&(tc) OR IsNumberChar&(fc) THEN 'rewritten number
            DO WHILE t <= LEN(result$)
                IF IsNumberChar&(ASC(result$, t)) = 0 THEN EXIT DO
                t = t + 1
            LOOP
            DO WHILE f <= LEN(formatted$)
                IF IsNumberChar&(ASC(formatted$, f)) = 0 THEN EXIT DO
                f = f + 1
            LOOP
        ELSE
            IF isalpha(tc) AND isalpha(fc) AND ABS(tc - fc) = 32 THEN ASC(result$, t) = fc 'KW case diff
            t = t + 1: f = f + 1
        END IF
    LOOP

    MergeLayoutCase$ = result$
END FUNCTION

FUNCTION IsNumberChar& (c AS LONG)
    IsNumberChar& = (c >= 48 AND c <= 57) OR c = 46
END FUNCTION
