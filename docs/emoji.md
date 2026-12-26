# Emoji and color fonts

QB64-PE has two features for text with more than one color:

- **`$EMOJI`** adds emoji to `PRINT` and the other text statements, in every screen mode. It comes with a constant for
  every emoji, and with the fonts that are needed.
- **`_LOADFONT(..., "color")`** draws any color font in its own colors.

They are independent of each other. This document first describes how to use them, and then how they work.

![The gallery example](examples/emoji/gallery.png)

There are complete programs in [docs/examples/emoji](examples/emoji):

| Program | What it shows |
| :------ | :------------ |
| [hello.bas](examples/emoji/hello.bas) | The basics, in `SCREEN 0` |
| [gallery.bas](examples/emoji/gallery.bas) | Colors, skin tones, joined emoji, sizes and sprites (this is the picture above) |
| [color_fonts.bas](examples/emoji/color_fonts.bas) | A color font without `$EMOJI` |

## `$EMOJI`

```vb
$EMOJI
PRINT "Hello "; EMOJI_SMILEY
```

| Metacommand | What it does |
| :---------- | :----------- |
| `$EMOJI` | Emoji are drawn in color |
| `$EMOJI:COLOR` | The same |
| `$EMOJI:MONO` | Emoji are drawn as outlines in the current `COLOR` |

The metacommand applies to the whole program, no matter where it is. A plain `$EMOJI` (for example in an included file)
can be used together with one of the others, but `$EMOJI:COLOR` and `$EMOJI:MONO` can't be used in the same program.

A program that uses `$EMOJI` is about 6 MB larger, since the fonts are a part of it. It doesn't need any other files, and
emoji look the same on all systems. Programs that don't use `$EMOJI` don't change in any way.

### The constants

The names are `EMOJI_` followed by the [official name](https://unicode.org/emoji/charts/full-emoji-list.html), with
underscores: 🚀 *rocket* is `EMOJI_ROCKET`, 👍 *thumbs up* is `EMOJI_THUMBS_UP`, 🇯🇵 *flag: Japan* is `EMOJI_FLAG_JAPAN`. Many
also have the shorter name that chat programs use, like `EMOJI_SMILEY`. The complete list is in
[internal/support/emoji/emoji.bi](../internal/support/emoji/emoji.bi).

They are normal string constants that contain UTF-8. So they can be joined, compared, stored in variables and files, and
used in other `CONST`s. Emoji from anywhere else work as well, as long as they are UTF-8:

```vb
$EMOJI
greeting$ = "Good morning " + EMOJI_SUN + EMOJI_HOT_BEVERAGE
PRINT greeting$
PRINT _READFILE$("message.txt") ' emoji in this file show up too
```

`LEN` returns the number of bytes, usually 4 or more per emoji. Use `_PRINTWIDTH` to find out how much space one takes.

### Color or not

To choose the style of a single emoji, add one of these **directly after it, using `+`**:

| Constant | Style |
| :------- | :---- |
| `EMOJI_STYLE_COLOR` | Its own colors |
| `EMOJI_STYLE_MONO` | An outline in the current `COLOR` |

```vb
COLOR 12
PRINT EMOJI_RED_HEART                     ' in color
PRINT EMOJI_RED_HEART + EMOJI_STYLE_MONO  ' in color 12
```

> With `PRINT EMOJI_RED_HEART; EMOJI_STYLE_MONO` these are two separate texts, so this doesn't work.

### Skin tones and joined emoji

A skin tone goes directly after an emoji of a person or a hand:

```vb
PRINT EMOJI_THUMBS_UP + EMOJI_SKIN_TONE_MEDIUM
```

There are `EMOJI_SKIN_TONE_LIGHT`, `_MEDIUM_LIGHT`, `_MEDIUM`, `_MEDIUM_DARK` and `_DARK`. There are no constants for the
combinations since that would be thousands.

`EMOJI_JOINER` makes one emoji out of several. This only works for combinations that Unicode defines:

```vb
PRINT EMOJI_WOMAN + EMOJI_JOINER + EMOJI_LAPTOP                           ' a woman at a computer
PRINT EMOJI_WOMAN + EMOJI_SKIN_TONE_DARK + EMOJI_JOINER + EMOJI_LAPTOP    ' with a skin tone
```

A style goes at the very end, after all of these.

### Screen modes

| Screen | Color emoji | Mono emoji |
| :----- | :---------- | :--------- |
| 32-bit | All colors, blended with the background | Smooth |
| 256 colors, `SCREEN 13` | The closest colors of the palette | Yes |
| 16 colors, `SCREEN 7`, `8`, `9`, `12` | The closest colors of the palette | Yes |
| `SCREEN 0` | All colors, not just the 16 of the palette | Smooth |
| `SCREEN 1`, `2`, `10`, `11` | Drawn as mono, there aren't enough colors | Yes |

Emoji are as high as the current font. In the screen modes with characters of 8x8 pixels there isn't much space for
details. Use a larger font to make them more readable, for example `_FONT 16`.

### Position and width

An emoji is square. In a font with a fixed width it takes **two columns** if the characters are narrow, as in `_FONT 14`
and `_FONT 16`, and one if they are about as wide as high, as in `_FONT 8`. So text after it is still aligned to the
columns. An emoji that doesn't fit into the line goes to the next one. In other fonts the width is the same as the
height of the font.

These all know about emoji:

| Statement | Notes |
| :-------- | :---- |
| `PRINT`, `PRINT USING`, `WRITE` | |
| `_PRINTSTRING`, `_PRINTWIDTH` | |
| `_UPRINTSTRING`, `_UPRINTWIDTH` | With every encoding |
| `_UCHARPOS` | All bytes or characters of an emoji have the same position |
| `_PRINTMODE` | All three modes. The background is what isn't covered by the emoji |

### `SCREEN 0`

A text screen only has a character and an attribute for every position, so there is no space for an emoji. QB64-PE keeps
these separately, and puts a placeholder into the text: `CHR$(1)` and then `CHR$(255)`. That is what `SCREEN(row, column)`
and `_MEMIMAGE` return.

An emoji moves together with its text when the screen scrolls, and `PCOPY`, `_COPYIMAGE` and `_PUTIMAGE` copy it too. It is
gone as soon as something else is printed over either half of it. Changing the attribute, by `POKE` or `_MEMPUT`, keeps it.

### The console

`$CONSOLE` output is UTF-8 with `$EMOJI`, and the terminal draws the emoji. Whether they are in color depends on the
terminal. On Windows, use Windows Terminal: the old console window doesn't have color emoji.

### What changes for other text

QB64-PE prints one character of [code page 437](https://en.wikipedia.org/wiki/Code_page_437) for every byte, and this is
still true with `$EMOJI` for everything except for emoji. In particular `PRINT "é"` in UTF-8 still shows two characters. A
text in code page 437 that happens to contain the bytes of an emoji would show that emoji. This needs something like
`≡ƒÿâ`, so it is very unlikely in a real text.

Some emoji are normal characters that are only an emoji if the selector U+FE0F follows, like ❤ or the digits in keycaps.
The constants include it where it is needed. A plain digit, `#`, `*`, `©` or `®` is always text.

## Color fonts

```vb
SCREEN _NEWIMAGE(800, 600, 32)
f& = _LOADFONT("SomeColorFont.ttf", 64, "color")
_FONT f&
PRINT "Colorful!"
```

`"color"` can be combined with the other options, like `"monospace, color"` or `"memory, color"`. It has no effect on fonts
without colors. Without the option such a font is drawn in the text color as before.

| Format | Supported | Examples |
| :----- | :-------: | :------- |
| COLR version 1 (gradients) | ✅ | Noto Color Emoji, many of the color fonts on Google Fonts |
| COLR version 0 (flat colors) | ✅ | Segoe UI Emoji, Twemoji Mozilla |
| CBDT (bitmaps) | ✅ | The older Noto Color Emoji that is a part of most Linux distributions |
| sbix (bitmaps) | ✅ | Apple Color Emoji |
| SVG | ❌ | This would need a complete SVG renderer. Most of these fonts are also available as COLR |

Things to know:

- Parts of a glyph can use the text color. These follow `COLOR`.
- The size includes the space above and below the letters, so that nothing is cut off. The same font can be a bit smaller
  than without `"color"`.
- Only `_UPRINTSTRING` can print characters that are not in code page 437, which includes all emoji. `$EMOJI` isn't needed
  for it. If the program has `$EMOJI`, then emoji always come from the built-in font.
- Ligatures are used in color fonts, for flags and the like. This reads the OpenType table for it (GSUB). Apple Color Emoji
  only has Apple's own table (morx), so there the parts of a joined emoji are drawn one after the other.
- In QB64-PE a number like `&HFE0F` is negative. Write `&HFE0F~&` when making UTF-32 text with `MKL$`.
- Glyphs with colors need a screen with at least 16 colors. On `SCREEN 0`, and on screens with fewer colors, the text color
  is used.
- In a font with bitmaps, characters that have only an outline are blank. FreeType ignores outlines in such fonts.
- The first palette of the font is used.

## How it works

The rest of this is for people who work on QB64-PE.

### Files

| Path | Contents |
| :--- | :------- |
| `internal/support/emoji/generate_emoji.py` | Creates everything that depends on the Unicode version |
| `internal/support/emoji/emoji.bi` | The constants (generated) |
| `internal/support/emoji/*.ttf` | The fonts, see below |
| `internal/c/parts/video/font/color/color_glyph.cpp` | Draws color glyphs. Only depends on FreeType |
| `internal/c/parts/video/font/color/ligatures.cpp` | Reads the ligatures of a font. Only depends on FreeType |
| `internal/c/parts/video/font/color/png_shim.cpp` | Lets FreeType use `stb_image` for bitmaps, instead of libpng |
| `internal/c/parts/video/font/emoji/emoji_parser.cpp` | Finds emoji in text. No dependencies |
| `internal/c/parts/video/font/emoji/emoji_data.h` | Which characters are emoji (generated) |
| `internal/c/parts/video/font/emoji/emoji_fonts.cpp` | Embeds the fonts using `.incbin` |
| `internal/c/parts/video/font/emoji/emoji.cpp` | Draws and caches emoji, and keeps track of those on text screens |
| `internal/c/parts/video/font/emoji/stub_emoji.cpp` | Replaces all of `emoji/` in programs without `$EMOJI` |
| `internal/c/libqb/include/emoji.h` | What the rest of libqb uses |

### From the metacommand to the program

1. The prepass of `source/qb64pe.bas` finds `$EMOJI`, and recompiles with `emoji.bi` as an
   [automatic include](auto-including.md). The constants are only there if the metacommand is.
2. The compiler passes `DEP_EMOJI=y` to `make`, which implies `DEP_FONT=y`. This selects `emoji.o` and the fonts instead of
   the stub, and the licenses of the fonts for `-f:GenerateLicenseFile`. libqb itself is the same in both cases: it asks
   `EmojiIsEnabled()`.
3. For `$EMOJI:MONO` the compiler adds `EmojiSetDefaultStyle(EMOJI_STYLE_MONO)` to the start of the program.

### Finding emoji

The parser follows [UTS #51](https://www.unicode.org/reports/tr51/), and always takes the longest possible sequence. Text
goes through these steps:

- `EmojiMatchUTF8` returns an id and a length. The id stands for the sequence and its style.
- `EmojiCellCount` and `EmojiPixelWidth` say how much space it takes.
- `EmojiDraw` draws it to the current page using the rules of the screen mode.

A selector says how to draw an emoji. U+FE0E is mono and U+FE0F is color. But U+FE0F is also a normal part of some emoji:
❤️ is U+2764 U+FE0F. If that would count as a request for color, then `$EMOJI:MONO` had no effect on it. So the first
U+FE0F after a character that is text by default is ignored, and a second one means color.

### Drawing

`ColorGlyph` uses FreeType's API for COLR and does the painting itself, with floating point colors: solid colors, linear,
radial and sweep gradients, all transformations, clipping and all blend modes. A nesting limit protects it from
malicious fonts. Bitmaps are scaled down from the next larger size.

If the mono font doesn't have an emoji then a simpler one is used (without a skin tone, or only the first one of several).
If there is none, the outline is made from the brightness of the color version.

On screens without blending a pixel can only be on or off. The outlines of small emoji are thinner than a pixel, so instead
of a fixed limit of 50% this chooses as many pixels as the outline would cover.

### Text screens

`EmojiCells...` stores one value for every cell of a text page. The display thread reads these when it draws the screen,
so they are protected by a mutex. An emoji is valid only as long as its placeholders are still in the text. That is why
code that writes to the text memory directly doesn't need to know about emoji.

### The fonts

| File | Source | Changes |
| :--- | :----- | :------ |
| `NotoColorEmoji-COLRv1.ttf` | [Noto Color Emoji](https://github.com/googlefonts/noto-emoji) | None |
| `NotoEmoji-Mono.ttf` | [Noto Emoji](https://github.com/google/fonts/tree/main/ofl/notoemoji) | Fixed to a medium weight |

Both use the SIL Open Font License 1.1. It allows embedding them into any program, including commercial ones, and doesn't
affect the license of the program. It does ask for its text to be distributed too, see
[licenses/license_noto_emoji.txt](../licenses/license_noto_emoji.txt). `-f:GenerateLicenseFile=true` includes it.

### Updating to a new version of Unicode

1. Change the versions, URLs and hashes at the top of `internal/support/emoji/generate_emoji.py`.
2. Run `uv run internal/support/emoji/generate_emoji.py`. [uv](https://docs.astral.sh/uv/) installs the Python packages that
   it needs. The script stops if a download doesn't match its hash.
3. Look at the changes of `emoji.bi`. Constants should not disappear, since programs use them.
4. Build and run the tests. `emoji_test` checks that every constant has a glyph.

### Tests

| Test | What it checks |
| :--- | :------------- |
| `tests/c/emoji.cpp` | The parser (including invalid text), the constants and the fonts |
| `tests/c/color_glyph.cpp` | All formats, ligatures, and thousands of damaged fonts |
| `tests/compile_tests/emoji` | Programs that draw emoji and color fonts in all screen modes and look at the pixels |
| `tests/fonts/make_color_fonts.py` | Creates the small fonts for these tests |
