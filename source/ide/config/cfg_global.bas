DIM SHARED AS LONG IDEAutoLayout, IDEAutoLayoutKwStyle, IDEAutoIndent, IDEAutoIndentSize, IDEIndentSubs
DIM SHARED AS LONG DEFAutoLayout, DEFAutoIndent 'for restoring after '$FORMAT:OFF
DIM SHARED IDECommentColor AS _UNSIGNED LONG, IDEMetaCommandColor AS _UNSIGNED LONG
DIM SHARED IDEQuoteColor AS _UNSIGNED LONG, IDETextColor AS _UNSIGNED LONG
DIM SHARED IDEBackgroundColor AS _UNSIGNED LONG, IDEChromaColor AS _UNSIGNED LONG
DIM SHARED IDEBackgroundColor2 AS _UNSIGNED LONG, IDEBracketHighlightColor AS _UNSIGNED LONG
DIM SHARED IDEKeywordColor AS _UNSIGNED LONG, IDENumbersColor AS _UNSIGNED LONG
DIM SHARED IDEErrorColor AS _UNSIGNED LONG
DIM SHARED BracketHighlight AS _BYTE, MultiHighlight AS _BYTE, KeywordHighlight AS _BYTE
DIM SHARED IDEAutoPosition AS _BYTE, IDETopPosition AS INTEGER, IDELeftPosition AS INTEGER
DIM SHARED IDEBypassAutoPosition AS _BYTE, IDESortSubs AS _BYTE, IDESubsLength AS _BYTE
DIM SHARED IDENormalCursorStart AS LONG, IDENormalCursorEnd AS LONG
DIM SHARED IDEUseFont8 AS _BYTE, IDECustomFont AS _BYTE
DIM SHARED IDECustomFontFile$, IDECustomFontHeight AS _BYTE, IDECustomFontHandle AS LONG
DIM SHARED MouseButtonSwapped AS _BYTE
DIM SHARED PasteCursorAtEnd AS _BYTE
DIM SHARED InlineHints AS _BYTE
DIM SHARED DefaultExeSaveFolder$, SaveExeWithSource AS LONG, EnableQuickNav AS _BYTE
DIM SHARED IDEShowErrorsImmediately AS _BYTE
DIM SHARED ShowLineNumbers AS _BYTE, ShowLineNumbersSeparator AS _BYTE, ShowLineNumbersUseBG AS _BYTE
DIM SHARED IgnoreWarnings AS _BYTE, QB64VersionPrinted AS _BYTE
DIM SHARED DisableSyntaxHighlighter AS _BYTE, ExeToSourceFolderFirstTimeMsg AS _BYTE
DIM SHARED WhiteListQB64FirstTimeMsg AS _BYTE
DIM SHARED WatchListToConsole AS _BYTE
DIM SHARED windowSettingsSection$, colorSettingsSection$, customDictionarySection$
DIM SHARED mouseSettingsSection$, generalSettingsSection$, displaySettingsSection$, loggingSettingsSection$
DIM SHARED colorSchemesSection$, debugSettingsSection$, compilerSettingsSection$, vwatchPanelSection$
DIM SHARED CurrentVersionFile$, ValidInstall AS _BYTE
DIM SHARED ConfigFolder$, askToCopyOther AS _BYTE
DIM SHARED ConfigFile$, DebugFile$, AutosaveFile$, RecentFile$, SearchedFile$, BookmarksFile$, UndoFile$
DIM SHARED idebaseTcpPort AS LONG, AutoAddDebugCommand AS _BYTE
DIM SHARED wikiBaseAddress$, DefaultTerminal$
DIM SHARED GenerateLicenseFile AS LONG
DIM SHARED MaxParallelProcesses AS LONG
DIM SHARED ExtraCppFlags$, ExtraLinkerFlags$
DIM SHARED StripDebugSymbols AS LONG
DIM SHARED OptimizeCppProgram AS LONG
DIM SHARED SplitObjectFiles AS LONG
DIM SHARED MacAppBundle AS LONG
DIM SHARED WriteCppImmediately AS LONG
DIM SHARED IncludeDebugInfo AS LONG
DIM SHARED AbsoluteDebugPaths AS LONG
DIM SHARED UseSystemMinGW AS LONG
DIM SHARED UseGuiDialogs AS _BYTE
DIM SHARED LoggingEnabled AS _BYTE, LogToConsole AS _BYTE
DIM SHARED LogMinLevel$, LogScopes$, LogHandlers$, LogFileName$

'===== Define and check settings location =====================================
CurrentVersionFile$ = "internal" + pathsep$ + "current.txt" 'helper file to identify "New over Old" installs
ConfigFolder$ = "settings" 'relative config location inside the qb64pe main folder
ConfigFile$ = ConfigFolder$ + pathsep$ + "config.ini" 'main configuration (global with instance sections)
DebugFile$ = ConfigFolder$ + pathsep$ + "debug.ini" 'debug mode data (global with instance sections)
BookmarksFile$ = ConfigFolder$ + pathsep$ + "bookmarks.bin" 'set bokmarks (globally tied to source files)
RecentFile$ = ConfigFolder$ + pathsep$ + "recent.bin" 'recent file list (globally shared)
SearchedFile$ = ConfigFolder$ + pathsep$ + "searched.bin" 'search history (globally shared)
AutosaveFile$ = ConfigFolder$ + pathsep$ + "autosave" + tempfolderindexstr$ + ".bin" 'autosave flag (per instance)
UndoFile$ = ConfigFolder$ + pathsep$ + "undo3" + tempfolderindexstr$ + ".bin" 'undo storage (per instance) (3rd file generation = compressed)
'---
ValidInstall = _TRUE 'generally we assume a correctly installed version (new folder = no file is there)
IF NOT _FILEEXISTS(CurrentVersionFile$) THEN
    'Create file with current version info, so on later runs we can
    'check if it's still the same version and consider it valid.
    _WRITEFILE CurrentVersionFile$, Version$
ELSE
    'If file already exists but it's content doesn't match the current
    'version, then the user installed a new release over the old one.
    IF _READFILE$(CurrentVersionFile$) <> Version$ THEN ValidInstall = _FALSE
END IF
'---
askToCopyOther = _FALSE 'shall we ask the user to copy settings from another QB64-PE installation
IF NOT _DIREXISTS(ConfigFolder$) THEN
    'create folder and set ask flag
    MKDIR ConfigFolder$
    askToCopyOther = _TRUE
ELSE
    'delete old (1st/2nd gen. = uncompressed) undo file of this instance (if any)
    IF _FILEEXISTS(ConfigFolder$ + pathsep$ + "undo" + tempfolderindexstr$ + ".bin") THEN
        KILL ConfigFolder$ + pathsep$ + "undo" + tempfolderindexstr$ + ".bin"
    END IF
END IF

'===== Define sections and standard behavior ==================================
'--- config.ini
windowSettingsSection$ = "IDE WINDOW" + STR$(tempfolderindex)
colorSettingsSection$ = "IDE COLOR SETTINGS" + STR$(tempfolderindex)
colorSchemesSection$ = "IDE COLOR SCHEMES"
customDictionarySection$ = "CUSTOM DICTIONARIES"
mouseSettingsSection$ = "MOUSE SETTINGS"
generalSettingsSection$ = "GENERAL SETTINGS"
displaySettingsSection$ = "IDE DISPLAY SETTINGS"
debugSettingsSection$ = "DEBUG SETTINGS"
compilerSettingsSection$ = "COMPILER SETTINGS"
loggingSettingsSection$ = "LOGGING SETTINGS"
'--- debug.ini
vwatchPanelSection$ = "VWATCH PANEL" + STR$(tempfolderindex)
'--- behavior
IniSetAddQuotes _FALSE
IniSetForceReload _TRUE
IniSetAllowBasicComments _TRUE
IniSetAutoCommit _TRUE

