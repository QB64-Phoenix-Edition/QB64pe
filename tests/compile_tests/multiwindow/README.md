Multiple windows
================

These tests cover the multi-window keywords (`_NEWSCREEN`, `_FREESCREEN`,
`_SCREENORDER`, ...) and the screen handle argument of the existing keywords, as
far as a program can check them by itself: return values, state and errors.

Each program counts its checks and prints only the ones that fail, so the
expected output is a single line. The count is part of it, so a check that is
skipped by an error also fails the test. When you add a check, update the count
in the `.output` file and in the `$IF WINDOWS OR MACOSX` block.

The macOS and Windows runners can not create windows, so there the window tests
are only compiled; `console_only` and the two compile error tests run everywhere.
Real mouse and keyboard input, focus and close boxes are not covered here.
