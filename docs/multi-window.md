# Multiple windows for QB64-PE

This build can open more than one window. Every window is a **screen** with a handle of its own, and each
screen shows an ordinary QB64 image, so you draw into it with the normal graphics commands.

```basic
SCREEN _NEWIMAGE(640, 480, 32)              ' the main window, as always: screen 0
toolsImg& = _NEWIMAGE(200, 300, 32)
tools& = _NEWSCREEN(toolsImg&)              ' a second window showing toolsImg&
IF tools& = 0 THEN PRINT "could not open the window"
_DEST tools&: _TITLE "Tools": _SCREENMOVE 700, 100
CLS , _RGB32(40, 40, 40): PRINT "Tool window" ' draws into toolsImg&
_DEST 0
r& = _EXIT(tools&)                          ' the tool window's close box now only asks (opt-in)
DO
    WHILE _MOUSEINPUT
        IF _MOUSEBUTTON(1) AND _MOUSEEVENTSCREEN = tools& THEN PRINT "clicked tools at"; _MOUSEX; _MOUSEY
    WEND
    IF _EXIT(tools&) THEN _CLOSESCREEN tools& ' its close box was clicked (0 once it is closed)
    _LIMIT 30
LOOP UNTIL _EXIT                            ' close box of the main window (as with one window)
SYSTEM
```

The main window's close box works exactly as in a program with one window (plain `_EXIT`, which is the same as
`_EXIT(0)`). Extra windows report their close boxes through `_EXIT(screenHandle&)` (see "Close boxes" below).

## Screen handles

* **0 is the main window.** It shows the display page, as it always has (`_DEST 0` / `_SOURCE 0` = page 0).
* **Extra screens** (`_NEWSCREEN`) get odd negative numbers from **-16777217** down: -16777217, -16777219, ...
  They are below every image handle (software and hardware images), so they never mix with image handles.
  A screen handle is never reused, so a stale handle never names a newer window.
* **Keep screen handles in a LONG** (or `_INTEGER64`, DOUBLE). A SINGLE can not hold them exactly; it turns
  them into an even number, which is never a screen, so such a value gives error 5 instead of naming another
  window.
* **`_DEST scr&`, `_SOURCE scr&`, `_WIDTH(scr&)`, `_HEIGHT(scr&)`** accept a screen handle and act on the image
  that screen shows now. The `_DEST` and `_SOURCE` functions always report the **image** handle. Other image
  commands (`_PUTIMAGE`, `_COPYIMAGE`, ...) take image handles: use `_SCREENSURFACE(scr&)` to get it.
* **An image a screen shows can not be freed** (`_FREEIMAGE` = error 5, as for the main window's image). Close the
  screen with `_CLOSESCREEN`, or show another image with `_SCREENSURFACE`, then free it.
* The screen keywords below take screen handles only: an image handle (also `_DISPLAY`) or any other number that
  is not a screen handle is error 5.
* Single-window programs, and every existing use of image handles, are unchanged.

## New keywords

| Keyword | What it does |
|---|---|
| `scr& = _NEWSCREEN(image& [, [_TOP \| _BOTTOM] [, [style&] [, opacity%]]])` | Opens a window showing `image&` (32-bit or 256-colour). It goes on top by default. `style&` = style flags (below), `opacity%` = 0-255 (default 255). Arguments can be skipped: `_NEWSCREEN(img&, , _SIZEABLE)`. Returns the new **screen handle**, or 0 if no window was opened (text-mode image, image already shown by a screen). Not an image handle (a positive number, a screen handle, `_DISPLAY`) or unknown style bits = error 5; an invalid image = error 258. |
| `_SCREENSURFACE scr&, image&` / `img& = _SCREENSURFACE(scr&)` | Sets / reads the image a screen shows. The window takes the new image's size (unless the user is resizing it right now) and keeps its position, style and close-box opt-in; the old image is not changed or freed. `_SCREENSURFACE 0, image&` is the same as `SCREEN image&`; `_SCREENSURFACE(0)` = `_DISPLAY`. Error 5 for a text-mode image, the main window's image, an image another screen shows, or a closed screen. |
| `_KEYSOURCE scr&` / `_KEYSOURCE _FOLLOWFOCUS` / `s& = _KEYSOURCE` | Chooses which screen keyboard input without a handle (`INKEY$`, `_KEYHIT`, `_KEYDOWN`, `INPUT`, `LINE INPUT`, `INPUT$`, `SLEEP`, `INP(&H60)`) comes from. **Default: the main window (0).** Every screen has its own keyboard buffers and held keys: keys typed into a window always go to that window's buffers and wait there, so switching never loses keys. `_FOLLOWFOCUS` reads the buffers of whichever window has the focus at the moment of reading; the program can not tell which window a key came from that way (the focus can change between typing and reading), so use it only when that does not matter, and use `_KEYHIT(scr&)` when it does. Closing the key-source screen gives the keyboard back to 0. The function returns the screen handle, 0 or `_FOLLOWFOCUS`. A closed screen or a number that is not a screen handle = error 5. |
| `_FOLLOWFOCUS` | The value 1 for `_KEYSOURCE` (positive, so never a screen handle). |
| `k& = _KEYHIT(scr&)` | `_KEYHIT` with a screen handle: the next key of that screen, whatever the key source (0 when none waits). Without a handle it reads the key source, as before. As in every QB64-PE program, `_KEYHIT` and `INKEY$` have separate buffers. A closed screen or a number that is not a screen handle = error 5. |
| `d& = _KEYDOWN(code&, scr&)` | `_KEYDOWN` with a screen handle: -1 while the key is held in that screen. Without a handle it checks the key source, as before. Same errors as `_KEYHIT(scr&)`. |
| `f& = _WINDOWHASFOCUS(scr&)` | `_WINDOWHASFOCUS` with a screen handle: -1 while that window has the focus (0 for a closed screen). Without a handle it is -1 while any of the program's windows has the focus. A number that is not a screen handle = error 5. |
| `_CLOSESCREEN scr&` | Closes that window. Its image stays valid (and can now be freed with `_FREEIMAGE`). Closing the **last** open window is runtime **error 5** (trappable with `ON ERROR`). `_CLOSESCREEN 0` closes the main window; `SCREEN` opens it again. |
| `_SCREENORDER scr&, _UP \| _DOWN \| _TOP \| _BOTTOM` | Moves a window one step up or down, or to the top or bottom, **within its layer**. |
| `_SCREENORDER handleArray&()` | Sets the whole stack at once. The lowest index is the top window; 0 is the main window. Entries that are not open screens are skipped and the rest shift up; a screen listed twice counts at its first position. Windows not in the array stay below the listed ones in their current order. Layers still apply (the array orders windows that share a layer). The array must be a LONG array (compile error otherwise). |
| `_SETSCREENORDER scr&, layer%` / `l% = _SETSCREENORDER(scr&)` | Layers. Sets / reads a window's layer: **0 = top layer ... 255 = bottom layer**, new windows start at **128**. Windows always stack by layer; clicking a window raises it only within its layer (a higher layer stays above it, the clicked window still gets the focus). |
| `_SCREENSTYLE scr&, style&` / `s& = _SCREENSTYLE(scr&)` | Sets / reads the style flags of an open window (the main window too). Setting replaces all flags; `0` = normal window. |
| `_SCREENOPACITY scr&, opacity%` / `o% = _SCREENOPACITY(scr&)` | Sets / reads whole-window opacity, 0 (invisible) - 255 (solid). Values outside are clamped. |
| `t& = _SCREENTOP` | Screen handle of the window on top (0 = the main window). |
| `m& = _MOUSESCREEN` | Screen handle of the window the mouse is over **now** (0 = the main window), **1** when it is outside all of them (1 is never a screen handle). |
| `e& = _MOUSEEVENTSCREEN` | Screen handle of the window that produced the mouse event read by the latest `_MOUSEINPUT` (0 = the main window). Use it inside a `WHILE _MOUSEINPUT` loop: it always matches the `_MOUSEX`/`_MOUSEY`/`_MOUSEBUTTON` being read. Before any event, and in console programs, it is 0. |
| `r& = _EXIT(scr&)` | Close-box requests for one window (`_EXIT` with a handle; plain `_EXIT` is unchanged). **`_EXIT(0)` is plain `_EXIT`**: the main window's close box works as in a program with one window. For an extra window the **first call** opts it in: from then on its close box (or Alt+F4) no longer closes it and no longer sets plain `_EXIT`, even when it is the last window; `_EXIT(scr&)` returns 1 once per click instead (then 0 until the next click) and the program decides, e.g. `_CLOSESCREEN` or `SYSTEM`. Windows that never had `_EXIT(scr&)` called keep the normal close-box rules. A closed screen returns 0, so it can be checked in a loop without `_SCREENEXISTS`; a number that is not a screen handle is error 5. |
| `_RESIZE(scr&)`, `_RESIZEWIDTH(scr&)`, `_RESIZEHEIGHT(scr&)` | With a screen handle: `_RESIZE(scr&)` is -1 once after the user resized that window (needs `_SIZEABLE`) to a size other than its image's; `_RESIZEWIDTH(scr&)` / `_RESIZEHEIGHT(scr&)` return the window's current client size. Without a handle, or with 0, they keep their old meaning (the main window). A handle that is not an open screen = error 5. |
| `_SCREENICON [scr&]` / `m% = _SCREENICON[(scr&)]` | `_SCREENICON` (with or without a handle) is the existing keyword, now with an optional screen handle. **Without a handle** the statement minimizes the whole program: every open, visible window that is not already minimized, as **one group**; restoring any window of that group (for example from the taskbar) restores the rest of the group too. Windows the user minimized on his own are not part of the group and stay minimized. **With a handle** it minimizes just that window (no group). Minimizing and restoring done by the user is always per window. The function without a handle is -1 while every open, visible window is minimized; with a handle -1 while that window is minimized (0 for a closed screen). Statement on a closed screen, or a number that is not a screen handle = error 5. |
| `e% = _SCREENEXISTS(scr&)` | -1 while that screen is open, else 0 (also for numbers that are not screen handles). `_SCREENEXISTS` without a handle is -1 while the main window is open (as before, plus 0 while the main window is closed). |
| `_UP`, `_DOWN`, `_TOP`, `_BOTTOM` | The position values 1, 2, 3, 4 used by `_NEWSCREEN` and `_SCREENORDER`. |

### Style flags (combine with OR)

| Flag | Value | Effect |
|---|---|---|
| `_BORDERLESS` | 1 | No title bar or frame. |
| `_ALWAYSONTOP` | 2 | Stays above other programs' windows (the desktop may override). |
| `_MOUSEPASS` | 4 | Mouse clicks go through the window to whatever is behind it. Such a window can not be closed with its close box; use `_CLOSESCREEN`. |
| `_SIZEABLE` | 8 | The user can resize the window. The picture is stretched to the window; `_MOUSEX`/`_MOUSEY` stay in image pixels. To draw at the new size instead, answer `_RESIZE(scr&)` with a new image of the size `_RESIZEWIDTH(scr&)` x `_RESIZEHEIGHT(scr&)` and `_SCREENSURFACE` (example below). |
| `_TRANSPARENT` | 16 | Per-pixel transparency: 32-bit images use their alpha channel (`_RGBA32(0,0,0,0)` shows the desktop), 256-colour images make their `_CLEARCOLOR` see-through. Only when the window is created (`_SCREENSTYLE` reports it but can not add or remove it, so the main window can not be transparent). Needs a compositing desktop (Windows 10/11, most Linux desktops); where it is not available the window opens normally and `_SCREENSTYLE(scr&)` does not include `_TRANSPARENT`. |

```basic
' a borderless, always-on-top, 80% solid overlay that clicks pass through
ov& = _NEWIMAGE(300, 100, 32)
_DEST ov&: CLS , _RGBA32(0, 0, 0, 0): PRINT "Overlay"
ovScr& = _NEWSCREEN(ov&, , _BORDERLESS OR _ALWAYSONTOP OR _MOUSEPASS OR _TRANSPARENT, 204)
_SETSCREENORDER ovScr&, 0       ' top layer of this program's windows

DIM order(2) AS LONG            ' or set the whole stack at once (screen handles, 0 = main window)
order(0) = tools&: order(1) = 0: order(2) = logWin&
_SCREENORDER order()
```

```basic
' a resizable window that redraws at its new size instead of stretching
pic& = _NEWIMAGE(320, 240, 32)
win& = _NEWSCREEN(pic&, , _SIZEABLE)
r& = _EXIT(win&) + _EXIT(0) ' opt both close boxes in
DO
    IF _RESIZE(win&) THEN ' a new image of the new size; the old one is no longer needed
        old& = pic&
        pic& = _NEWIMAGE(_RESIZEWIDTH(win&), _RESIZEHEIGHT(win&), 32)
        _SCREENSURFACE win&, pic&
        _FREEIMAGE old&
    END IF
    _DEST win&: CLS: PRINT "Size:"; _WIDTH(win&); "x"; _HEIGHT(win&)
    _DEST 0
    _LIMIT 30
LOOP UNTIL _EXIT(win&) OR _EXIT(0) ' either close box
```

While the user is still dragging, `_SCREENSURFACE` leaves the window size alone if the window has been resized
again since the program last checked `_RESIZE(scr&)`; the next `_RESIZE(scr&)` reports the newer size. A window
resized to exactly its image's size (for example by `_SCREENSURFACE` itself) does not count as a `_RESIZE` event.

## How the existing commands behave

* **Screen 0:** `_DEST 0` and `_SOURCE 0` mean page 0 of the main window, exactly as before.
  `_DEST scr&` / `_SOURCE scr&` select the image an extra screen shows.
* **Clicking a window** raises it and makes it the top window (even on desktops without a window manager).
* **Keyboard:** `INKEY$`, `_KEYHIT`, `_KEYDOWN`, `INPUT`, ... read from the `_KEYSOURCE` screen: the main window
  unless the program chooses another one (or `_FOLLOWFOCUS`). `_KEYHIT(scr&)` and `_KEYDOWN(code&, scr&)` read any
  screen directly. `ON KEY` only reacts to keys of the key source. While the key source is the main window and it is
  closed, `INPUT`, `LINE INPUT`, `INPUT$(n)` and `SLEEP` without a time would wait forever, so they give error 5;
  `INKEY$` and `_KEYHIT` just return nothing.
  `_WINDOWHASFOCUS` is true while any of the program's windows has focus, `_WINDOWHASFOCUS(scr&)` while that one has.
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
  on. On X11 it waits, at most 500 ms, until the window manager has applied a pending size change and
  reported the frame of a new window; a `_SCREENMOVE x, y` given meanwhile wins.
* **`_DISPLAY` / `_AUTODISPLAY`:** program-wide. Extra windows are refreshed together with the main window: one
  `_DISPLAY` statement updates every window, and after `_DISPLAY` all windows wait for the next one.
* **`_MOUSEMOVE x, y`** moves the pointer into `_DEST`'s window when `_DEST` is shown in an extra window, with `x, y`
  in that window's image pixels (also when the window is stretched); otherwise into the main window as before.
  Outside the image = error 5. It also works while another of the program's windows has the focus (the platform's
  own pointer call is used then); while the whole program is in the background it does nothing, as before.
* **`_ICON`** is program-wide: it sets the icon of every window, and windows opened later get the same icon.
* **`_MOUSEHIDE`, `_MOUSESHOW [style$]`, `_MOUSECURSOR`** are program-wide: the pointer is hidden, shown or given
  its shape in every window, and windows opened later start with the current setting. `_MOUSEHIDE 2` (pointer
  captured for relative movement) can capture only one window, so it applies to the main window only.
* **Close box of the main window:** exactly as in a program with one window, even while other windows are open: it
  ends the program, or sets `_EXIT` (= `_EXIT(0)`) once the program uses `_EXIT`.
* **Close box of an extra window (not opted in with `_EXIT(scr&)`):** it closes that window and the program carries
  on (use `_SCREENEXISTS(scr&)` to notice). If it is the last open window (the program closed the main window), it
  works like the main window's close box.
* **Close box of an extra window opted in with `_EXIT(scr&)`:** nothing closes; `_EXIT(scr&)` returns 1 and the
  program decides. This also holds for the last open window, and plain `_EXIT` is not set.
* **The main window** can be closed by the program (`_CLOSESCREEN 0`); the program keeps running as long as one
  window is open. While it is closed, `_SCREENEXISTS` and `_SCREENEXISTS(0)` are 0; the `SCREEN` statement opens
  it again.
* **`_FREEIMAGE`** of an image that is shown by a screen is error 5, as for the main window's image.

Programs that never call `_NEWSCREEN` (or `_EXIT` with a handle) behave exactly as before.

### Close boxes

The main window's close box is reported by plain `_EXIT` (the same as `_EXIT(0)`), exactly as in a program with
one window. An extra window's close box just closes that window unless the program opted the window in with
`_EXIT(scr&)`; then the program is asked instead. So in a program that opens extra windows:

* use `_EXIT` (or `_EXIT(0)`) for the main window as usual;
* call `_EXIT(scr&)` once for each extra window that should not close on its own, right after opening it (the
  first call opts the window in; a close-box click before that call still closes the window);
* check `_EXIT(scr&)` in the main loop and close windows yourself with `_CLOSESCREEN` (or end with `SYSTEM`).

## Limits in this version

* `SCREEN`, `_FULLSCREEN`, the `_RESIZE` statement (`_RESIZE ON`/`OFF`) and `_MOUSEHIDE 2` still act on the
  main window only. (Extra windows use `_NEWSCREEN`/`_SCREENSURFACE`, the `_SIZEABLE` style and `_RESIZE(scr&)` instead.)
* A screen shows one image, and an image is shown by at most one screen.
* Mouse events of all windows still come through one queue (`_MOUSEEVENTSCREEN` tells them apart).
* Extra windows show 32-bit and 256-colour images (the 256-colour palette is applied). Text-mode (`SCREEN 0` style)
  images can not be shown in an extra window yet, and hardware images / `_GL` drawing appear only in the main window.
* Extra windows open at the size of their image (scaled by the desktop if it uses HiDPI scaling). With `_SIZEABLE`
  the user can resize them; the picture is stretched until the program answers with `_SCREENSURFACE`.
* `_RESIZEWIDTH(scr&)` / `_RESIZEHEIGHT(scr&)` are in the desktop's window units. On macOS Retina screens these are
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
When a picture needs a different size it makes a new view image, shows it with `_SCREENSURFACE` (same window, new
size) and frees the old image.

`_SCREENX` / `_SCREENY` of an extra window return its last known position without waiting for the window thread,
and `_SCREENMOVE` of an extra window does not wait either, so a program keeps running while Windows is dragging a window.

## Also fixed

* `_TITLE$` returns the title of `_DEST`'s window when that is an extra window.
* `_SCREENMOVE _MIDDLE` of an extra window: it centered the inside of the window (so a window with a title bar
  sat too high), always on the primary monitor, and on X11 could center the old size right after a size change.
  It now uses the same rules as the main window's `_MIDDLE` (fixed upstream in #845).
* Clicking from one program window into another no longer releases a held mouse button: moving the focus between
  two program windows briefly leaves none of them focused, which looked like the program losing the focus (that
  releases held buttons). A focus loss now counts only if no program window has the focus after the event batch.
  Before this, a drag that started with the click that raised a window stopped after the first event.

## Tests (docs/multi-window/tests)

`mw1.bas` / `mw2.bas` / `mw3.bas` / `mw5.bas` ... `mw10.bas` are driven by `harness.py` / `harness2.py` / `harness3.py` / `harness5.py` ... `harness10.py`, which run the program on a virtual X display (Xvfb),
take screenshots, and send real mouse clicks, key presses and close-box messages:

| Checked | Result on Linux (Xvfb) |
|---|---|
| windows open and show their images (32-bit and 256-colour) | pass |
| `_SCREENORDER _TOP / _BOTTOM` changes what is visible | pass |
| screen handles: -16777217, -16777219, ...; 0 = main window; image handles, even numbers and a handle kept in a SINGLE = error 5 | pass |
| `_DEST scr&` draws into the screen's image, the `_DEST` function reports the image; `_DEST 0` = page 0 | pass |
| `_SCREENSURFACE(scr&)`, `_WIDTH(scr&)` / `_HEIGHT(scr&)` | pass |
| clicking a window raises it, `_SCREENTOP` follows | pass |
| `_MOUSESCREEN`, `_MOUSEX`/`_MOUSEY` inside an extra window | pass |
| keyboard per screen: keys typed into an extra window wait until `_KEYSOURCE` selects it; each screen keeps its own keys; `_KEYDOWN` follows the key source; `_KEYHIT(scr&)` / `_KEYDOWN(code&, scr&)` read any screen; `_FOLLOWFOCUS` reads the focused window; `_WINDOWHASFOCUS(scr&)`; closing the key source gives the keyboard back to 0; errors (`mw10.bas` / `harness10.py`) | pass |
| `_CLOSESCREEN`, closing the main window (`_SCREENEXISTS` = 0), `INPUT` / `LINE INPUT` / `INPUT$` / `SLEEP` = error 5 then, reopening it with `SCREEN` | pass |
| `_CLOSESCREEN` on the last window gives error 5; `_FREEIMAGE` of an image a screen shows gives error 5, after `_CLOSESCREEN` it works | pass |
| close box of an extra window closes it; the main window's close box (program uses `_EXIT`) sets `_EXIT` | pass |
| `_TITLE`/`_TITLE$`, `_SCREENMOVE`, `_SCREENX/Y`, `_SCREENHIDE/SHOW` per window | pass |
| single-window program: mouse, keyboard unchanged | pass |
| `_SCREENORDER array()`: order, image handles and repeats skipped, 0 = main window | pass |
| `_SCREENORDER` with a SINGLE array: compile error "Expected LONG array name" | pass |
| layers: default 128, `_SETSCREENORDER` moves a window above/below, read back | pass |
| clicking a window in a lower layer: higher layer stays on top, keyboard goes to the clicked window | pass |
| `_SCREENSTYLE` / `_SCREENOPACITY` set and read back (extra and main window) | pass |
| `_NEWSCREEN` with style + opacity, skipped arguments, bad style = error 5 | pass |
| `_SIZEABLE`: window resized to 2x stretches the picture, mouse in image pixels | pass |
| `_SCREENSURFACE`: the screen shows the new image, the window takes its size, the old image is kept and can be freed (`mw5.bas` / `harness5.py`) | pass |
| `_SCREENSURFACE` errors (text image, main window's image, image of another screen, unused handle); `_SCREENSURFACE 0, img&` = `SCREEN img&` | pass |
| user resize: `_RESIZE(scr&)` once, `_RESIZEWIDTH/HEIGHT(scr&)`, answered with a new image; no event for the program's own resize | pass |
| `_RESIZE(0)` = `_RESIZE`; not a screen handle (also `_DISPLAY`) = error 5 | pass |
| `_MOUSEEVENTSCREEN` for main-window and extra-window events | pass |
| `_MOUSEMOVEMENTX/Y`: no jump when the pointer crosses into another window | pass (fails without the fix) |
| drag in a window right after clicking it from another program window keeps the button held | pass (fails without the fix) |
| `_EXIT(scr&)`: opted-in close box sets it (once) and keeps the window; others close normally (`mw6.bas` / `harness6.py`) | pass |
| `_EXIT(scr&)` on the last open window (opted in): no plain `_EXIT`, program keeps running | pass |
| `_EXIT(0)` = plain `_EXIT`: the main window's close box sets it and the window stays (program uses `_EXIT`); closed screens return 0 without error; positive number or image handle = error 5 | pass |
| program without `_EXIT`: the main window's close box ends it, although another window is open (`mw6b.bas`) | pass |
| plain `_EXIT` unchanged: the close box of a last window that is not opted in sets it | pass |
| single-window program using only `_EXIT(0)` is not ended by its close box | pass |
| `_SCREENMOVE _MIDDLE` under a window manager (`fakewm.c`: title bar, top panel, delayed resizes; `mw7.bas` / `harness7.py`): main window; extra window right after `_NEWSCREEN` and right after `_SCREENSURFACE` with a new size; an explicit move wins | pass (2 fail without the fix) |
| `_SCREENICON` under a window manager (`mw8.bas` / `harness8.py`): group minimize; a taskbar restore of one window restores the group; `_SCREENICON scr&` and user minimize/restore stay per window; a user-minimized window stays out of the group; functions; errors | pass |
| `_ICON` on every window, inherited by windows opened later; `_MOUSEHIDE` / `_MOUSESHOW "CROSSHAIR"` / plain `_MOUSESHOW` / `_MOUSECURSOR` give the same pointer in every window, also in windows opened later (pointer image read back with XFixes) | pass |
| `_MOUSEMOVE` (`mw9.bas` / `harness9.py`): into a stretched extra window (image pixels) while the main window has the focus, into the focused window, into the main window while an extra window has the focus; nothing while another program has the focus; `_DEST` not in a window = main window; errors; warps are not reported as movement | pass |
| `_TRANSPARENT` / opacity visual effect | not testable here (no compositor) |
| console-only (`$CONSOLE:ONLY`) program using the keywords compiles; they do nothing / return 0, `_MOUSESCREEN` = 1, `_KEYSOURCE` accepts 0 and `_FOLLOWFOCUS`, `_KEYHIT(0)` / `_KEYDOWN(k, 0)` / `_WINDOWHASFOCUS(0)` work, other handles = error 5 | pass |
| CUBES3: three windows, snap, same frame in all three (`harness4.py`) | pass |

Not tested yet: a real desktop with a window manager, Windows, macOS.

## What was changed

* `internal/c/libqb/src/glut-emu.cpp`, `libqb/include/glut-emu.h` - the extra windows (GLFW windows sharing the main
  OpenGL context), their input callbacks, Z order, click-to-raise, close-box rules and drawing.
* `internal/c/libqb/src/window-gui.cpp`, `window-console.cpp`, `libqb/include/window.h` - the keywords, screen
  handles (screen id <-> handle <-> the image it shows), the per-window versions of `_TITLE`/`_SCREENMOVE`/...,
  frame conversion for extra windows, console-only stubs.
* `internal/c/libqb.cpp` - `display()` also refreshes the extra windows; `_DEST`/`_SOURCE`/`_WIDTH`/`_HEIGHT` accept
  screen handles; `_FREEIMAGE` refuses an image a screen shows; the `SCREEN` statement (`qbg_screen_statement`) reopens a
  closed main window; `INPUT`/`LINE INPUT`/`INPUT$`/`SLEEP` give error 5 while the key source is a closed main window.
* `internal/c/libqb/src/keyboard.cpp`, `libqb/include/keyboard.h` - one keyboard state per screen (buffers, held
  keys); key events are processed into the state of the window they came from, `INKEY$`/`_KEYHIT`/... read the key
  source's, `_KEYHIT(scr&)`/`_KEYDOWN(code&, scr&)` any screen's (glut-emu.cpp tells it the window and the focus).
* `internal/c/libqb/src/mouse.cpp` - mouse events remember which window they came from (`_MOUSEEVENTSCREEN`), and
  movement restarts when that window changes.
* `source/subs_functions/subs_functions.bas`, `syntax_highlighter_list.bas` - keyword registration and IDE colouring.
* `source/qb64pe.bas` - `_SCREENORDER` with a single array argument selects the array form, and the array must be LONG.
* `internal/source/` is **not** part of this branch: it is regenerated automatically after a merge to main. To
  try the new keywords from a checkout of this branch, build as usual (`./setup_lnx.sh`, `setup_win.cmd`,
  `setup_osx.command`), then rebuild the compiler from its BASIC source once:
  `./qb64pe -x source/qb64pe.bas -o qb64pe` (on Windows `qb64pe -x source\qb64pe.bas -o qb64pe_new.exe`, then
  replace `qb64pe.exe` with it, since a running EXE can't overwrite itself).
