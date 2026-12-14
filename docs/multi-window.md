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
DO
    WHILE _MOUSEINPUT: WEND
    IF _MOUSEBUTTON(1) AND _MOUSESCREEN = tools& THEN PRINT "clicked tools at"; _MOUSEX; _MOUSEY
    _LIMIT 30
LOOP UNTIL _EXIT
SYSTEM
```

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
| `m& = _MOUSESCREEN` | Handle of the window the mouse is over, 0 when it is outside all of them. |
| `e% = _SCREENEXISTS(h&)` | -1 while that window is open, else 0. `_SCREENEXISTS` without a handle keeps its old meaning (the main window has been created). |
| `_UP`, `_DOWN`, `_TOP`, `_BOTTOM` | The position values 1, 2, 3, 4 used by `_NEWSCREEN` and `_SCREENORDER`. |

### Style flags (combine with OR)

| Flag | Value | Effect |
|---|---|---|
| `_BORDERLESS` | 1 | No title bar or frame. |
| `_ALWAYSONTOP` | 2 | Stays above other programs' windows (the desktop may override). |
| `_MOUSEPASS` | 4 | Mouse clicks go through the window to whatever is behind it. Such a window can not be closed with its close box; use `_CLOSESCREEN`. |
| `_SIZEABLE` | 8 | The user can resize the window. The picture is stretched to the window; `_MOUSEX`/`_MOUSEY` stay in image pixels. |
| `_TRANSPARENT` | 16 | Per-pixel transparency: 32-bit images use their alpha channel (`_RGBA32(0,0,0,0)` shows the desktop), 256-colour images make their `_CLEARCOLOR` see-through. Only when the window is created (`_SCREENSTYLE` reports it but can not add or remove it, so the main window can not be transparent). Needs a compositing desktop (Windows 10/11, most Linux desktops); where it is not available the window opens normally and `_SCREENSTYLE(h&)` does not include `_TRANSPARENT`. |

```basic
' a borderless, always-on-top, 80% solid overlay that clicks pass through
ov& = _NEWIMAGE(300, 100, 32)
_DEST ov&: CLS , _RGBA32(0, 0, 0, 0): PRINT "Overlay"
r& = _NEWSCREEN(ov&, , _BORDERLESS OR _ALWAYSONTOP OR _MOUSEPASS OR _TRANSPARENT, 204)
_SETSCREENORDER ov&, 0          ' top layer of this program's windows

DIM order(2) AS LONG            ' or set the whole stack at once
order(0) = tools&: order(1) = _DISPLAY: order(2) = log&
_SCREENORDER order()
```

## How the existing commands behave

* **Screen 0:** `_DEST 0` and `_SOURCE 0` mean the window that is **on top** at the moment the statement runs.
  Programs that draw into a particular window should use its handle instead of 0.
* **Clicking a window** raises it and makes it the top window (even on desktops without a window manager).
* **Keyboard:** `INKEY$`, `_KEYHIT`, `INPUT`, ... read from whichever program window has focus (the top one).
  `_WINDOWHASFOCUS` is true while any of the program's windows has focus.
* **Mouse:** `_MOUSEX` / `_MOUSEY` are in the pixel coordinates of the window the event came from.
  `_MOUSESCREEN` tells you which window that is.
* **`_TITLE`, `_TITLE$`, `_SCREENMOVE` (incl. `_MIDDLE`), `_SCREENX`, `_SCREENY`, `_SCREENHIDE`, `_SCREENSHOW`, `_SCREENHIDE` (function)**
  act on `_DEST`'s window when `_DEST` is shown in an extra window, on the main window when `_DEST` is the
  display page, and otherwise on the top window.
* **`_DISPLAY` / `_AUTODISPLAY`:** extra windows are refreshed together with the main window.
* **Close box:** on any window but the last one, it closes that window and the program carries on
  (use `_SCREENEXISTS(h&)` to notice). On the last window it sets `_EXIT`, exactly as before.
* **The main window** is treated like any other window: the program keeps running as long as one window is open.
* **`_FREEIMAGE`** of an image that is shown in a window closes that window first (error 5 if it is the last one).

Programs that never call `_NEWSCREEN` behave exactly as before.

## Limits in this version

* `SCREEN`, `_FULLSCREEN`, `_RESIZE`, `_ICON`, `_SCREENICON`, `_MOUSEMOVE`, `_MOUSEHIDE`/`_MOUSESHOW` still act on the main window only.
* Extra windows show 32-bit and 256-colour images (the 256-colour palette is applied). Text-mode (`SCREEN 0` style)
  images can not be shown in an extra window yet, and hardware images / `_GL` drawing appear only in the main window.
* Extra windows are not resizable and are the size of their image (scaled by the desktop if it uses HiDPI scaling).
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

## Tests (docs/multi-window/tests)

`mw1.bas` / `mw2.bas` / `mw3.bas` are driven by `harness.py` / `harness2.py` / `harness3.py`, which run the program on a virtual X display (Xvfb),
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
| `_TRANSPARENT` / opacity visual effect | not testable here (no compositor) |
| console-only (`$CONSOLE:ONLY`) program using the keywords compiles; they do nothing / return 0 | pass |
| CUBES3: three windows, snap, same frame in all three (`harness4.py`) | pass |

Not tested yet: a real desktop with a window manager, Windows, macOS.

## What was changed

* `internal/c/libqb/src/glut-emu.cpp`, `libqb/include/glut-emu.h` - the extra windows (GLFW windows sharing the main
  OpenGL context), their input callbacks, Z order, click-to-raise, close-box rules and drawing.
* `internal/c/libqb/src/window-gui.cpp`, `window-console.cpp`, `libqb/include/window.h` - the keywords, the per-window
  versions of `_TITLE`/`_SCREENMOVE`/..., frame conversion for extra windows, console-only stubs.
* `internal/c/libqb.cpp` - `display()` also refreshes the extra windows; `_DEST 0` / `_SOURCE 0` map to the top window;
  `_FREEIMAGE` closes the image's window.
* `internal/c/libqb/src/mouse.cpp` - mouse events remember which window they came from.
* `source/subs_functions/subs_functions.bas`, `syntax_highlighter_list.bas` - keyword registration and IDE colouring.
* `source/qb64pe.bas` - `_SCREENORDER` with a single array argument selects the array form, and the array must be LONG.
* `internal/source/` - regenerated from the new compiler source.
