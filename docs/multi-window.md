# Multiple windows for QB64-PE 4.8.0

This build can open more than one window. Each extra window shows an ordinary QB64 image, so you draw
into it with the normal graphics commands after `_DEST handle&`.

```basic
SCREEN _NEWIMAGE(640, 480, 32)            ' the main window, as always
tools& = _NEWIMAGE(200, 300, 32)
IF _NEWSCREEN(tools&) = 0 THEN PRINT "could not open the window"
_DEST tools&: _TITLE "Tools": _SCREENMOVE 700, 100
CLS , _RGB32(40, 40, 40): PRINT "Tool window"
_DEST _DISPLAY
r& = _EXIT(_DISPLAY): r& = _EXIT(tools&) ' both close boxes now only ask (opt-in)
DO
    WHILE _MOUSEINPUT
        IF _MOUSEBUTTON(1) AND _MOUSEEVENTSCREEN = tools& THEN PRINT "clicked tools at"; _MOUSEX; _MOUSEY
    WEND
    IF _EXIT(tools&) THEN _CLOSESCREEN tools& ' its close box was clicked (0 once it is closed)
    _LIMIT 30
LOOP UNTIL _EXIT(_DISPLAY) ' close box of the main window
SYSTEM
```

In a program with more than one window, use `_EXIT(handle&)` for each window instead of plain `_EXIT` (see "Close boxes" below).

## New keywords

| Keyword | What it does |
|---|---|
| `h& = _NEWSCREEN(image& [, [_TOP \| _BOTTOM] [, [style&] [, opacity%]]])` | Opens a window showing `image&` (32-bit or 256-colour). It goes on top by default. `style&` = style flags (below), `opacity%` = 0-255 (default 255). Arguments can be skipped: `_NEWSCREEN(img&, , _SIZEABLE)`. Returns `image&` on success, so `_DEST h&` / `_SOURCE h&` work directly, or 0 if it fails (bad handle, text-mode image, already in a window). Unknown style bits = error 5. `_NEWSCREEN(_DISPLAY)` reopens the main window after it was closed. |
| `_CLOSESCREEN h&` | Closes that window. The image stays valid until you `_FREEIMAGE` it. Closing the **last** open window is runtime **error 5** (trappable with `ON ERROR`). `0` = the top window. |
| `_SCREENORDER h&, _UP \| _DOWN \| _TOP \| _BOTTOM` | Moves a window one step up or down, or to the top or bottom, **within its layer**. `0` = the top window. |
| `_SCREENORDER handleArray&()` | Sets the whole stack at once. The lowest index is the top window. Entries that are not open windows (0, closed, invalid) are skipped and the rest shift up; an array with no valid handles does nothing. Windows not in the array stay below the listed ones in their current order; a handle listed twice counts at its first position. Layers still apply (the array orders windows that share a layer). The array must be a LONG array (compile error otherwise). |
| `_SETSCREENORDER h&, position%` / `p% = _SETSCREENORDER(h&)` | Layers. Sets / reads a window's layer: **0 = top layer ... 255 = bottom layer**, new windows start at **128**. Windows always stack by layer; clicking a window raises it only within its layer (a higher layer stays above it, the clicked window still gets the keyboard). |
| `_SCREENSTYLE h&, style&` / `s& = _SCREENSTYLE(h&)` | Sets / reads the style flags of an open window (the main window too). Setting replaces all flags; `0` = normal window. |
| `_SCREENOPACITY h&, opacity%` / `o% = _SCREENOPACITY(h&)` | Sets / reads whole-window opacity, 0 (invisible) - 255 (solid). Values outside are clamped. |
| `t& = _SCREENTOP` | Handle of the window on top. The main window's handle is `_DISPLAY`. |
| `m& = _MOUSESCREEN` | Handle of the window the mouse is over **now** (`_DISPLAY` for the main window), 0 when it is outside all of them. |
| `e& = _MOUSEEVENTSCREEN` | Handle of the window that produced the mouse event read by the latest `_MOUSEINPUT` (`_DISPLAY` for the main window). Use it inside a `WHILE _MOUSEINPUT` loop: it always matches the `_MOUSEX`/`_MOUSEY`/`_MOUSEBUTTON` being read. Before any event, and in console programs, it is `_DISPLAY`. |
| `r& = _EXIT(windowHandle&)` | Close-box requests for one window (`_EXIT` with a handle; plain `_EXIT` is unchanged). The **first call** for a window opts it in: from then on its close box (or Alt+F4) no longer closes it and no longer sets plain `_EXIT`, even when it is the last window; `_EXIT(h&)` returns 1 once per click instead (then 0 until the next click) and the program decides, e.g. `_CLOSESCREEN` or `SYSTEM`. Windows that never had `_EXIT(h&)` called keep the normal close-box rules. `_EXIT(_DISPLAY)` is the main window, 0 the top window. A window that is closed (or whose image was freed) returns 0, so it can be checked in a loop without `_SCREENEXISTS`; only a positive handle (never a window) is error 5. A window that is closed and reopened (`_NEWSCREEN(_DISPLAY)`) starts without opt-in. Ctrl+Break is still reported only by plain `_EXIT`. In console-only programs it returns 0. |
| `_SCREENRESIZE image&, width&, height&` | Changes the size of a graphics image **in place**: same handle, palette, colours and font. The top-left part that fits is kept, new pixels are 0. `VIEW`, `WINDOW` and `VIEW PRINT` are reset to the whole image, and `_MEM` blocks from `_MEMIMAGE` become invalid. If the image is shown in an extra window, the window is resized to match (see `_RESIZE(h&)` below). Error 5 for `_DISPLAY`/screen pages, text-mode images or a size below 1; error 258 for an invalid handle. Works on images without a window too. |
| `_RESIZE(h&)`, `_RESIZEWIDTH(h&)`, `_RESIZEHEIGHT(h&)` | With a window handle: `_RESIZE(h&)` is -1 once after the user resized that window (needs `_SIZEABLE`) to a size other than its image's; `_RESIZEWIDTH(h&)` / `_RESIZEHEIGHT(h&)` return the window's current client size. Without a handle, or with `_DISPLAY`, they keep their old meaning (the main window). A handle that is not an open window = error 5. |
| `_SCREENICON [h&]` / `m% = _SCREENICON[(h&)]` | `_SCREENICON` (with or without a handle) is the existing keyword, now with an optional window handle. **Without a handle** the statement minimizes the whole program: every open, visible window that is not already minimized, as **one group**; restoring any window of that group (for example from the taskbar) restores the rest of the group too. Windows the user minimized on his own are not part of the group and stay minimized. **With a handle** it minimizes just that window (no group). Minimizing and restoring done by the user is always per window. The function without a handle is -1 while every open, visible window is minimized; with a handle -1 while that window is minimized (0 for a closed window). Statement on a closed window, or a positive handle = error 5. |
| `e% = _SCREENEXISTS(h&)` | -1 while that window is open, else 0. `_SCREENEXISTS` without a handle keeps its old meaning (the main window has been created). |
| `_UP`, `_DOWN`, `_TOP`, `_BOTTOM` | The position values 1, 2, 3, 4 used by `_NEWSCREEN` and `_SCREENORDER`. |

### Style flags (combine with OR)

| Flag | Value | Effect |
|---|---|---|
| `_BORDERLESS` | 1 | No title bar or frame. |
| `_ALWAYSONTOP` | 2 | Stays above other programs' windows (the desktop may override). |
| `_MOUSEPASS` | 4 | Mouse clicks go through the window to whatever is behind it. Such a window can not be closed with its close box; use `_CLOSESCREEN`. |
| `_SIZEABLE` | 8 | The user can resize the window. The picture is stretched to the window; `_MOUSEX`/`_MOUSEY` stay in image pixels. To draw at the new size instead, answer `_RESIZE(h&)` with `_SCREENRESIZE h&, _RESIZEWIDTH(h&), _RESIZEHEIGHT(h&)` (example below). |
| `_TRANSPARENT` | 16 | Per-pixel transparency: 32-bit images use their alpha channel (`_RGBA32(0,0,0,0)` shows the desktop), 256-colour images make their `_CLEARCOLOR` see-through. Only when the window is created (`_SCREENSTYLE` reports it but can not add or remove it, so the main window can not be transparent). Needs a compositing desktop (Windows 10/11, most Linux desktops); where it is not available the window opens normally and `_SCREENSTYLE(h&)` does not include `_TRANSPARENT`. |

```basic
' a borderless, always-on-top, 80% solid overlay that clicks pass through
ov& = _NEWIMAGE(300, 100, 32)
_DEST ov&: CLS , _RGBA32(0, 0, 0, 0): PRINT "Overlay"
r& = _NEWSCREEN(ov&, , _BORDERLESS OR _ALWAYSONTOP OR _MOUSEPASS OR _TRANSPARENT, 204)
_SETSCREENORDER ov&, 0          ' top layer of this program's windows

DIM order(2) AS LONG            ' or set the whole stack at once
order(0) = tools&: order(1) = _DISPLAY: order(2) = logWin&
_SCREENORDER order()
```

```basic
' a resizable window that redraws at its new size instead of stretching
pic& = _NEWIMAGE(320, 240, 32)
win& = _NEWSCREEN(pic&, , _SIZEABLE)
r& = _EXIT(win&) + _EXIT(_DISPLAY) ' opt both close boxes in
DO
    IF _RESIZE(win&) THEN _SCREENRESIZE win&, _RESIZEWIDTH(win&), _RESIZEHEIGHT(win&)
    _DEST win&: CLS: PRINT "Size:"; _WIDTH(win&); "x"; _HEIGHT(win&)
    _DEST _DISPLAY
    _LIMIT 30
LOOP UNTIL _EXIT(win&) OR _EXIT(_DISPLAY) ' either close box
```

While the user is still dragging, `_SCREENRESIZE` leaves the window alone if it has been resized again since the
program last checked `_RESIZE(h&)`; the next `_RESIZE(h&)` reports the newer size. A window resized to exactly its
image's size (for example by `_SCREENRESIZE` itself) does not count as a `_RESIZE` event.

## How the existing commands behave

* **Screen 0:** `_DEST 0` and `_SOURCE 0` mean the window that is **on top** at the moment the statement runs.
  Programs that draw into a particular window should use its handle instead of 0.
* **Clicking a window** raises it and makes it the top window (even on desktops without a window manager).
* **Keyboard:** `INKEY$`, `_KEYHIT`, `INPUT`, ... read from whichever program window has focus (the top one).
  `_WINDOWHASFOCUS` is true while any of the program's windows has focus.
* **Mouse:** all windows feed one event queue, so one `WHILE _MOUSEINPUT: WEND` loop reads them all.
  `_MOUSEX` / `_MOUSEY` are in the pixel coordinates of the window the event came from (image pixels for an
  extra window, even when it is stretched); `_MOUSEEVENTSCREEN` tells you which window that is.
  `_MOUSESCREEN` is the window under the pointer *now*, which can differ from the event being read while the
  queue still holds older events from another window.
  `_MOUSEBUTTON` and `_MOUSEWHEEL` work in every window. `_MOUSEMOVEMENTX` / `_MOUSEMOVEMENTY` start again at 0
  when the pointer moves into another window (each window has its own coordinates), so there is no jump.
  Clicking an extra window raises it within its layer; `_MOUSEPASS` windows get no mouse events at all.
* **`_TITLE`, `_TITLE$`, `_SCREENMOVE` (incl. `_MIDDLE`), `_SCREENX`, `_SCREENY`, `_SCREENHIDE`, `_SCREENSHOW`, `_SCREENHIDE` (function)**
  act on `_DEST`'s window when `_DEST` is shown in an extra window, on the main window when `_DEST` is the
  display page, and otherwise on the top window.
  `_SCREENMOVE _MIDDLE` on an extra window works like it does for the main window: it centers the whole window
  (title bar and borders included) in the work area (without taskbars and panels) of the monitor the window is
  on. On X11 it waits, at most 500 ms, until the window manager has applied a pending `_SCREENRESIZE` and
  reported the frame of a new window; a `_SCREENMOVE x, y` given meanwhile wins.
* **`_DISPLAY` / `_AUTODISPLAY`:** extra windows are refreshed together with the main window.
* **`_MOUSEMOVE x, y`** moves the pointer into `_DEST`'s window when `_DEST` is shown in an extra window, with `x, y`
  in that window's image pixels (also when the window is stretched); otherwise into the main window as before.
  Outside the image = error 5. It also works while another of the program's windows has the focus (the platform's
  own pointer call is used then); while the whole program is in the background it does nothing, as before.
* **`_ICON`** is program-wide: it sets the icon of every window, and windows opened later get the same icon.
* **`_MOUSEHIDE`, `_MOUSESHOW [style$]`, `_MOUSECURSOR`** are program-wide: the pointer is hidden, shown or given
  its shape in every window, and windows opened later start with the current setting. `_MOUSEHIDE 2` (pointer
  captured for relative movement) can capture only one window, so it applies to the main window only.
* **Close box (window not opted in with `_EXIT(h&)`):** on any window but the last one, it closes that window
  and the program carries on (use `_SCREENEXISTS(h&)` to notice). On the last window it sets `_EXIT`, exactly as
  before (or ends the program if it never calls `_EXIT`).
* **Close box (window opted in with `_EXIT(h&)`):** nothing closes; `_EXIT(h&)` returns 1 and the program
  decides. This also holds for the last open window, and plain `_EXIT` is not set.
* **The main window** is treated like any other window: the program keeps running as long as one window is open.
* **`_FREEIMAGE`** of an image that is shown in a window closes that window first (error 5 if it is the last one).

Programs that never call `_NEWSCREEN` (or `_EXIT` with a handle) behave exactly as before.

### Close boxes: use `_EXIT(handle&)`, not plain `_EXIT`, with more than one window

Plain `_EXIT` only reports the close box of the **last** open window. Closing any other window, the main window
included, just closes it without telling the program; with plain `_EXIT` a program cannot ask "save first?",
cannot keep a window open, and cannot tell which window the user meant. So in a program that opens extra
windows:

* call `_EXIT(h&)` once for each window right after opening it (the first call opts the window in; a
  close-box click before that call still closes the window, the same gap plain `_EXIT` has), including
  `_EXIT(_DISPLAY)` for the main window;
* check `_EXIT(h&)` in the main loop and close windows yourself with `_CLOSESCREEN` (or end with `SYSTEM`);
* don't use plain `_EXIT` for the close boxes. (It still reports Ctrl+Break, bit 2, if you need that.)

## Limits in this version

* `SCREEN`, `_FULLSCREEN`, the `_RESIZE` statement (`_RESIZE ON`/`OFF`) and `_MOUSEHIDE 2` still act on the
  main window only. (Extra windows use `_NEWSCREEN`/`_SCREENRESIZE`, the `_SIZEABLE` style and `_RESIZE(h&)` instead.)
* Extra windows show 32-bit and 256-colour images (the 256-colour palette is applied). Text-mode (`SCREEN 0` style)
  images can not be shown in an extra window yet, and hardware images / `_GL` drawing appear only in the main window.
* Extra windows open at the size of their image (scaled by the desktop if it uses HiDPI scaling). With `_SIZEABLE`
  the user can resize them; the picture is stretched until the program answers with `_SCREENRESIZE`.
* `_RESIZEWIDTH(h&)` / `_RESIZEHEIGHT(h&)` are in the desktop's window units. On macOS Retina screens these are
  points, not pixels, so the image matches the window's size in points.
* Opacity and `_TRANSPARENT` only show on a compositing desktop; elsewhere the values are stored and read back but the window looks solid.
* macOS: keeping a lower layer under a higher one after a click is limited (macOS has no "raise without focus" here).
* Window stacking (`_SCREENORDER`) uses the native "raise" call on Linux/X11 and Windows. On macOS it falls back to
  focusing the windows in order. Desktops may refuse to put a program's window in front of *other* programs
  (focus-stealing prevention); ordering among the program's own windows is not affected.
* Linux: QB64-PE always runs as an X11 program (also on Wayland desktops, through XWayland).

## Example

`multi-window/examples/CUBES3.BAS` - one software-rendered rotating cube blitted into three windows (the main window and two
`_NEWSCREEN` windows), side by side and staggered. Drag any window and the other two snap along
(S = snap on/off, R = re-arrange, Space = pause, Esc = quit). Tested by `multi-window/tests/harness4.py`.

`multi-window/examples/ORBIT.BAS` - "Image Sample Orbitor": pick a folder of pictures, then three 512x384 windows
(the opaque main window, and two borderless windows at opacity 150 and 200) orbit the desktop centre once every
10 seconds, each showing a picture at its own aspect ratio. With more than 5 pictures they change every 7 seconds.

`multi-window/examples/VIEWER.BAS` - a picture viewer: a keyboard/mouse file tree in the main window and the
picture in a `_NEWSCREEN` window that is 5/8 of the desktop height, its width following the picture's aspect ratio.
When a picture needs a different size it makes a new view image and window and frees the old one.

`_SCREENX` / `_SCREENY` of an extra window return its last known position without waiting for the window thread,
and `_SCREENMOVE` of an extra window does not wait either, so a program keeps running while Windows is dragging a window.

## Also fixed

* `_TITLE$` returns the title of `_DEST`'s window when that is an extra window.
* `_SCREENMOVE _MIDDLE` of an extra window: it centered the inside of the window (so a window with a title bar
  sat too high), always on the primary monitor, and on X11 could center the old size right after `_SCREENRESIZE`.
  It now uses the same rules as the main window's `_MIDDLE` (fixed upstream in #845).
* Clicking from one program window into another no longer releases a held mouse button: moving the focus between
  two program windows briefly leaves none of them focused, which looked like the program losing the focus (that
  releases held buttons). A focus loss now counts only if no program window has the focus after the event batch.
  Before this, a drag that started with the click that raised a window stopped after the first event.

## Tests (docs/multi-window/tests)

`mw1.bas` / `mw2.bas` / `mw3.bas` / `mw5.bas` ... `mw9.bas` are driven by `harness.py` / `harness2.py` / `harness3.py` / `harness5.py` ... `harness9.py`, which run the program on a virtual X display (Xvfb),
take screenshots, and send real mouse clicks, key presses and close-box messages:

| Checked | Result on Linux (Xvfb) |
|---|---|
| windows open and show their images (32-bit and 256-colour) | pass |
| `_SCREENORDER _TOP / _BOTTOM` changes what is visible | pass |
| `_DEST 0` draws into the top window | pass |
| clicking a window raises it, `_SCREENTOP` follows | pass |
| `_MOUSESCREEN`, `_MOUSEX`/`_MOUSEY` inside an extra window | pass |
| keyboard input from an extra window | pass |
| `_CLOSESCREEN`, closing the main window, reopening it with `_NEWSCREEN(_DISPLAY)` | pass |
| `_CLOSESCREEN` / `_FREEIMAGE` on the last window gives error 5 | pass |
| close box on a non-last window closes it; on the last window sets `_EXIT` | pass |
| `_TITLE`/`_TITLE$`, `_SCREENMOVE`, `_SCREENX/Y`, `_SCREENHIDE/SHOW` per window | pass |
| single-window program: mouse, keyboard unchanged | pass |
| `_SCREENORDER array()`: order, skipped zeros, all-zero array does nothing | pass |
| `_SCREENORDER` with a SINGLE array: compile error "Expected LONG array name" | pass |
| layers: default 128, `_SETSCREENORDER` moves a window above/below, read back | pass |
| clicking a window in a lower layer: higher layer stays on top, keyboard goes to the clicked window | pass |
| `_SCREENSTYLE` / `_SCREENOPACITY` set and read back (extra and main window) | pass |
| `_NEWSCREEN` with style + opacity, skipped arguments, bad style = error 5 | pass |
| `_SIZEABLE`: window resized to 2x stretches the picture, mouse in image pixels | pass |
| `_SCREENRESIZE`: new size, old pixels kept, new area 0, window follows, `_MEMIMAGE` invalidated (`mw5.bas` / `harness5.py`) | pass |
| `_SCREENRESIZE` errors (`_DISPLAY`, text image, size 0) and use on an image without a window | pass |
| user resize: `_RESIZE(h&)` once, `_RESIZEWIDTH/HEIGHT(h&)`, no event for the program's own resize | pass |
| `_RESIZE(_DISPLAY)` = `_RESIZE`; non-window handle = error 5 | pass |
| `_MOUSEEVENTSCREEN` for main-window and extra-window events | pass |
| `_MOUSEMOVEMENTX/Y`: no jump when the pointer crosses into another window | pass (fails without the fix) |
| drag in a window right after clicking it from another program window keeps the button held | pass (fails without the fix) |
| `_EXIT(h&)`: opted-in close box sets it (once) and keeps the window; others close normally (`mw6.bas` / `harness6.py`) | pass |
| `_EXIT(h&)` on the main window (`_DISPLAY`) and on the last open window: no plain `_EXIT`, program keeps running | pass |
| `_EXIT(h&)`: reopened main window starts without opt-in; closed / freed windows and a closed main window return 0 without error; positive handle = error 5 | pass |
| plain `_EXIT` unchanged: the close box of a last window that is not opted in sets it | pass |
| single-window program using only `_EXIT(_DISPLAY)` is not ended by its close box | pass |
| `_SCREENMOVE _MIDDLE` under a window manager (`fakewm.c`: title bar, top panel, delayed resizes; `mw7.bas` / `harness7.py`): main window; extra window right after `_NEWSCREEN` and right after `_SCREENRESIZE`; an explicit move wins | pass (2 fail without the fix) |
| `_SCREENICON` under a window manager (`mw8.bas` / `harness8.py`): group minimize; a taskbar restore of one window restores the group; `_SCREENICON h&` and user minimize/restore stay per window; a user-minimized window stays out of the group; functions; errors | pass |
| `_ICON` on every window, inherited by windows opened later; `_MOUSEHIDE` / `_MOUSESHOW "CROSSHAIR"` / plain `_MOUSESHOW` / `_MOUSECURSOR` give the same pointer in every window, also in windows opened later (pointer image read back with XFixes) | pass |
| `_MOUSEMOVE` (`mw9.bas` / `harness9.py`): into a stretched extra window (image pixels) while the main window has the focus, into the focused window, into the main window while an extra window has the focus; nothing while another program has the focus; `_DEST` not in a window = main window; errors; warps are not reported as movement | pass |
| `_TRANSPARENT` / opacity visual effect | not testable here (no compositor) |
| console-only (`$CONSOLE:ONLY`) program using the keywords compiles; they do nothing / return 0 (`_SCREENRESIZE` still resizes the image) | pass |
| CUBES3: three windows, snap, same frame in all three (`harness4.py`) | pass |

Not tested yet: a real desktop with a window manager, Windows, macOS.

## What was changed

* `internal/c/libqb/src/glut-emu.cpp`, `libqb/include/glut-emu.h` - the extra windows (GLFW windows sharing the main
  OpenGL context), their input callbacks, Z order, click-to-raise, close-box rules and drawing.
* `internal/c/libqb/src/window-gui.cpp`, `window-console.cpp`, `libqb/include/window.h` - the keywords, the per-window
  versions of `_TITLE`/`_SCREENMOVE`/..., frame conversion for extra windows, console-only stubs.
* `internal/c/libqb.cpp` - `display()` also refreshes the extra windows; `_DEST 0` / `_SOURCE 0` map to the top window;
  `_FREEIMAGE` closes the image's window; `image_resize_in_place()` for `_SCREENRESIZE`.
* `internal/c/libqb/src/mouse.cpp` - mouse events remember which window they came from (`_MOUSEEVENTSCREEN`), and
  movement restarts when that window changes.
* `source/subs_functions/subs_functions.bas`, `syntax_highlighter_list.bas` - keyword registration and IDE colouring.
* `source/qb64pe.bas` - `_SCREENORDER` with a single array argument selects the array form, and the array must be LONG.
* `internal/source/` is **not** part of this branch: it is regenerated automatically after a merge to main. To
  try the new keywords from a checkout of this branch, build as usual (`./setup_lnx.sh`, `setup_win.cmd`,
  `setup_osx.command`), then rebuild the compiler from its BASIC source once:
  `./qb64pe -x source/qb64pe.bas -o qb64pe` (on Windows `qb64pe -x source\qb64pe.bas -o qb64pe_new.exe`, then
  replace `qb64pe.exe` with it, since a running EXE can't overwrite itself).
