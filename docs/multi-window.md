# Multiple windows for QB64-PE

This build can open more than one window. Every window is a **screen** with a handle of its own, and each
screen shows an ordinary QB64 image, so you draw into it with the normal graphics commands.

```basic
SCREEN _NEWIMAGE(640, 480, 32)              ' the main window, as always: screen 0
toolsImg& = _NEWIMAGE(200, 300, 32)
tools& = _NEWSCREEN(toolsImg&, _ALWAYSONTOP) ' a second window showing toolsImg&
IF tools& = -1 THEN PRINT "could not open the window"
_TITLE "Tools", tools&: _SCREENMOVE 700, 100, tools&
_DEST tools&: CLS , _RGB32(40, 40, 40): PRINT "Tool window" ' _DEST bound to the window
_DEST 0
DO
    WHILE _MOUSEINPUT(tools&)                ' the tool window's own mouse events
        IF _MOUSEBUTTON(1, tools&) THEN PRINT "clicked tools at"; _MOUSEX(tools&); _MOUSEY(tools&)
    WEND
    WHILE _MOUSEINPUT: WEND                  ' the main window's events, as always
    k$ = INKEY$(tools&)                      ' keys typed into the tool window
    IF _EXIT(tools&) THEN _FREESCREEN tools& ' its close box was clicked (0 once it is freed)
    _LIMIT 30
LOOP UNTIL _EXIT                            ' close box of the main window (as with one window)
SYSTEM
```

**The rule:** every window keyword (`_TITLE`, `_SCREENMOVE`, `_FULLSCREEN`, `INKEY$`, `_MOUSEX`, ...) takes an
optional screen handle as its **last** argument. Without it, it acts on the main window, exactly as in a program
with one window. So existing programs are unchanged, and a program that opens extra windows says which window it
means.

## Screen handles

* **0 is the main window.** It shows the display page, as it always has (`_DEST 0` / `_SOURCE 0` = page 0).
* **Extra screens** (`_NEWSCREEN`) get odd negative numbers from **-16777217** down: -16777217, -16777219, ...
  They are below every image handle (software and hardware images), so they never mix with image handles.
  A screen handle is never reused, so a stale handle never names a newer window.
* **Keep screen handles in a LONG** (or `_INTEGER64`, DOUBLE). A SINGLE can not hold them exactly; it turns
  them into an even number, which is never a screen, so such a value gives error 258 instead of naming another
  window.
* **Error 258 (Invalid handle)**: a window keyword given a number that is not a screen handle (an image handle,
  `_DISPLAY`, a positive number, an even number), or the handle of a freed screen. `_SCREENEXISTS(h&)` never gives
  an error, and `_EXIT(h&)` of a freed screen returns 0.
* **An image a screen shows can not be freed** (`_FREEIMAGE` = error 5, as for the main window's image). Free the
  screen with `_FREESCREEN`, or show another image with `_SCREENSURFACE`, then free it.

## New keywords

| Keyword | What it does |
|---|---|
| `scr& = _NEWSCREEN(image& [, [options&] [, opacity%]])` | Opens a window showing `image&` (32-bit or 256-colour) and returns its **screen handle**, or **-1** if no window can be created (a `$CONSOLE:ONLY` program, or the desktop refused it). The call returns once the window exists. It also works in a program that started with `$SCREENHIDE` (the window system is started; the main window stays hidden). The window starts with the main window's title and icon, `_AUTODISPLAY` on, a fixed size, on top of the program's windows (and focused), at the place the desktop chooses. `options&`: constants combined with OR, see below. `opacity%` = 0 - 255, default 255: the whole window's opacity, as `_SCREENOPACITY`. Error 5 for a text-mode image, the main window's image or one of its pages, a screen handle, an image another screen shows, an unknown option bit or an opacity outside 0 - 255; error 258 for an invalid image. |
| `_FREESCREEN scr&` | Frees (closes) an extra window. Its image stays valid (and can now be freed with `_FREEIMAGE`). `_DEST` / `_SOURCE` bound to it go back to page 0. `_FREESCREEN 0` (the main window) = error 5: the main window lives as long as the program. |
| `_SCREENSURFACE scr&, image&` / `img& = _SCREENSURFACE(scr&)` | Sets / reads the image a screen shows. The window takes the new image's size (unless the user is resizing it right now) and keeps its position and style; the old image is not changed or freed. `_DEST` / `_SOURCE` bound to the screen follow it to the new image. `_SCREENSURFACE 0, image&` is the same as `SCREEN image&`; `_SCREENSURFACE(0)` = `_DISPLAY`. Error 5 for a text-mode image, the main window's image or a page, or an image another screen shows. |
| `_SCREENORDER scr&, _UP \| _DOWN \| _TOP \| _BOTTOM` | Moves a window one step up or down, or to the top or bottom, **within its layer**. |
| `_SCREENORDER handleArray&()` | Sets the whole stack at once. The lowest index is the top window; 0 is the main window. Entries that are not open screens are skipped and the rest shift up; a screen listed twice counts at its first position. Windows not in the array stay below the listed ones in their current order. Layers still apply (the array orders windows that share a layer). The array must be a LONG array (compile error otherwise). |
| `_SETSCREENORDER scr&, layer%` / `l% = _SETSCREENORDER(scr&)` | Layers. Sets / reads a window's layer: **0 = top layer ... 255 = bottom layer**, new windows start at **128**. Windows always stack by layer; clicking a window raises it only within its layer (a higher layer stays above it, the clicked window still gets the focus). |
| `_SCREENSTYLE scr&, style&` / `s& = _SCREENSTYLE(scr&)` | Sets / reads the style flags of an open window (the main window too). Setting replaces all flags; `0` = normal window. |
| `_SCREENOPACITY scr&, opacity%` / `o% = _SCREENOPACITY(scr&)` | Sets / reads whole-window opacity, 0 (invisible) - 255 (solid). Values outside are clamped. |
| `t& = _SCREENTOP` | Screen handle of the window on top (0 = the main window). |
| `m& = _MOUSESCREEN` | Screen handle of the window the mouse is over **now** (0 = the main window), **1** when it is outside all of them (1 is never a screen handle). |
| `e% = _SCREENEXISTS(scr&)` | -1 while that screen is open, else 0 (also for numbers that are not screen handles; never an error). `_SCREENEXISTS` without a handle is -1 while the main window exists. |
| `_UP`, `_DOWN`, `_TOP`, `_BOTTOM` | The position values 1, 2, 3, 4 used by `_SCREENORDER`. |
| `_BORDERLESS`, `_ALWAYSONTOP`, `_MOUSEPASS`, `_SIZEABLE`, `_TRANSPARENT` | Style flags for `_SCREENSTYLE` and `_NEWSCREEN` (below). |
| `_HIDDEN`, `_ONBOTTOM`, `_NOFOCUS`, `_MINIMIZED` | `_NEWSCREEN` options that only apply when the window opens (below). |

### `_NEWSCREEN` options&

Constants combined with `OR` (`_BORDERLESS OR _ALWAYSONTOP`). Any other bit is error 5.

| Constant | Value | Effect |
|---|---|---|
| `_BORDERLESS` | 1 | No title bar or frame. |
| `_ALWAYSONTOP` | 2 | Stays above other programs' windows (the desktop may override). |
| `_MOUSEPASS` | 4 | Mouse clicks go through the window. |
| `_SIZEABLE` | 8 | The user can resize the window (the picture is stretched). |
| `_TRANSPARENT` | 16 | Per-pixel transparency from the image's alpha channel (see `_TRANSPARENT` below). Not the same as `opacity%`, and not implied by it. |
| `_HIDDEN` | 32 | The window opens hidden (`_SCREENSHOW scr&` shows it). |
| `_ONBOTTOM` | 64 | Opens below the program's other windows (in its layer) and does not take the focus. |
| `_NOFOCUS` | 128 | Opens on top but does not take the focus. |
| `_MINIMIZED` | 256 | Opens minimized. |

The values 1 - 16 are the `_SCREENSTYLE` flags, so `_SCREENSTYLE(scr&)` reads them back. `_HIDDEN`, `_ONBOTTOM`,
`_NOFOCUS` and `_MINIMIZED` only apply when the window opens: `_SCREENSTYLE` does not report them, and passing them
to `_SCREENSTYLE scr&, style&` is error 5.

### Style flags (`_SCREENSTYLE`, combine with OR)

| Flag | Value | Effect |
|---|---|---|
| `_BORDERLESS` | 1 | No title bar or frame. |
| `_ALWAYSONTOP` | 2 | Stays above other programs' windows (the desktop may override). |
| `_MOUSEPASS` | 4 | Mouse clicks go through the window to whatever is behind it. |
| `_SIZEABLE` | 8 | The user can resize the window. The picture is stretched to the window; `_MOUSEX(scr&)`/`_MOUSEY(scr&)` stay in image pixels. To draw at the new size instead, answer `_RESIZE(scr&)` with a new image of the size `_RESIZEWIDTH(scr&)` x `_RESIZEHEIGHT(scr&)` and `_SCREENSURFACE` (example below). `_RESIZE ON/OFF, , scr&` sets and clears it too. |
| `_TRANSPARENT` | 16 | Per-pixel transparency: 32-bit images use their alpha channel (`_RGBA32(0,0,0,0)` shows the desktop), 256-colour images make their `_CLEARCOLOR` see-through. Only when the window is created (`_TRANSPARENT` in `_NEWSCREEN`'s `options&`; `_SCREENSTYLE` reports it but can not add or remove it, so the main window can not be transparent). Needs a compositing desktop (Windows 10/11, most Linux desktops); where it is not available the window opens normally and `_SCREENSTYLE(scr&)` does not include `_TRANSPARENT`. |

```basic
' a borderless, always-on-top, 80% solid overlay that clicks pass through
ov& = _NEWIMAGE(300, 100, 32)
_DEST ov&: CLS , _RGBA32(0, 0, 0, 0): PRINT "Overlay": _DEST 0
ovScr& = _NEWSCREEN(ov&, _BORDERLESS OR _ALWAYSONTOP OR _MOUSEPASS OR _TRANSPARENT, 204)
_SETSCREENORDER ovScr&, 0       ' top layer of this program's windows

DIM order(2) AS LONG            ' or set the whole stack at once (screen handles, 0 = main window)
order(0) = tools&: order(1) = 0: order(2) = logWin&
_SCREENORDER order()
```

```basic
' a resizable window that redraws at its new size instead of stretching
pic& = _NEWIMAGE(320, 240, 32)
win& = _NEWSCREEN(pic&, _SIZEABLE)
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
LOOP UNTIL _EXIT(win&) OR _EXIT ' either close box
```

While the user is still dragging, `_SCREENSURFACE` leaves the window size alone if the window has been resized
again since the program last checked `_RESIZE(scr&)`; the next `_RESIZE(scr&)` reports the newer size. A window
resized to exactly its image's size (for example by `_SCREENSURFACE` itself) does not count as a `_RESIZE` event.

## Existing keywords that take a screen handle

The handle is always the last argument and can be left out (= the main window). Arguments before it can be
skipped with commas, as usual: `_FULLSCREEN , , scr&`, `_ICON , , scr&`.

| Keywords | With a screen handle |
|---|---|
| `_TITLE text$[, scr&]`, `_TITLE$[(scr&)]` | That window's title. |
| `_ICON [main&][, [small&][, scr&]]` | That window's icon. A new window starts with the main window's icon at the time it opens. |
| `_SCREENMOVE x, y[, scr&]`, `_SCREENMOVE _MIDDLE[, scr&]`, `_SCREENX[(scr&)]`, `_SCREENY[(scr&)]` | That window's position. `_MIDDLE` centers the whole window (title bar and borders included) in the work area of the monitor it is on, like the main window's `_MIDDLE`; on X11 it waits, at most 500 ms, until the window manager has applied a pending size change; a `_SCREENMOVE x, y` given meanwhile wins. |
| `_SCREENHIDE [scr&]`, `_SCREENSHOW [scr&]`, `_SCREENHIDE[(scr&)]` | Hide / show that window; the function is -1 while it is hidden. `_SCREENSHOW scr&` puts the window back on top of its layer (like a window that was just opened) without taking the focus. Hidden and minimized windows are left out when the program's windows are restacked, so restacking never shows or restores them (on macOS raising a window would). |
| `_SCREENICON [scr&]`, `_SCREENICON[(scr&)]` | **Without a handle** the statement minimizes the whole program: every open, visible window that is not already minimized, as **one group**; restoring any window of that group (for example from the taskbar) restores the rest of the group too. Windows the user minimized on his own stay minimized. **With a handle** just that window. The function without a handle is -1 while every open, visible window is minimized; with a handle while that window is. |
| `_FULLSCREEN [mode][, [_SMOOTH][, scr&]]`, `_FULLSCREEN[(scr&)]`, `_SMOOTH[(scr&)]` | That window in full screen mode on the monitor it is on. `_STRETCH` fills the screen keeping the image's shape (black bars), `_SQUAREPIXELS` uses a whole-number scale; `_SMOOTH` filters the picture. `_OFF` returns to the window's earlier place and size (no `_RESIZE` event). |
| `_ALLOWFULLSCREEN [mode][, [smooth][, scr&]]` | Which modes Alt+Enter cycles in that window (default: all). `_ALLOWFULLSCREEN _OFF, , scr&` makes Alt+Enter an ordinary key there. |
| `_RESIZE [ON\|OFF][, [_STRETCH\|_SMOOTH][, scr&]]`, `_RESIZE[(scr&)]`, `_RESIZEWIDTH[(scr&)]`, `_RESIZEHEIGHT[(scr&)]` | `ON` lets the user resize that window (the `_SIZEABLE` style; the picture is stretched, `_SMOOTH` filters it), `OFF` fixes its size again. `_RESIZE(scr&)` is -1 once after the user resized it to a size other than its image's; `_RESIZEWIDTH(scr&)` / `_RESIZEHEIGHT(scr&)` return its current client size. |
| `_WINDOWSIZELIMIT [(minW, minH)] [- (maxW, maxH)][, scr&]` | Size limits for that window (in its image pixels). |
| `_WINDOWHANDLE([type&][, scr&])` | The native handle of that window (HWND, NSWindow, X11 Window; `type&` as for the main window). |
| `_SCALEDWIDTH[(scr&)]`, `_SCALEDHEIGHT[(scr&)]` | That window's drawing size in pixels. |
| `_DISPLAYORDER ...[, scr&]` | Accepted for extra windows; they show their software image only, so there is nothing to reorder yet. |
| `_ACCEPTFILEDROP [ON\|OFF][, scr&]`, `_ACCEPTFILEDROP[(scr&)]`, `_TOTALDROPPEDFILES[(scr&)]`, `_DROPPEDFILE$[([index&][, scr&])]`, `_FINISHDROP [scr&]` | Every window has its own file-drop switch and list: files dropped on a window go to that window's list. |
| `_DISPLAY [scr&]`, `_AUTODISPLAY [scr&]`, `_AUTODISPLAY[(scr&)]`, `_DISPLAY[(scr&)]` | See "Display" below. |
| `_EXIT[(scr&)]` | See "Close boxes" below. |
| `_WINDOWHASFOCUS[(scr&)]` | Without a handle: -1 while any of the program's windows has the focus. With a handle: while that window has it. |
| keyboard and mouse keywords | See "Keyboard" and "Mouse" below. |

### Image keywords

`_DEST`, `_SOURCE`, `_WIDTH`, `_HEIGHT`, `_PUTIMAGE`, `_PRINTSTRING`, `_COPYIMAGE`, `_SAVEIMAGE`, `_MEMIMAGE`,
`_SETALPHA`, `_CLEARCOLOR`, `_PIXELSIZE`, `_FONT`, `_PALETTECOLOR`, `_COPYPALETTE`, `PCOPY` and `_MAPTRIANGLE`
accept a screen handle wherever they take an image handle: it stands for the image that window shows now.

**`_DEST scr&` / `_SOURCE scr&` bind to the window**, not to the image: drawing (or reading) follows the window
when `_SCREENSURFACE` gives it another image, the `_DEST` / `_SOURCE` functions return the window's handle, and
they go back to page 0 when the window is freed. Any other `_DEST` / `_SOURCE` ends the binding.

## How input and display work

* **Keyboard:** every window has its own keyboard: its own `INKEY$`, `_KEYHIT` and `INP(&H60)` buffers and held
  keys. Keys typed into a window always go to that window. Without a handle the keywords read the main window
  (as with one window); with a handle that window: `INKEY$(scr&)`, `_KEYHIT(scr&)`, `_KEYDOWN(code&, scr&)`,
  `_KEYCLEAR [buffer&][, scr&]`. `_KEYDOWN(code&, scr&)` is true only while that window has the focus (its held keys
  are released when it loses it).
  `INPUT`, `LINE INPUT` and `INPUT$` read the keys of the window `_SOURCE` is bound to (`_SOURCE scr&`), else the
  main window's. `SLEEP` wakes up on a key in any window. `ON KEY` and `KEY n` work with the main window's keys.
  Ctrl+Break works in every window (it is reported through plain `_EXIT`, as always); Alt+Enter is handled per
  window (`_ALLOWFULLSCREEN`).
* **Mouse:** every window has its own event queue. `_MOUSEINPUT`, `_MOUSEX`, `_MOUSEY`, `_MOUSEBUTTON(b)`,
  `_MOUSEWHEEL`, `_MOUSEMOVEMENTX/Y` without a handle read the main window (as with one window); with a handle that
  window: `_MOUSEINPUT(scr&)`, `_MOUSEX(scr&)`, `_MOUSEBUTTON(b, scr&)`, `_MOUSEWHEEL(axis, scr&)` /
  `_MOUSEWHEEL(, scr&)`, ... An extra window's coordinates are its image pixels (also when it is stretched). The
  events of a drag stay with the window where the button was pressed. `_MOUSESCREEN` tells which window the pointer
  is over now.
* **Mouse pointer:** the settings belong to each window: `_MOUSEHIDE [_DISABLE][, scr&]`,
  `_MOUSESHOW [shape$][, scr&]`, `_MOUSECURSOR img&[, (hx, hy)][, scr&]`, `_MOUSEHIDDEN[(scr&)]`,
  `_MOUSEDISABLED[(scr&)]`. A new window starts with the standard arrow. `_MOUSEMOVE x, y[, scr&]` moves the pointer
  into that window (image pixels); it also works while another of the program's windows has the focus; while the
  whole program is in the background it does nothing, as before. Outside the image = error 5.
* **Display:** every window has its own `_AUTODISPLAY` (on when it opens). `_DISPLAY scr&` shows that window's
  image now and turns its automatic updates off; `_AUTODISPLAY scr&` turns them on again; `_AUTODISPLAY(scr&)` reads
  it; `_DISPLAY(scr&)` returns the image the window shows. Plain `_DISPLAY` / `_AUTODISPLAY` act on the main window
  only: extra windows with `_AUTODISPLAY` on keep updating by themselves while the main window waits for `_DISPLAY`.
* **Clicking a window** raises it and makes it the top window (even on desktops without a window manager).

### Close boxes

* **The main window** works exactly as in a program with one window, even while other windows are open: its close
  box (or Alt+F4) ends the program, or sets plain `_EXIT` (the same as `_EXIT(0)`) once the program uses `_EXIT`.
* **An extra window's close box never closes it.** It only asks: `_EXIT(scr&)` returns 1 once per click (then 0
  until the next click), and the program decides, usually with `_FREESCREEN scr&`. There is nothing to switch on.
  A freed screen returns 0, so it can be checked in a loop without `_SCREENEXISTS`.

```basic
DO
    FOR i = 1 TO n
        IF _EXIT(win(i)) THEN _FREESCREEN win(i) ' close box of an extra window
    NEXT
    ...
LOOP UNTIL _EXIT                                  ' close box of the main window
```

Programs that never call `_NEWSCREEN` behave exactly as before.

## Limits in this version

* A screen shows one image, and an image is shown by at most one screen.
* Extra windows show 32-bit and 256-colour images (the 256-colour palette is applied). Text-mode (`SCREEN 0` style)
  images can not be shown in an extra window yet, and hardware images / `_GL` drawing appear only in the main window.
* Extra windows open at the size of their image (scaled by the desktop if it uses HiDPI scaling). With `SIZEABLE`
  the user can resize them; the picture is stretched until the program answers with `_SCREENSURFACE`.
* `_RESIZEWIDTH(scr&)` / `_RESIZEHEIGHT(scr&)` are in the desktop's window units. On macOS Retina screens these are
  points, not pixels, so the image matches the window's size in points.
* Opacity and `_TRANSPARENT` only show on a compositing desktop; elsewhere the window looks solid. The opacity value is still stored and read back, but `_SCREENSTYLE(scr&)` does not include `_TRANSPARENT`.
* `_TRANSPARENT` may open as a normal, solid window on Wayland desktops (seen on KDE Plasma Wayland), because QB64-PE runs there through XWayland. `_SCREENSTYLE(scr&)` then does not include `_TRANSPARENT`. It works in X11 sessions (tested on Cinnamon and Plasma X11).
* macOS: keeping a lower layer under a higher one after a click is limited (macOS has no "raise without focus" here).
* Window stacking (`_SCREENORDER`) uses the native "raise" call on Linux/X11 and Windows. On macOS it falls back to
  focusing the windows in order. Desktops may refuse to put a program's window in front of *other* programs
  (focus-stealing prevention); ordering among the program's own windows is not affected.
* Linux: QB64-PE always runs as an X11 program (also on Wayland desktops, through XWayland).

## Examples

`multi-window/examples/CUBES3.BAS` - one software-rendered rotating cube blitted into three windows (the main window and two
`_NEWSCREEN` windows), side by side and staggered, each with its own `_DISPLAY`. Drag any window and the other two
snap along (S = snap on/off, R = re-arrange, Space = pause, Esc = quit, in any window). The close box of an extra
window frees it. Tested by `multi-window/tests/harness4.py`.

`multi-window/examples/ORBIT.BAS` - "Image Sample Orbitor": pick a folder of pictures, then three 512x384 windows
(the opaque main window, and two borderless windows at opacity 150 and 200) orbit the desktop centre once every
10 seconds, each showing a picture at its own aspect ratio. With more than 5 pictures they change every 7 seconds.

`multi-window/examples/VIEWER.BAS` - a picture viewer: a keyboard/mouse file tree in the main window and the
picture in a `_NEWSCREEN` window that is 5/8 of the desktop height, its width following the picture's aspect ratio.
When a picture needs a different size it makes a new view image, shows it with `_SCREENSURFACE` (same window, new
size) and frees the old image.

`multi-window/examples/CLOCK.BAS` - a borderless, see-through analog clock: an extra window opened with
`_BORDERLESS OR _TRANSPARENT OR _ALWAYSONTOP`, drawn with `_DONTBLEND` so the corners have alpha 0 and the face is half
see-through. The main window is a small control panel that starts hidden (`$SCREENHIDE`): clicking the clock shows
it next to the clock, clicking again (or its close box) hides it; it also says whether per-pixel transparency is
active (it needs a compositing desktop). Drag the clock with the left mouse button, right-click or Esc quits, +/-
changes `_SCREENOPACITY`, T toggles `_ALWAYSONTOP`.

`_SCREENX` / `_SCREENY` of an extra window return its last known position without waiting for the window thread,
and `_SCREENMOVE` of an extra window does not wait either, so a program keeps running while Windows is dragging a window.

## Also fixed

* `_SCREENMOVE _MIDDLE` of an extra window: it centered the inside of the window (so a window with a title bar
  sat too high), always on the primary monitor, and on X11 could center the old size right after a size change.
  It now uses the same rules as the main window's `_MIDDLE` (fixed upstream in #845).
* Clicking from one program window into another no longer releases a held mouse button: moving the focus between
  two program windows briefly leaves none of them focused, which looked like the program losing the focus (that
  releases held buttons). A focus loss now counts only if no program window has the focus after the event batch.
  Before this, a drag that started with the click that raised a window stopped after the first event.
* Alt+Enter and (Windows) Alt+F4 typed into an extra window no longer act on the main window.

## Tests (docs/multi-window/tests)

The tests that run in CI are in `tests/compile_tests/multiwindow`: everything a program can check by itself (handles,
options, styles, stacking, `_DEST`/`_SOURCE`, errors). The tests below also send real mouse, keyboard and window manager
input; they are run by hand and need Linux with X11.

`mw1.bas` ... `mw11.bas` are driven by `harness.py`, `harness2.py` ... `harness11.py`, which run the program on a
virtual X display (Xvfb), take screenshots, and send real mouse clicks, key presses, file drops (`xdndsend.c`) and
close-box messages. `harness7.py`, `harness8.py` and `harness9.py` run under `fakewm.c`, a tiny reparenting window
manager. `console1.bas` / `console2.bas` are console-only programs; their output is compared with `console1.expected` /
`console2.expected`. Last run: **201 checks pass, 0 fail.**

| Checked | Result on Linux (Xvfb) |
|---|---|
| windows open and show their images (32-bit and 256-colour); `_NEWSCREEN` errors (already shown, text image, unknown option bit, opacity, `_DISPLAY`) | pass |
| screen handles: -16777217, -16777219, ...; 0 = main window; image handles, even numbers and a handle kept in a SINGLE = error 258 | pass |
| `_SCREENORDER _TOP / _BOTTOM`, `_SCREENORDER array()`, layers, click-to-raise, `_SCREENTOP` | pass |
| `_DEST scr&` binds to the window (`_DEST` = window handle, follows `_SCREENSURFACE`, back to page 0 after `_FREESCREEN`); `_DEST 0` = page 0 | pass |
| `_SCREENSURFACE`, `_WIDTH(scr&)` / `_HEIGHT(scr&)`, `_SCREENSURFACE` errors, `_SCREENSURFACE 0, img&` = `SCREEN img&` | pass |
| mouse per window: `_MOUSEINPUT(scr&)`, `_MOUSEX/Y(scr&)`, `_MOUSEBUTTON(b, scr&)`, `_MOUSEMOVEMENTX/Y(scr&)`; the main queue gets no extra-window events; drags keep the button held after a focus change | pass |
| keyboard per window: `INKEY$(scr&)`, `_KEYHIT(scr&)`, `_KEYDOWN(code&, scr&)` (only while focused), `_KEYCLEAR , scr&`, `LINE INPUT` / `INPUT$` from `_SOURCE`'s window, `SLEEP` woken by an extra window, `_WINDOWHASFOCUS(scr&)`, errors | pass |
| `_FREESCREEN`; `_FREESCREEN 0` = error 5; freed handles = error 258; `_FREEIMAGE` of a shown image = error 5, after `_FREESCREEN` it works | pass |
| close boxes: an extra window stays open, `_EXIT(scr&)` = 1 once; the main window's close box sets `_EXIT` (program uses `_EXIT`) or ends the program (no `_EXIT`, `mw6b.bas`), also with an extra window open | pass |
| `_TITLE`/`_TITLE$` (new window copies the main title), `_SCREENMOVE`, `_SCREENX/Y`, `_SCREENHIDE/SHOW` and `_SCREENHIDE(scr&)` per window; `_HIDDEN`, `_NOFOCUS`, `_MINIMIZED`, `_ONBOTTOM`, `_SIZEABLE`, `_BORDERLESS` options | pass |
| `_SCREENSTYLE` / `_SCREENOPACITY` set and read back (extra and main window); `_RESIZE OFF/ON, , scr&` | pass |
| `_SIZEABLE`: window resized to 2x stretches the picture, mouse in image pixels; user resize with `_RESIZE(scr&)` | pass |
| `_SCREENMOVE _MIDDLE` under a window manager: main window; extra window right after `_NEWSCREEN` and after `_SCREENSURFACE`; an explicit move wins | pass |
| `_SCREENICON` group minimize / restore, per window; `_ICON` per window (new windows copy the main icon); `_MOUSEHIDE` / `_MOUSESHOW "CROSSHAIR"` / `_MOUSECURSOR` / `_MOUSEHIDDEN` per window (pointer image read back with XFixes) | pass |
| `_MOUSEMOVE x, y, scr&` into a stretched window, into the focused window, into the main window while another has the focus; nothing while another program has the focus; errors | pass |
| `_DISPLAY scr&` / `_AUTODISPLAY scr&` per window, plain `_DISPLAY` = main window only, `_DISPLAY(scr&)` | pass |
| image keywords with a screen handle (`_PUTIMAGE`, `_PRINTSTRING`, `_COPYIMAGE`, `_SAVEIMAGE`, `_MEMIMAGE`, `_CLEARCOLOR`, `_FONT`, `_PALETTECOLOR`, `_COPYPALETTE`, `PCOPY`, `_MAPTRIANGLE`, `_SETALPHA`, `_PIXELSIZE`); freed handle = error 258 | pass |
| `_FULLSCREEN _STRETCH / _SQUAREPIXELS [, _SMOOTH], scr&` (shape kept, black bars), `_FULLSCREEN(scr&)`, `_SCALEDWIDTH(scr&)`, back with `_OFF`; Alt+Enter in an extra window; `_ALLOWFULLSCREEN _OFF, , scr&` | pass |
| `_WINDOWSIZELIMIT ..., scr&` (size hints), `_WINDOWHANDLE(0, scr&)` (= the X11 window), `_RESIZE ON, _SMOOTH, scr&` (smoothed when stretched) | pass |
| file drops per window (XDND): `_ACCEPTFILEDROP ON, scr&`, `_TOTALDROPPEDFILES(scr&)`, `_DROPPEDFILE$(1, scr&)`, `_FINISHDROP scr&`; the main window's list stays empty | pass |
| single-window program: mouse, keyboard unchanged | pass |
| console-only (`$CONSOLE:ONLY`) program using the keywords: handle 0 works, other handles = error 258, `_NEWSCREEN` = -1, `_MOUSESCREEN` = 1 | pass |
| CUBES3: three windows, snap, same frame in all three, close box of one window frees it (`harness4.py`) | pass |
| `_TRANSPARENT` / opacity visual effect | not testable here (no compositor) |

Not tested yet: a real desktop with a window manager, Windows, macOS.

## What was changed

* `internal/c/libqb/src/glut-emu.cpp`, `libqb/include/glut-emu.h` - the extra windows (GLFW windows sharing the main
  OpenGL context), their input callbacks (keys, mouse, file drops, close box), Z order, click-to-raise, per-window
  icon, pointer, full screen, size limits, resize mode, smoothing and drawing.
* `internal/c/libqb/src/window-gui.cpp`, `window-console.cpp`, `libqb/include/window.h` - the keywords, screen
  handles (screen id <-> handle <-> the image it shows, error 258), the window keywords with a handle, per-window
  display and file drops, frame conversion for extra windows, console-only stubs.
* `internal/c/libqb.cpp` - `display()` refreshes extra windows with `_AUTODISPLAY` on (also while the main window
  uses `_DISPLAY`); `_DEST`/`_SOURCE` bind to a window; the image keywords accept screen handles; `_FREEIMAGE`
  refuses an image a screen shows; `INPUT`/`LINE INPUT`/`INPUT$` read `_SOURCE`'s window; `_ICON`/`_DISPLAYORDER`
  with a handle. `libqb/src/graphics.cpp` (`_MAPTRIANGLE`) and `parts/video/image/image.cpp` (`_SAVEIMAGE`) accept
  screen handles.
* `internal/c/libqb/src/keyboard.cpp`, `libqb/include/keyboard.h` - one keyboard state per window (buffers, held
  keys); key events are processed into the state of the window they came from; `INKEY$(scr&)`, `_KEYHIT(scr&)`,
  `_KEYDOWN(code&, scr&)`, `_KEYCLEAR ..., scr&`. Alt+Enter / Alt+F4 handling only for the main window's keys.
* `internal/c/libqb/src/mouse.cpp`, `libqb/include/mouse.h` - one mouse state (queue, last event, movement) per
  window, the mouse keywords with a handle, per-window pointer settings.
* `source/subs_functions/subs_functions.bas`, `syntax_highlighter_list.bas` - keyword registration and IDE colouring.
* `source/qb64pe.bas` - `_SCREENORDER` with a single array argument selects the array form, and the array must be LONG.
* `internal/source/` is **not** part of this branch: it is regenerated automatically after a merge to main. To
  try the new keywords from a checkout of this branch, build as usual (`./setup_lnx.sh`, `setup_win.cmd`,
  `setup_osx.command`), then rebuild the compiler from its BASIC source once:
  `./qb64pe -x source/qb64pe.bas -o qb64pe` (on Windows `qb64pe -x source\qb64pe.bas -o qb64pe_new.exe`, then
  replace `qb64pe.exe` with it, since a running EXE can't overwrite itself).
