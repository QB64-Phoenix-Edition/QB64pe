
'
' Removes all the temporary build files (Various .o, .a, and ./internal/temp, among other things)
'
SUB PurgeTemporaryBuildFiles (os AS STRING, mac AS LONG)
    IF os = "WIN" THEN
        SHELL _HIDE "cmd /c " + GetMakeExecutable$ + " OS=win clean"
    ELSEIF os = "LNX" THEN
        IF mac THEN
            SHELL _HIDE GetMakeExecutable$ + " OS=osx clean"
        ELSE
            SHELL _HIDE GetMakeExecutable$ + " OS=lnx clean"
        END IF
    END IF
END SUB

'
' Returns the make executable to use, with path if necessary
'
FUNCTION GetMakeExecutable$ ()
    IF os$ = "WIN" THEN
        GetMakeExecutable$ = GetCompilerPath$ + "mingw32-make.exe"
    ELSE
        GetMakeExecutable$ = "make"
    END IF
END FUNCTION

FUNCTION GetCompilerPath$
    GetCompilerPath$ = _IIF(UseSystemMinGW, "", "internal\c\c_compiler\bin\")
END FUNCTION

FUNCTION MakeNMOutputFilename$ (libfile AS STRING, dynamic AS LONG)
    IF dynamic THEN dyn$ = "_dynamic" ELSE dyn$ = ""

    MakeNMOutputFilename$ = tmpdir$ + "nm_output_" + StrReplace$(StrReplace$(libfile, pathsep$, "."), ":", ".") + dyn$ + ".txt"
END FUNCTION

'
' Writes buildflags.txt, a record of everything that decides how the generated
' C++ is compiled. The object files are named the same whatever they were built
' with, so the Makefile keys them on this: without it, turning SplitObjectFiles
' or OptimizeCppProgram off and on again would reuse an object compiled the
' other way.
'
SUB WriteBuildFlags (makedeps AS STRING, cxxflags AS STRING)
    DIM buf AS LONG

    buf = OpenBuffer&("O", tmpdir$ + "buildflags.txt")
    WriteBufLine buf, "deps:" + makedeps
    WriteBufLine buf, "cxxflags:" + cxxflags
    WriteBufLine buf, "bits:" + _TOSTR$(TARGET_BITS)
    IF SplitObjectFiles THEN
        WriteBufLine buf, "split:y"
    ELSE
        WriteBufLine buf, "split:n"
    END IF
END SUB


'
' QB64-PE.app starts in the folder it is located in, which usually is the qb64pe
' folder. If it was moved elsewhere (Ex. /Applications), then this switches to the
' qb64pe folder recorded in the bundle when it was created.
'
SUB FindMacInstallFolder ()
    DIM AS LONG ff, i
    DIM AS STRING exe, rootFile, root

    IF _DIREXISTS("internal") THEN EXIT SUB

    exe = COMMAND$(0)
    i = _INSTRREV(exe, "/MacOS/")
    IF i = 0 THEN EXIT SUB

    rootFile = LEFT$(exe, i) + "Resources/qb64pe_root.txt"
    IF NOT _FILEEXISTS(rootFile) THEN EXIT SUB

    ff = FREEFILE
    OPEN rootFile FOR INPUT AS #ff
    IF NOT EOF(ff) THEN LINE INPUT #ff, root
    CLOSE #ff

    IF LEN(root) > 0 _ANDALSO _DIREXISTS(root + "/internal") THEN CHDIR root
END SUB

'
' Quotes a string for use as a single argument in a sh command line
'
FUNCTION ShellQuote$ (s AS STRING)
    ShellQuote$ = "'" + StrReplace$(s, "'", "'\''") + "'"
END FUNCTION

'
' Creates a macOS application bundle next to the executable, if enabled.
'
' The executable itself is kept. Not being able to create the bundle is not
' treated as a compilation failure. The QB64-PE icon is used if none is given.
'
SUB CreateMacAppBundle (exe AS STRING, iconFile AS STRING)
    DIM AS STRING app, icon, cmd
    DIM AS LONG result

    lastMacAppExecutable$ = ""

    IF NOT MacAppBundle OR NoExeSaved THEN EXIT SUB

    'These have no window, and an application has no terminal to show the output in
    IF DEPENDENCY(DEPENDENCY_CONSOLE_ONLY) THEN EXIT SUB

    app = exe + ".app"
    icon = _IIF(LEN(iconFile) > 0, iconFile, "source/qb64pe.icns")

    cmd = "/bin/bash ./internal/support/macos/make_app.sh"
    cmd = cmd + " --binary " + ShellQuote$(exe)
    cmd = cmd + " --app " + ShellQuote$(app)
    cmd = cmd + " --icon " + ShellQuote$(icon)
    IF GenerateLicenseFile THEN cmd = cmd + " --license " + ShellQuote$(exe + ".license.txt")

    result = _SHELLHIDE(cmd + " 1>> " + compilelog$ + " 2>&1")

    IF result = 0 THEN
        lastMacAppExecutable$ = app + "/Contents/MacOS/" + MID$(exe, _INSTRREV(exe, "/") + 1)
        IF idemode = 0 AND NOT QuietMode THEN PRINT "Application bundle: "; RemoveDoubleSlashes$(app)
    ELSEIF idemode THEN
        _MESSAGEBOX "QB64-PE", "The program was compiled, but its application bundle could not be created." + _CHR_LF + _CHR_LF + "Check " + _TRIM$(compilelog$) + " for details.", "warning"
    ELSE
        PRINT "WARNING: The application bundle could not be created."
        PRINT "Check " + compilelog$ + " for details."
    END IF
END SUB
