$INCLUDEONCE
$CHECKING:OFF
DIM SHARED AS LONG vwatch_linenumber, vwatch_sublevel, vwatch_goto, vwatch_statement
'set by the compiler when an error is about to be reported
DIM SHARED AS LONG vwatch_errorline, vwatch_errorcode
'set once no IDE is attached; the compiler checks it before calling SUB vwatch
DIM SHARED AS _BYTE vwatch_bypass
DIM SHARED AS STRING vwatch_subname, vwatch_internalsubname, vwatch_callstack
REDIM SHARED vwatch_breakpoints(0) AS _BYTE
REDIM SHARED vwatch_skiplines(0) AS _BYTE
REDIM SHARED vwatch_stack(1000) AS STRING
'next lines are just to avoid "unused variable" warnings:
vwatch_linenumber = 0
vwatch_sublevel = 0
vwatch_goto = 0
vwatch_statement = 0
vwatch_errorline = 0
vwatch_errorcode = 0
vwatch_bypass = 0
vwatch_breakpoints(0) = 0
vwatch_skiplines(0) = 0
vwatch_stack(0) = ""
vwatch_subname = ""
vwatch_internalsubname = ""
vwatch_callstack = ""
$CHECKING:ON

