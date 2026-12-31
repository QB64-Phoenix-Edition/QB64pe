SUB ExportCodeAs (docFormat$)
    ' Get the current source code, convert it to the desired document format and
    ' then write the result into a file (program name or "Untitled" + extension).
    ' Forum and Wiki exports are pushed directly to the Clipboard and can directly
    ' be pasted into the Forum post or Wiki page. The exported code is highlighted
    ' according to the internal keyword lists and the keywords are linked to its
    ' respective Wiki pages. Documents will use the current IDE colors, the Forum
    ' and Wiki exports use its own fixed blue theme for highlighting. Further in
    ' documents the extended ASCII codes (>127) are encoded as UTF-8 to get them
    ' displayed correctly. However, the Forum and Wiki exports keep the original
    ' codepage encoding. Note that this actually might cause wrong characters in
    ' the Forum/Wiki, but it is required so that the examples can be copied back
    ' from the codeboxes into the IDE, which is usually the purpose of examples.
    '----------
    pNam$ = ideprogname$: IF pNam$ = "" THEN pNam$ = "Untitled" + tempfolderindexstr$ + ".bas"
    SELECT CASE LCASE$(docFormat$)
        CASE "html": ext$ = ".htm"
        CASE "rich": ext$ = ".rtf"
        CASE ELSE: ext$ = ""
    END SELECT
    IF ext$ <> "" THEN
        IF _FILEEXISTS(idepath$ + idepathsep$ + pNam$ + ext$) THEN
            IF ideyesnobox$("Export As...", "Overwrite file " + pNam$ + ext$) = "N" THEN EXIT SUB
        END IF
    END IF
    GOSUB GetThemeColors
    cEol$ = CHR$(10) '       '=> line break char(s)
    IF INSTR(_OS$, "[LINUX]") = 0 THEN cEol$ = CHR$(13) + cEol$
    '------------------------------
    PCOPY 3, 2: SCREEN , , 3, 0
    sTxt$ = getSelectedText$(-1) '=> source code text (current selection)
    IF sTxt$ = "" THEN
        FOR i& = 1 TO iden '     '=> get full source, if no selection was made
            sTxt$ = sTxt$ + idegetline(i&) + cEol$
            perc$ = _TOSTR$(INT(30 / iden * i&))
            IdeInfo = CHR$(0) + STRING$(3 - LEN(perc$), 32) + perc$ + "% exported..."
            UpdateIdeInfo
        NEXT i&
        WHILE RIGHT$(sTxt$, LEN(cEol$)) = cEol$ 'normalize line feeds at EOF
            sTxt$ = LEFT$(sTxt$, LEN(sTxt$) - LEN(cEol$))
        WEND
    END IF
    IF sTxt$ = "" THEN sTxt$ = sTxt$ + cEol$: ELSE sTxt$ = sTxt$ + cEol$ + cEol$
    sLen& = LEN(sTxt$) '         '=> source code length
    sPos& = 1 '                  '=> source code read position
    eTxt$ = SPACE$(1000000) '    '=> export text buffer
    ePos& = 1 '                  '=> export text buffer write position
    '----------
    post% = 0 ''=> GOSUB argument = 0/-1 (close pre current / post current char)
    what$ = "" '=> GOSUB argument = command descriptor
    '----------
    co% = 0 '=> comment processing
    le% = 0 '=> legacy metacommand processing
    me% = 0 '=> QB64 metacommand processing
    kw% = 0 '=> keyword processing
    nu% = 0 '=> literal number processing
    qu% = 0 '=> quote (literal string) processing
    '----------
    gl$ = "@_glAccum@_glAlphaFunc@_glAreTexturesResident@_glArrayElement@_glBegin@_glBindTexture@_glBitmap@_glBlendFunc@_glCallList@_glCallLists@_glClear@_glClearAccum@_glClearColor@_glClearDepth@_glClearIndex@_glClearStencil@_glClipPlane@_glColor3b@_glColor3bv@_glColor3d@_glColor3dv@_glColor3f@_glColor3fv@_glColor3i@_glColor3iv@_glColor3s@_glColor3sv@_glColor3ub@_glColor3ubv@_glColor3ui@_glColor3uiv@_glColor3us@_glColor3usv@_glColor4b@_glColor4bv@_glColor4d@_glColor4dv@_glColor4f@_glColor4fv@_glColor4i@_glColor4iv@_glColor4s@_glColor4sv@_glColor4ub@_glColor4ubv@_glColor4ui@_glColor4uiv@_glColor4us@_glColor4usv@_glColorMask@_glColorMaterial@_glColorPointer@_glCopyPixels@_glCopyTexImage1D@_glCopyTexImage2D@_glCopyTexSubImage1D@_glCopyTexSubImage2D@_glCullFace@_glDeleteLists@_glDeleteTextures@_glDepthFunc@_glDepthMask@_glDepthRange@_glDisable@_glDisableClientState@_glDrawArrays@_glDrawBuffer@_glDrawElements@_glDrawPixels@_glEdgeFlag@_glEdgeFlagPointer@_glEdgeFlagv@_glEnable@_glEnableClientState@_glEnd@_glEndList@_glEvalCoord1d@_glEvalCoord1dv@_glEvalCoord1f@_glEvalCoord1fv@_glEvalCoord2d@_glEvalCoord2dv@_glEvalCoord2f@_glEvalCoord2fv@_glEvalMesh1@_glEvalMesh2@_glEvalPoint1@_glEvalPoint2@_glFeedbackBuffer@_glFinish@_glFlush@_glFogf@_glFogfv@_glFogi@_glFogiv@_glFrontFace@_glFrustum@_glGenLists@_glGenTextures@_glGetBooleanv@_glGetClipPlane@_glGetDoublev@_glGetError@_glGetFloatv@_glGetIntegerv@_glGetLightfv@_glGetLightiv@_glGetMapdv@_glGetMapfv@_glGetMapiv@_glGetMaterialfv@_glGetMaterialiv@_glGetPixelMapfv@_glGetPixelMapuiv@_glGetPixelMapusv@_glGetPointerv@_glGetPolygonStipple@_glGetString@_glGetTexEnvfv@_glGetTexEnviv@_glGetTexGendv@_glGetTexGenfv@_glGetTexGeniv@_glGetTexImage@_glGetTexLevelParameterfv@_glGetTexLevelParameteriv@_glGetTexParameterfv@_glGetTexParameteriv@_glHint@_glIndexd@_glIndexdv@_glIndexf@_glIndexfv@_glIndexi@_glIndexiv@_glIndexMask@_glIndexPointer@_glIndexs@_glIndexsv@_glIndexub@_glIndexubv@_glInitNames@_glInterleavedArrays@_glIsEnabled@_glIsList@_glIsTexture@_glLightf@_glLightfv@_glLighti@_glLightiv@_glLightModelf@_glLightModelfv@_glLightModeli@_glLightModeliv@_glLineStipple@_glLineWidth@_glListBase@_glLoadIdentity@_glLoadMatrixd@_glLoadMatrixf@_glLoadName@_glLogicOp@_glMap1d@_glMap1f@_glMap2d@_glMap2f@_glMapGrid1d@_glMapGrid1f@_glMapGrid2d@_glMapGrid2f@_glMaterialf@_glMaterialfv@_glMateriali@_glMaterialiv@_glMatrixMode@_glMultMatrixd@_glMultMatrixf@_glNewList@_glNormal3b@_glNormal3bv@_glNormal3d@_glNormal3dv@_glNormal3f@_glNormal3fv@_glNormal3i@_glNormal3iv@_glNormal3s@_glNormal3sv@_glNormalPointer@_glOrtho@_glPassThrough@_glPixelMapfv@_glPixelMapuiv@_glPixelMapusv@_glPixelStoref@_glPixelStorei@_glPixelTransferf@_glPixelTransferi@_glPixelZoom@_glPointSize@_glPolygonMode@_glPolygonOffset@_glPolygonStipple@_glPopAttrib@_glPopClientAttrib@_glPopMatrix@_glPopName@_glPrioritizeTextures@_glPushAttrib@_glPushClientAttrib@_glPushMatrix@_glPushName@_glRasterPos2d@_glRasterPos2dv@_glRasterPos2f@_glRasterPos2fv@_glRasterPos2i@_glRasterPos2iv@_glRasterPos2s@_glRasterPos2sv@_glRasterPos3d@_glRasterPos3dv@_glRasterPos3f@_glRasterPos3fv@_glRasterPos3i@_glRasterPos3iv@_glRasterPos3s@_glRasterPos3sv@_glRasterPos4d@_glRasterPos4dv@_glRasterPos4f@_glRasterPos4fv@_glRasterPos4i@_glRasterPos4iv@_glRasterPos4s@_glRasterPos4sv@_glReadBuffer@_glReadPixels@_glRectd@_glRectdv@_glRectf@_glRectfv@_glRecti@_glRectiv@_glRects@_glRectsv@_glRenderMode@_glRotated@_glRotatef@_glScaled@_glScalef@_glScissor@_glSelectBuffer@_glShadeModel@_glStencilFunc@_glStencilMask@_glStencilOp@_glTexCoord1d@_glTexCoord1dv@_glTexCoord1f@_glTexCoord1fv@_glTexCoord1i@_glTexCoord1iv@_glTexCoord1s@_glTexCoord1sv@_glTexCoord2d@_glTexCoord2dv@_glTexCoord2f@_glTexCoord2fv@_glTexCoord2i@_glTexCoord2iv@_glTexCoord2s@_glTexCoord2sv@_glTexCoord3d@_glTexCoord3dv@_glTexCoord3f@_glTexCoord3fv@_glTexCoord3i@_glTexCoord3iv@_glTexCoord3s@_glTexCoord3sv@_glTexCoord4d@_glTexCoord4dv@_glTexCoord4f@_glTexCoord4fv@_glTexCoord4i@_glTexCoord4iv@_glTexCoord4s@_glTexCoord4sv@_glTexCoordPointer@_glTexEnvf@_glTexEnvfv@_glTexEnvi@_glTexEnviv@_glTexGend@_glTexGendv@_glTexGenf@_glTexGenfv@_glTexGeni@_glTexGeniv@_glTexImage1D@_glTexImage2D@_glTexParameterf@_glTexParameterfv@_glTexParameteri@_glTexParameteriv@_glTexSubImage1D@_glTexSubImage2D@_glTranslated@_glTranslatef@_gluPerspective@_glVertex2d@_glVertex2dv@_glVertex2f@_glVertex2fv@_glVertex2i@_glVertex2iv@_glVertex2s@_glVertex2sv@_glVertex3d@_glVertex3dv@_glVertex3f@_glVertex3fv@_glVertex3i@_glVertex3iv@_glVertex3s@_glVertex3sv@_glVertex4d@_glVertex4dv@_glVertex4f@_glVertex4fv@_glVertex4i@_glVertex4iv@_glVertex4s@_glVertex4sv@_glVertexPointer@_glViewport@"
    op% = 0 '=> simply link to OPEN page
    ma$ = "@_ARCCOT@_ARCCSC@_ARCSEC@_COT@_COTH@_COSH@_CSC@_CSCH@_SEC@_SECH@_SINH@_TANH@" 'derived math functions
    fu% = 0 '=> Wiki page +(function) check required
    fu$ = "@_ACCEPTFILEDROP@_AUTODISPLAY@_BLEND@_BLINK@_CAPSLOCK@_CLEARCOLOR@_CLIPBOARD$@_CLIPBOARDIMAGE@_CONTROLCHR@_DEST@_DISPLAY@_EXIT@_FONT@_FULLSCREEN@_MAPUNICODE@_MEM@_MEMGET@_MESSAGEBOX@_NUMLOCK@_OFFSET@_PALETTECOLOR@_PRINTMODE@_RESIZE@_SCREENICON@_SCROLLLOCK@_SMOOTH@_SOURCE@_WIDTH@ASC@MID$@PLAY@SCREEN@SEEK@SHELL@TIMER@"
    bo% = 0 '=> Wiki page +(boolean) check required
    bo$ = "@AND@OR@XOR@"
    '----------
    pc% = 0 ''=> pre-compiler indicator
    ml% = 0 ''=> meta line indicator
    dl% = 0 ''=> data line indicator
    cu% = 0 ''=> custom keyword indicator
    lb% = 0 ''=> line break indicator
    nl% = -1 '=> new line indicator
    nt% = -1 '=> new token indicator
    '----------
    nc% = 0 '=> parenthesis nesting counter
    in% = 0 '=> ignore next keyword
    sk% = 0 '=> skip copying current char
    '----------
    ugl$ = UCASE$(gl$)
    GOSUB OpenCodeBlock
    WHILE sPos& <= sLen&
        perc$ = _TOSTR$(30 + INT(70 / sLen& * sPos&))
        IdeInfo = CHR$(0) + STRING$(3 - LEN(perc$), 32) + perc$ + "% exported..."
        UpdateIdeInfo
        '----------
        curr% = ASC(sTxt$, sPos&) '=> current char's ASCII value
        reParse:
        SELECT CASE curr% '       '=> general parsing and handling
            CASE 10, 13 'line feed
                IF NOT lb% THEN
                    IF me% THEN
                        IF NOT in% THEN GOSUB VerifyKeyword: GOSUB WriteLink: ELSE me$ = "": in% = 0
                        me% = 0: le% = 0
                    END IF
                    IF kw% THEN
                        IF NOT in% THEN GOSUB VerifyKeyword: GOSUB WriteLink: ELSE kw$ = "": in% = 0
                        kw% = 0
                    END IF
                    IF co% THEN post% = 0: what$ = "co": GOSUB CloseText: co% = 0
                    IF qu% THEN
                        ASC(eTxt$, ePos&) = 34: ePos& = ePos& + 1
                        post% = 0: what$ = "qu": GOSUB CloseText: qu% = 0
                    END IF
                    IF nu% THEN post% = 0: what$ = "nu": GOSUB CloseText: nu% = 0
                    IF sPos& > 1 THEN
                        IF ASC(sTxt$, sPos& - 1) <> 95 THEN op% = 0: fu% = 0: bo% = 0
                    ELSE
                        op% = 0: fu% = 0: bo% = 0
                    END IF
                    GOSUB EndLineOps
                    IF curr% = 13 THEN lb% = -1
                END IF
                IF curr% = 10 THEN pc% = 0: ml% = 0: dl% = 0: lb% = 0: nl% = -1: nt% = -1
            CASE 9, 32 'space
                IF me% THEN
                    GOSUB VerifyKeyword: GOSUB WriteLink: me% = 0: le% = 0
                    SELECT CASE UCASE$(me$)
                        CASE "$LET", "$ELSE", "$END": pc% = -1
                        CASE "$IF", "$ELSEIF": pc% = -1: bo% = -1
                    END SELECT
                END IF
                IF kw% THEN
                    IF NOT in% THEN GOSUB VerifyKeyword: GOSUB WriteLink: ELSE kw$ = "": in% = 0
                    kw% = 0: IF in% THEN sk% = -1
                    SELECT CASE UCASE$(kw$)
                        CASE "REM": IF NOT (co% OR qu%) THEN co% = -1: what$ = "co": GOSUB OpenText
                        CASE "DATA": dl% = -1
                        CASE "OPEN": op% = -1
                        CASE "CASE", "IF", "ELSEIF", "UNTIL", "WHILE": fu% = -1: bo% = -1
                        CASE "THEN", "ELSE": fu% = 0: bo% = 0
                        CASE ELSE
                            FOR i& = 1 TO idn
                                IF ids(i&).subfunc = 2 AND ids(i&).args > 0 THEN
                                    id$ = RTRIM$(ids(i&).n): uw$ = UCASE$(kw$)
                                    IF id$ = uw$ THEN fu% = -2: EXIT FOR
                                END IF
                            NEXT i&
                    END SELECT
                END IF
                IF nu% THEN post% = 0: what$ = "nu": GOSUB CloseText: nu% = 0
                nt% = -1
            CASE 34 '"
                IF NOT (co% OR qu%) THEN
                    IF me% OR kw% THEN curr% = 32: sPos& = sPos& - 1: GOTO reParse
                    qu% = -1: what$ = "qu": GOSUB OpenText
                ELSEIF qu% THEN
                    post% = -1: what$ = "qu": GOSUB CloseText: qu% = 0
                END IF
                IF NOT sk% THEN GOSUB EscapeChar 'html
            CASE 36 '$
                IF nl% OR le% THEN ml% = -1: me% = -1: me$ = "": nt% = 0
            CASE 38 '&
                IF nt% AND NOT (co% OR qu%) THEN
                    IF sPos& + 1 <= sLen& THEN
                        IF INSTR("BHO", CHR$(ASC(sTxt$, sPos& + 1))) > 0 THEN
                            nu% = -1: what$ = "nu": GOSUB OpenText: nt% = 0
                        END IF
                    END IF
                END IF
                IF NOT (me% OR kw%) THEN GOSUB EscapeChar 'html, wiki
            CASE 39 ''
                IF nl% THEN
                    IF sPos& + 1 <= sLen& THEN
                        IF ASC(sTxt$, sPos& + 1) = 36 THEN le% = -1: nt% = 0
                    END IF
                END IF
                IF NOT (co% OR qu%) THEN co% = -1: what$ = "co": GOSUB OpenText
            CASE 40, 41 '( )
                IF kw% THEN
                    IF NOT in% THEN GOSUB VerifyKeyword: GOSUB WriteLink: ELSE kw$ = "": in% = 0
                    kw% = 0
                END IF
                IF nu% THEN post% = 0: what$ = "nu": GOSUB CloseText: nu% = 0
                IF NOT (co% OR qu%) THEN
                    IF curr% = 40 THEN nc% = nc% + 1: ELSE nc% = nc% - 1
                END IF
                IF NOT (co% OR qu% OR (fu% < -1) OR bo%) THEN
                    IF nc% > 0 THEN fu% = -1: ELSE fu% = 0
                END IF
                nt% = -1
            CASE 42 TO 44, 47, 59 TO 62, 92, 94 '* + , / ; < = > \ ^
                IF kw% THEN
                    IF NOT in% THEN GOSUB VerifyKeyword: GOSUB WriteLink: ELSE kw$ = "": in% = 0
                    kw% = 0
                END IF
                IF nu% THEN post% = 0: what$ = "nu": GOSUB CloseText: nu% = 0
                IF curr% = 61 AND NOT (co% OR qu% OR (fu% < -1) OR bo%) THEN fu% = -3
                IF curr% = 60 OR curr% = 62 OR curr% = 92 THEN GOSUB EscapeChar 'html, rtf, wiki
                nt% = -1
            CASE 45 '-
                IF kw% THEN
                    IF NOT in% THEN GOSUB VerifyKeyword: GOSUB WriteLink: ELSE kw$ = "": in% = 0
                    kw% = 0
                END IF
                IF nu% THEN post% = 0: what$ = "nu": GOSUB CloseText: nu% = 0
                nt% = -1
                IF NOT (co% OR qu%) THEN
                    SELECT CASE ASC(sTxt$, sPos& - 1)
                        CASE 9, 32, 40, 42 TO 45, 47, 59 TO 63, 92, 94 'after this it may be a neg. sign
                            IF sPos& + 1 <= sLen& THEN
                                IF INSTR(".0123456789", CHR$(ASC(sTxt$, sPos& + 1))) > 0 THEN
                                    nu% = -1: what$ = "nu": GOSUB OpenText: nt% = 0
                                END IF
                            END IF
                    END SELECT
                END IF
            CASE 46 '.
                IF nt% AND NOT (co% OR qu%) THEN
                    IF sPos& + 1 <= sLen& THEN
                        IF INSTR("0123456789", CHR$(ASC(sTxt$, sPos& + 1))) > 0 THEN
                            nu% = -1: what$ = "nu": GOSUB OpenText: nt% = 0
                        END IF
                    END IF
                END IF
            CASE 48 TO 57 '0-9
                IF nt% AND NOT (co% OR qu%) THEN nu% = -1: what$ = "nu": GOSUB OpenText: nt% = 0
            CASE 58 ':
                IF me% THEN GOSUB VerifyKeyword: GOSUB WriteLink: me% = 0: le% = 0
                IF kw% THEN
                    IF NOT in% THEN GOSUB VerifyKeyword: GOSUB WriteLink: ELSE kw$ = "": in% = 0
                    kw% = 0
                END IF
                IF nu% THEN post% = 0: what$ = "nu": GOSUB CloseText: nu% = 0
                IF NOT (co% OR qu%) THEN op% = 0: fu% = 0: bo% = 0
                nt% = -1
            CASE 123, 125 '{ }
                GOSUB EscapeChar 'rtf
            CASE 63, 65 TO 90, 97 TO 122 '? A-Z a-z
                IF nt% AND NOT (co% OR qu%) THEN kw% = -1: kw$ = "": nt% = 0
                IF nl% AND UCASE$(MID$(sTxt$, sPos&, 5)) = "REM $" THEN le% = -1
            CASE 95 '_
                IF nt% AND NOT (co% OR qu%) THEN
                    IF sPos& + 1 <= sLen& THEN
                        IF ASC(sTxt$, sPos& + 1) <> 13 AND ASC(sTxt$, sPos& + 1) <> 10 THEN
                            kw% = -1: kw$ = "": nt% = 0
                        END IF
                    END IF
                END IF
            CASE IS > 127 'ext. ASCII
                GOSUB EscapeChar 'html, rtf, forum, wiki
            CASE ELSE 'control, non-semantics, type suffix w/o further meaning
                nt% = 0
        END SELECT
        SELECT CASE curr% '       '=> keyword accumulation
            CASE 33, 35 TO 38, 46, 48 TO 57, 63, 65 TO 90, 95 TO 122, 126
                IF me% THEN me$ = me$ + CHR$(curr%): sk% = -1
                IF kw% THEN kw$ = kw$ + CHR$(curr%): sk% = -1
        END SELECT
        IF curr% <> 9 AND curr% <> 10 AND curr% <> 32 THEN nl% = 0
        IF NOT sk% THEN ASC(eTxt$, ePos&) = curr%: ePos& = ePos& + 1
        sk% = 0: sPos& = sPos& + 1
        '----------
        IF ePos& > LEN(eTxt$) - 10000 THEN eTxt$ = eTxt$ + SPACE$(1000000) 'expand export buffer, if needed
    WEND
    GOSUB CloseCodeBlock
    '----------
    PCOPY 2, 3
    SELECT CASE LCASE$(docFormat$)
        CASE "html", "rich"
            ideerror = 7
            OPEN idepath$ + idepathsep$ + pNam$ + ext$ FOR OUTPUT AS #151
            ideerror = 1
            PRINT #151, LEFT$(eTxt$, ePos& - 1);
            CLOSE #151
            ok% = idemessagebox("Export As...", "Export to " + pNam$ + ext$ + " completed.", "")
        CASE "disc"
            _CLIPBOARD$ = LEFT$(eTxt$, ePos& - 1)
            ok% = idemessagebox("Export As...", "Discord export to Clipboard completed.\n" +_
                                                "Codeblock size is " + _TOSTR$(ePos& - 1) + " chars.\n" +_
                                                "Note that codeblocks count into the Discord Message Limit,\n" +_
                                                "which is usually 2000 for regulars and 4000 for Nitro users.\n" +_
                                                "Big code is better dropped to Discord as file attachement.", "")
        CASE "foru", "wiki"
            _CLIPBOARD$ = LEFT$(eTxt$, ePos& - 1)
            ok% = idemessagebox("Export As...", "Forum/Wiki export to Clipboard completed.", "")
    END SELECT
    EXIT SUB
    '------------------------------
    OpenCodeBlock:
    SELECT CASE LCASE$(docFormat$)
        CASE "html": tmp$ = "<!DOCTYPE html><html lang=" + CHR$(34) + "en" + CHR$(34) + "><head><meta charset=" + CHR$(34) + "UTF-8" + CHR$(34) + "><title>" + AnsiTextToUtf8Text$(pNam$) + "</title></head><body><pre style=" + CHR$(34) + "font-size: 18px; background-color: " + bgc$ + "; color: " + txc$ + ";" + CHR$(34) + ">"
        CASE "rich": tmp$ = "{\rtf1\ansi\deff0{\fonttbl{\f0 Courier New;}}{\colortbl " + rtc$ + "}\pard\f0\fs32\cbpat6\paperh23811\paperw16838\margl142\margr142\margt142\margb142"
        CASE "disc": tmp$ = "```ansi" + cEol$ + CHR$(27) + "[0;0;1;39m"
        CASE "foru": tmp$ = "[qb=export]"
        CASE "wiki": tmp$ = "{{CodeStart}}"
        CASE ELSE: RETURN
    END SELECT
    MID$(eTxt$, ePos&, LEN(tmp$)) = tmp$: ePos& = ePos& + LEN(tmp$)
    IF LCASE$(docFormat$) <> "disc" AND LCASE$(docFormat$) <> "foru" THEN
        MID$(eTxt$, ePos&, LEN(cEol$)) = cEol$: ePos& = ePos& + LEN(cEol$)
    END IF
    RETURN
    '----------
    CloseCodeBlock:
    SELECT CASE LCASE$(docFormat$)
        CASE "html": tmp$ = "</pre></body></html>"
        CASE "rich": tmp$ = "}": ePos& = ePos& - 4 'remove final /par
        CASE "disc": tmp$ = "```"
        CASE "foru": tmp$ = "[/qb]"
        CASE "wiki": tmp$ = "{{CodeEnd}}"
        CASE ELSE: RETURN
    END SELECT
    ePos& = ePos& - LEN(cEol$) 'remove final code line feed
    MID$(eTxt$, ePos&, LEN(tmp$)) = tmp$: ePos& = ePos& + LEN(tmp$)
    MID$(eTxt$, ePos&, LEN(cEol$)) = cEol$: ePos& = ePos& + LEN(cEol$)
    RETURN
    '----------
    OpenText:
    IF ml% < -1 AND NOT pc% AND LCASE$(what$) <> "co" THEN RETURN
    SELECT CASE LCASE$(docFormat$)
        CASE "html"
            SELECT CASE LCASE$(what$)
                CASE "co": tmp$ = "<span style=" + CHR$(34) + "color: " + coc$ + ";" + CHR$(34) + ">"
                CASE "nu": tmp$ = "<span style=" + CHR$(34) + "color: " + nuc$ + ";" + CHR$(34) + ">"
                CASE "qu": tmp$ = "<span style=" + CHR$(34) + "color: " + quc$ + ";" + CHR$(34) + ">"
                CASE ELSE: RETURN
            END SELECT
        CASE "rich"
            SELECT CASE LCASE$(what$)
                CASE "co": tmp$ = "\cf1 "
                CASE "nu": tmp$ = "\cf4 "
                CASE "qu": tmp$ = "\cf5 "
                CASE ELSE: RETURN
            END SELECT
        CASE "disc"
            SELECT CASE LCASE$(what$)
                CASE "co": tmp$ = CHR$(27) + "[37m"
                CASE "nu": tmp$ = CHR$(27) + "[31m"
                CASE "qu": tmp$ = CHR$(27) + "[33m"
                CASE ELSE: RETURN
            END SELECT
        CASE "foru"
            SELECT CASE LCASE$(what$)
                CASE "co": tmp$ = "[color=#919191]"
                CASE "nu": tmp$ = "[color=#F580B1]"
                CASE "qu": tmp$ = "[color=#FFB100]"
                CASE ELSE: RETURN
            END SELECT
        CASE "wiki"
            SELECT CASE LCASE$(what$)
                CASE "co", "qu": tmp$ = "{{Text|<nowiki>"
                CASE "nu": tmp$ = "{{Text|"
                CASE ELSE: RETURN
            END SELECT
        CASE ELSE: RETURN
    END SELECT
    MID$(eTxt$, ePos&, LEN(tmp$)) = tmp$: ePos& = ePos& + LEN(tmp$)
    RETURN
    '----------
    CloseText:
    IF ml% < -1 AND NOT pc% AND LCASE$(what$) <> "co" THEN RETURN
    SELECT CASE LCASE$(docFormat$)
        CASE "html"
            SELECT CASE LCASE$(what$)
                CASE "co", "nu", "qu": tmp$ = "</span>"
                CASE ELSE: RETURN
            END SELECT
        CASE "rich"
            SELECT CASE LCASE$(what$)
                CASE "co", "nu", "qu": tmp$ = "\cf0 "
                CASE ELSE: RETURN
            END SELECT
        CASE "disc"
            SELECT CASE LCASE$(what$)
                CASE "co", "nu", "qu": tmp$ = CHR$(27) + "[39m"
                CASE ELSE: RETURN
            END SELECT
        CASE "foru"
            SELECT CASE LCASE$(what$)
                CASE "co", "nu", "qu": tmp$ = "[/color]"
                CASE ELSE: RETURN
            END SELECT
        CASE "wiki"
            SELECT CASE LCASE$(what$)
                CASE "co": tmp$ = "</nowiki>|#919191}}"
                CASE "nu": tmp$ = "|#F580B1}}"
                CASE "qu": tmp$ = "</nowiki>|#FFB100}}"
                CASE ELSE: RETURN
            END SELECT
        CASE ELSE: RETURN
    END SELECT
    IF post% THEN
        sk% = 0: GOSUB EscapeChar
        IF NOT sk% THEN ASC(eTxt$, ePos&) = curr%: ePos& = ePos& + 1: sk% = -1
    END IF
    MID$(eTxt$, ePos&, LEN(tmp$)) = tmp$: ePos& = ePos& + LEN(tmp$)
    RETURN
    '----------
    VerifyKeyword:
    IF me% THEN veri$ = me$: ELSE veri$ = kw$
    IF ASC(veri$, 1) <> 95 THEN flp% = 1: ELSE flp% = 2
    IF (ASC(veri$, flp%) = 36 OR ASC(veri$, flp%) = 63 OR isalpha(ASC(veri$, flp%))) AND (INSTR(listOfKeywords$, "@" + UCASE$(veri$) + "@") > 0) THEN
        IF me% AND le% THEN
            IF INSTR("$DYNAMIC$INCLUDE$STATIC$FORMAT", UCASE$(veri$)) = 0 THEN me$ = ""
        ELSEIF me% AND NOT le% THEN
            IF INSTR("$DYNAMIC$INCLUDE$STATIC$FORMAT", UCASE$(veri$)) > 0 THEN me$ = ""
        END IF
        IF ((ml% < -1 AND NOT pc%) OR dl%) AND me% THEN me$ = ""
        IF ((ml% < -1 AND NOT pc%) OR dl%) AND kw% THEN kw$ = ""
        IF pc% THEN me$ = veri$
    ELSEIF NOT (ml% < 0 OR dl%) AND INSTR(listOfCustomKeywords$, "@" + UCASE$(removesymbol2$(veri$)) + "@") > 0 THEN
        cu% = -1
    ELSEIF pc% AND INSTR(UserDefineList$, "@" + UCASE$(veri$) + "@") > 0 THEN
        cu% = -1
    ELSE
        IF me% THEN me$ = "": ELSE kw$ = ""
    END IF
    IF ml% < 0 AND curr% <> 58 THEN ml% = -2
    RETURN
    '----------
    FindWikiPage:
    IF me% THEN page$ = UCASE$(me$): ELSE page$ = UCASE$(kw$) 'Wiki pages are all caps
    IF LEFT$(page$, 3) = "_GL" _ANDALSO page$ <> "_GLRENDER" THEN
        page$ = MID$(gl$, INSTR(ugl$, "@" + page$ + "@") + 1, LEN(page$)) 'except _GL pages
        RETURN 'but in turn we can skip the remaining checks
    END IF
    IF page$ = "?" THEN page$ = "PRINT" 'special case
    IF op% THEN
        SELECT CASE page$
            CASE "OPEN", "AS": page$ = "OPEN": RETURN
            CASE "LEN"
                la$ = LTRIM$(StrReplace$(MID$(sTxt$, sPos&, 100), CHR$(9), " "))
                IF LEFT$(la$, 1) <> "(" THEN page$ = "OPEN": RETURN
            CASE "ACCESS", "LOCK", "SHARED", "READ", "WRITE": page$ = "OPEN#File_ACCESS_and_LOCK_Permissions": RETURN
            CASE "FOR", "OUTPUT", "APPEND", "INPUT", "BINARY", "RANDOM": page$ = "OPEN#File_Access_Modes": RETURN
        END SELECT
    END IF
    IF page$ = "_STATIC" OR page$ = "_DYNAMIC" THEN
        page$ = page$ + " (type field)"
    ELSEIF fu% < 0 AND INSTR(fu$, "@" + page$ + "@") > 0 THEN
        page$ = page$ + " (function)"
    ELSEIF bo% AND INSTR(bo$, "@" + page$ + "@") > 0 THEN
        page$ = page$ + " (boolean)"
    ELSEIF INSTR(ma$, "@" + page$ + "@") > 0 THEN
        page$ = "Mathematical Operations#Derived_Mathematical_Functions"
    ELSE
        ola$ = LTRIM$(StrReplace$(MID$(sTxt$, sPos&, 100), CHR$(9), " ")): sp% = LEN(ola$)
        sep% = INSTR(ola$, " "): IF sep% > 0 _ANDALSO sep% < sp% THEN sp% = sep%
        sep% = INSTR(ola$, CHR$(34)): IF sep% > 0 _ANDALSO sep% < sp% THEN sp% = sep%
        sep% = INSTR(ola$, "("): IF sep% > 0 _ANDALSO sep% < sp% THEN sp% = sep%
        sep% = INSTR(ola$, ":"): IF sep% > 0 _ANDALSO sep% < sp% THEN sp% = sep%
        sep% = INSTR(ola$, CHR$(13)): IF sep% > 0 _ANDALSO sep% < sp% THEN sp% = sep%
        sep% = INSTR(ola$, CHR$(10)): IF sep% > 0 _ANDALSO sep% < sp% THEN sp% = sep%
        la$ = RTRIM$(LEFT$(ola$, sp% - 1))
        SELECT EVERYCASE page$
            CASE "$END": IF UCASE$(la$) = "IF" THEN me$ = me$ + " " + la$: page$ = "$END IF": in% = -1
            CASE "_CONSOLECURSOR"
                IF UCASE$(la$) = "_HIDE" THEN kw$ = kw$ + " " + la$: in% = -1
                IF UCASE$(la$) = "_SHOW" THEN kw$ = kw$ + " " + la$: in% = -1
            CASE "CALL": IF UCASE$(la$) = "ABSOLUTE" THEN kw$ = kw$ + " " + la$: page$ = "CALL ABSOLUTE": in% = -1
            CASE "CASE"
                IF UCASE$(la$) = "IS" THEN kw$ = kw$ + " " + la$: page$ = "CASE IS": fu% = -1: bo% = -1: in% = -1
                IF UCASE$(la$) = "ELSE" THEN kw$ = kw$ + " " + la$: page$ = "CASE ELSE": fu% = 0: bo% = 0: in% = -1
            CASE "DECLARE": IF UCASE$(la$) = "LIBRARY" THEN kw$ = kw$ + " " + la$: page$ = "DECLARE LIBRARY": in% = -1
            CASE "DEF": IF UCASE$(la$) = "SEG" THEN kw$ = kw$ + " " + la$: page$ = "DEF SEG": in% = -1
            CASE "DO"
                IF UCASE$(la$) = "WHILE" THEN kw$ = kw$ + " " + la$: page$ = "DO...LOOP": fu% = -1: bo% = -1: in% = -1
                IF UCASE$(la$) = "UNTIL" THEN kw$ = kw$ + " " + la$: page$ = "DO...LOOP": fu% = -1: bo% = -1: in% = -1
            CASE "END"
                IF UCASE$(la$) = "DECLARE" THEN kw$ = kw$ + " " + la$: page$ = "END DECLARE": in% = -1
                IF UCASE$(la$) = "FUNCTION" THEN kw$ = kw$ + " " + la$: page$ = "END FUNCTION": in% = -1
                IF UCASE$(la$) = "IF" THEN kw$ = kw$ + " " + la$: page$ = "END IF": in% = -1
                IF UCASE$(la$) = "SELECT" THEN kw$ = kw$ + " " + la$: page$ = "END SELECT": in% = -1
                IF UCASE$(la$) = "SUB" THEN kw$ = kw$ + " " + la$: page$ = "END SUB": in% = -1
                IF UCASE$(la$) = "TYPE" THEN kw$ = kw$ + " " + la$: page$ = "END TYPE": in% = -1
            CASE "EXIT"
                IF UCASE$(la$) = "CASE" THEN kw$ = kw$ + " " + la$: page$ = "EXIT CASE": in% = -1
                IF UCASE$(la$) = "DO" THEN kw$ = kw$ + " " + la$: page$ = "EXIT DO": in% = -1
                IF UCASE$(la$) = "FOR" THEN kw$ = kw$ + " " + la$: page$ = "EXIT FOR": in% = -1
                IF UCASE$(la$) = "FUNCTION" THEN kw$ = kw$ + " " + la$: page$ = "EXIT FUNCTION": in% = -1
                IF UCASE$(la$) = "SELECT" THEN kw$ = kw$ + " " + la$: page$ = "EXIT SELECT": in% = -1
                IF UCASE$(la$) = "SUB" THEN kw$ = kw$ + " " + la$: page$ = "EXIT SUB": in% = -1
                IF UCASE$(la$) = "WHILE" THEN kw$ = kw$ + " " + la$: page$ = "EXIT WHILE": in% = -1
            CASE "GET", "PUT": IF LEFT$(ola$, 1) <> "#" THEN page$ = page$ + " (general)"
            CASE "KEY": IF UCASE$(la$) = "LIST" THEN kw$ = kw$ + " " + la$: page$ = "KEY LIST": in% = -1
            CASE "LPRINT": IF UCASE$(la$) = "USING" THEN kw$ = kw$ + " " + la$: page$ = "LPRINT USING": in% = -1
            CASE "LINE"
                IF UCASE$(la$) = "INPUT" THEN
                    kw$ = kw$ + " " + la$: page$ = "LINE INPUT": in% = -1
                    IF LEFT$(LTRIM$(MID$(ola$, 6)), 1) = "#" THEN page$ = page$ + " (file statement)"
                END IF
            CASE "LOOP"
                IF UCASE$(la$) = "WHILE" THEN kw$ = kw$ + " " + la$: page$ = "DO...LOOP": fu% = -1: bo% = -1: in% = -1
                IF UCASE$(la$) = "UNTIL" THEN kw$ = kw$ + " " + la$: page$ = "DO...LOOP": fu% = -1: bo% = -1: in% = -1
            CASE "ON"
                IF UCASE$(la$) = "ERROR" THEN kw$ = kw$ + " " + la$: page$ = "ON ERROR": in% = -1
                IF UCASE$(la$) = "KEY" THEN kw$ = kw$ + " " + la$: page$ = "ON KEY(n)": in% = -1
                IF UCASE$(la$) = "STRIG" THEN kw$ = kw$ + " " + la$: page$ = "ON STRIG(n)": in% = -1
                IF UCASE$(la$) = "TIMER" THEN kw$ = kw$ + " " + la$: page$ = "ON TIMER(n)": in% = -1
            CASE "OPTION": IF UCASE$(la$) = "BASE" THEN kw$ = kw$ + " " + la$: page$ = "OPTION BASE": in% = -1
            CASE "PALETTE": IF UCASE$(la$) = "USING" THEN kw$ = kw$ + " " + la$: page$ = "PALETTE USING": in% = -1
            CASE "PRINT"
                IF UCASE$(la$) = "USING" THEN
                    kw$ = kw$ + " " + la$: page$ = "PRINT USING": in% = -1
                    IF LEFT$(LTRIM$(MID$(ola$, 6)), 1) = "#" THEN page$ = page$ + " (file statement)"
                END IF
            CASE "RANDOMIZE": IF UCASE$(la$) = "USING" THEN kw$ = kw$ + " " + la$: page$ = "RANDOMIZE USING": in% = -1
            CASE "SELECT"
                IF UCASE$(la$) = "CASE" THEN kw$ = kw$ + " " + la$: page$ = "SELECT CASE": fu% = -1: bo% = -1: in% = -1
                IF UCASE$(la$) = "EVERYCASE" THEN kw$ = kw$ + " " + la$: page$ = "SELECT CASE": fu% = -1: bo% = -1: in% = -1
            CASE "SOUND"
                IF UCASE$(la$) = "WAIT" THEN kw$ = kw$ + " " + la$: in% = -1
                IF UCASE$(la$) = "RESUME" THEN kw$ = kw$ + " " + la$: in% = -1
            CASE "VIEW": IF UCASE$(la$) = "PRINT" THEN kw$ = kw$ + " " + la$: page$ = "VIEW PRINT": in% = -1
            CASE "INPUT", "PRINT", "WRITE": IF LEFT$(ola$, 1) = "#" THEN page$ = page$ + " (file statement)"
        END SELECT
    END IF
    RETURN
    '----------
    WriteLink:
    IF (me% AND me$ = "") OR (kw% AND kw$ = "") GOTO UnknownNoLinkNoColor
    IF cu% GOTO CustomNoLink
    GOSUB FindWikiPage
    IF me% AND le% AND co% THEN post% = 0: what$ = "co": GOSUB CloseText: co% = 0
    IF me% OR pc% THEN lnk$ = me$: ELSE lnk$ = kw$
    IF lnk$ = "?" THEN lnk$ = SCase$("Print") 'special case
    pal% = LEN(page$): lkl% = LEN(lnk$)
    SELECT CASE LCASE$(docFormat$)
        CASE "html"
            IF me% OR pc% THEN lkc$ = mec$: ELSE lkc$ = kwc$
            MID$(eTxt$, ePos&, (2 * pal%) + lkl% + 120) = "<a style=" + CHR$(34) + "text-decoration: none; color: " + lkc$ + ";" + CHR$(34) + " href=" + CHR$(34) + "https://qb64phoenix.com/qb64wiki/index.php?title=" + page$ + CHR$(34) + " title=" + CHR$(34) + page$ + CHR$(34) + ">" + lnk$ + "</a>"
            ePos& = ePos& + (2 * pal%) + lkl% + 120
        CASE "rich"
            IF me% OR pc% THEN lkc$ = "\cf2": ELSE lkc$ = "\cf3"
            MID$(eTxt$, ePos&, pal% + lkl% + 108) = "{\field{\*\fldinst HYPERLINK " + CHR$(34) + "https://qb64phoenix.com/qb64wiki/index.php?title=" + page$ + CHR$(34) + "}{\fldrslt{" + lkc$ + "\ul0 " + lnk$ + "}}}\cf0 "
            ePos& = ePos& + pal% + lkl% + 108
        CASE "disc"
            'linking to wiki not supported in Discord, hence we do coloring only
            IF me% OR pc% THEN lkc$ = CHR$(27) + "[36m": ELSE lkc$ = CHR$(27) + "[34m"
            MID$(eTxt$, ePos&, lkl% + 10) = lkc$ + lnk$ + CHR$(27) + "[39m"
            ePos& = ePos& + lkl% + 10
        CASE "foru"
            IF me% OR pc% THEN lkc$ = "#55FF55": ELSE lkc$ = "#4593D8"
            MID$(eTxt$, ePos&, pal% + lkl% + 84) = "[url=https://qb64phoenix.com/qb64wiki/index.php?title=" + page$ + "][color=" + lkc$ + "]" + lnk$ + "[/color][/url]"
            ePos& = ePos& + pal% + lkl% + 84
        CASE "wiki"
            IF me% OR pc% THEN lkc$ = "{{Cm|": ELSE lkc$ = "{{Cl|"
            IF page$ = lnk$ THEN
                MID$(eTxt$, ePos&, lkl% + 7) = lkc$ + lnk$ + "}}"
                ePos& = ePos& + lkl% + 7
            ELSE
                MID$(eTxt$, ePos&, pal% + lkl% + 8) = lkc$ + page$ + "|" + lnk$ + "}}"
                ePos& = ePos& + pal% + lkl% + 8
            END IF
        CASE ELSE: RETURN
    END SELECT
    RETURN
    '---
    CustomNoLink:
    cu% = 0: kwl% = LEN(kw$)
    SELECT CASE LCASE$(docFormat$)
        CASE "html"
            kw$ = StrReplace$(kw$, "&", "&amp;"): kwl% = LEN(kw$)
            MID$(eTxt$, ePos&, kwl% + 37) = "<span style=" + CHR$(34) + "color: " + mec$ + ";" + CHR$(34) + ">" + kw$ + "</span>"
            ePos& = ePos& + kwl% + 37
        CASE "rich"
            MID$(eTxt$, ePos&, kwl% + 10) = "\cf2 " + kw$ + "\cf0 "
            ePos& = ePos& + kwl% + 10
        CASE "disc"
            MID$(eTxt$, ePos&, kwl% + 10) = CHR$(27) + "[35m" + kw$ + CHR$(27) + "[39m"
            ePos& = ePos& + kwl% + 10
        CASE "foru"
            MID$(eTxt$, ePos&, kwl% + 23) = "[color=#55FF55]" + kw$ + "[/color]"
            ePos& = ePos& + kwl% + 23
        CASE "wiki"
            MID$(eTxt$, ePos&, kwl% + 17) = "{{Text|" + kw$ + "|#55FF55}}"
            ePos& = ePos& + kwl% + 17
        CASE ELSE: RETURN
    END SELECT
    RETURN
    '---
    UnknownNoLinkNoColor:
    IF LCASE$(docFormat$) = "html" THEN veri$ = StrReplace$(veri$, "&", "&amp;")
    MID$(eTxt$, ePos&, LEN(veri$)) = veri$: ePos& = ePos& + LEN(veri$): veri$ = ""
    RETURN
    '----------
    EscapeChar:
    SELECT CASE LCASE$(docFormat$)
        CASE "html"
            SELECT CASE curr%
                CASE 34: ech$ = "&quot;": sk% = -1
                CASE 38: ech$ = "&amp;": sk% = -1
                CASE 60: ech$ = "&lt;": sk% = -1
                CASE 62: ech$ = "&gt;": sk% = -1
                CASE IS > 127
                    uni& = _MAPUNICODE(curr%)
                    IF uni& = 0 THEN uni& = 65533 'replacement character
                    ech$ = UnicodeToUtf8Char$(uni&): sk% = -1
                CASE ELSE: RETURN
            END SELECT
        CASE "rich"
            SELECT CASE curr%
                CASE 92, 123, 125: ech$ = "\"
                CASE IS > 127
                    uni& = _MAPUNICODE(curr%)
                    IF uni& = 0 THEN uni& = 65533 'replacement character
                    ech$ = "\u" + _TOSTR$(uni&) + "\'bf": sk% = -1
                CASE ELSE: RETURN
            END SELECT
        CASE "foru" '         'Keeps the original encoding, so Forum/Wiki examples can be copied
            SELECT CASE curr% 'back to the IDE. However, chars appear wrong in the Forum/Wiki.
                CASE IS > 127: ech$ = "&#" + _TOSTR$(curr%) + ";": sk% = -1
                CASE ELSE: RETURN
            END SELECT
        CASE "wiki" '         'Keeps the original encoding, so Forum/Wiki examples can be copied
            SELECT CASE curr% 'back to the IDE. However, chars appear wrong in the Forum/Wiki.
                CASE 38: ech$ = "&amp;": sk% = -1
                CASE 60: ech$ = "&lt;": sk% = -1
                CASE 62: ech$ = "&gt;": sk% = -1
                CASE IS > 127: ech$ = "&#" + _TOSTR$(curr%) + ";": sk% = -1
                CASE ELSE: RETURN
            END SELECT
        CASE ELSE: RETURN
    END SELECT
    MID$(eTxt$, ePos&, LEN(ech$)) = ech$: ePos& = ePos& + LEN(ech$)
    RETURN
    '----------
    EndLineOps:
    SELECT CASE LCASE$(docFormat$)
        CASE "rich": tmp$ = "\par"
        CASE ELSE: RETURN
    END SELECT
    MID$(eTxt$, ePos&, LEN(tmp$)) = tmp$: ePos& = ePos& + LEN(tmp$)
    RETURN
    '----------
    GetThemeColors:
    txc$ = "#" + RIGHT$(HEX$(IDETextColor), 6)
    rtc$ = "\red" + _TOSTR$(_RED32(IDETextColor)) + "\green" + _TOSTR$(_GREEN32(IDETextColor)) + "\blue" + _TOSTR$(_BLUE32(IDETextColor)) + ";"
    coc$ = "#" + RIGHT$(HEX$(IDECommentColor), 6)
    rtc$ = rtc$ + "\red" + _TOSTR$(_RED32(IDECommentColor)) + "\green" + _TOSTR$(_GREEN32(IDECommentColor)) + "\blue" + _TOSTR$(_BLUE32(IDECommentColor)) + ";"
    mec$ = "#" + RIGHT$(HEX$(IDEMetaCommandColor), 6)
    rtc$ = rtc$ + "\red" + _TOSTR$(_RED32(IDEMetaCommandColor)) + "\green" + _TOSTR$(_GREEN32(IDEMetaCommandColor)) + "\blue" + _TOSTR$(_BLUE32(IDEMetaCommandColor)) + ";"
    kwc$ = "#" + RIGHT$(HEX$(IDEKeywordColor), 6)
    rtc$ = rtc$ + "\red" + _TOSTR$(_RED32(IDEKeywordColor)) + "\green" + _TOSTR$(_GREEN32(IDEKeywordColor)) + "\blue" + _TOSTR$(_BLUE32(IDEKeywordColor)) + ";"
    nuc$ = "#" + RIGHT$(HEX$(IDENumbersColor), 6)
    rtc$ = rtc$ + "\red" + _TOSTR$(_RED32(IDENumbersColor)) + "\green" + _TOSTR$(_GREEN32(IDENumbersColor)) + "\blue" + _TOSTR$(_BLUE32(IDENumbersColor)) + ";"
    quc$ = "#" + RIGHT$(HEX$(IDEQuoteColor), 6)
    rtc$ = rtc$ + "\red" + _TOSTR$(_RED32(IDEQuoteColor)) + "\green" + _TOSTR$(_GREEN32(IDEQuoteColor)) + "\blue" + _TOSTR$(_BLUE32(IDEQuoteColor)) + ";"
    bgc$ = "#" + RIGHT$(HEX$(IDEBackgroundColor), 6)
    rtc$ = rtc$ + "\red" + _TOSTR$(_RED32(IDEBackgroundColor)) + "\green" + _TOSTR$(_GREEN32(IDEBackgroundColor)) + "\blue" + _TOSTR$(_BLUE32(IDEBackgroundColor)) + ";"
    RETURN
END SUB

FUNCTION StripDiscordANSI$ (clip$)
    'BASIC code can't contain ESC chars except in strings. But to avoid any
    'copy'n'paste errors and also the IDE from getting upset, we usually add it
    'as CHR$(27) rather than entering it directly. Hence it's safe to assume
    'that every ESC is part of ANSI sequences we've added during Discord export.
    'I.e. we don't need to check for quoted strings and can rather directly
    'remove those sequences again when pasting.
    temp$ = clip$
    '--- strip block start (if any) ---
    IF LEFT$(temp$, 9) = "```ansi" + CHR$(13) + CHR$(10) THEN temp$ = MID$(temp$, 10)
    IF LEFT$(temp$, 8) = "```ansi" + CHR$(10) THEN temp$ = MID$(temp$, 9)
    '--- strip all ANSI sequences we use for Discord exports (if any) ---
    temp$ = StrRemove$(temp$, CHR$(27) + "[0;0;1;37m")
    temp$ = StrRemove$(temp$, CHR$(27) + "[0;0;1;38m")
    temp$ = StrRemove$(temp$, CHR$(27) + "[0;0;1;39m")
    FOR i% = 0 TO 9
        temp$ = StrRemove$(temp$, CHR$(27) + "[3" + _TOSTR$(i%) + "m")
    NEXT i%
    '--- strip block end (if any) ---
    IF RIGHT$(temp$, 5) = "```" + CHR$(13) + CHR$(10) THEN temp$ = LEFT$(temp$, LEN(temp$) - 5)
    IF RIGHT$(temp$, 4) = "```" + CHR$(10) THEN temp$ = LEFT$(temp$, LEN(temp$) - 4)
    '--- set clean result ---
    StripDiscordANSI$ = temp$
END FUNCTION

FUNCTION UnicodeToUtf8Char$ (unicode&)
    '--- UTF-8 encoding ---
    IF unicode& < 128 THEN
        '--- standard ASCII (0-127) goes as is ---
        UnicodeToUtf8Char$ = CHR$(unicode&)
    ELSE
        '--- encode the Unicode into UTF-8 notation ---
        utf$ = "": uc& = unicode& 'avoid argument side effect
        first% = &B10000000: remain% = 63
        DO
            first% = &B10000000 OR (first% \ 2): remain% = (remain% \ 2)
            conti% = &B10000000 OR (uc& AND &B00111111): uc& = uc& \ 64
            utf$ = CHR$(conti%) + utf$
            IF uc& <= remain% THEN
                first% = (first% OR uc&): uc& = 0
            END IF
        LOOP UNTIL uc& = 0
        UnicodeToUtf8Char$ = CHR$(first%) + utf$
    END IF
END FUNCTION

FUNCTION AnsiTextToUtf8Text$ (text$)
    utf$ = ""
    FOR chi& = 1 TO LEN(text$)
        '--- get ANSI char code ---
        ascii% = ASC(text$, chi&)
        IF ascii% > 127 THEN
            '--- read Unicode from active codepage ---
            unicode& = _MAPUNICODE(ascii%)
            '--- convert and add UTF-8 char ---
            IF unicode& = 0 THEN unicode& = 65533 'replacement character
            utf$ = utf$ + UnicodeToUtf8Char$(unicode&)
        ELSE
            '--- standard ASCII (0-127) goes as is ---
            utf$ = utf$ + CHR$(ascii%)
        END IF
    NEXT chi&
    AnsiTextToUtf8Text$ = utf$
END FUNCTION

