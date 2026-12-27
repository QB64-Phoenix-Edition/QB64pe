# Emoji and color fonts

QB64-PE has these features for emoji, and for text with more than one color:

- **`_FONTFALLBACK`** gives a font a list of other fonts. Characters that the font doesn't have come from these, so `PRINT`
  and the other text statements can mix normal text and emoji.
- **`_LOADFONT(..., "color")`** draws a font in its own colors.
- **`_LOADFONT("", ..., "systememoji")`** loads the emoji font of the operating system.
- **`_EMOJI_...`** constants, one for every emoji.

They are independent of each other. This document first describes how to use them, and then how they work.

![The gallery example](examples/emoji/gallery.png)

There are complete programs in [docs/examples/emoji](examples/emoji):

| Program | What it shows |
| :------ | :------------ |
| [hello.bas](examples/emoji/hello.bas) | The basics, using the emoji font of the system |
| [gallery.bas](examples/emoji/gallery.bas) | Colors, skin tones, joined emoji, sizes and sprites (this is the picture above) |
| [fallback.bas](examples/emoji/fallback.bas) | A TrueType font together with emoji |
| [color_fonts.bas](examples/emoji/color_fonts.bas) | A color font on its own |

## Quick start

```vb
SCREEN _NEWIMAGE(640, 400, 32)
emoji& = _LOADFONT("", 16, "systememoji, color")
IF emoji& THEN _FONTFALLBACK 16, emoji&
PRINT "Liftoff "; _EMOJI_ROCKET
```

## Which emoji font to use

| | The font of the system | A font that you ship |
| :-- | :-- | :-- |
| How | `_LOADFONT("", size&, "systememoji, color")` | `$EMBED`, or a file next to the program |
| Size | Nothing to ship | The font, about 5 MB for Noto Color Emoji |
| Looks | Different on every system, like the emoji of other programs there | The same everywhere |
| Always there | Windows and macOS. Most Linux desktops have one too, but servers and small installations often don't | Yes |
| New emoji | Depends on the age of the system | Depends on the font |

`_LOADFONT` returns 0 if the system doesn't have an emoji font, like for any other font that doesn't exist. The file name has
to be empty, anything else is an error.

| System | Font |
| :----- | :--- |
| Windows | Segoe UI Emoji |
| macOS | Apple Color Emoji |
| Linux | The first of Noto Color Emoji, Twemoji, JoyPixels, Noto Emoji and Symbola that is in one of the usual font folders |

QB64-PE comes with two fonts that can be used in any program, including commercial ones. They are in
[internal/support/emoji](../internal/support/emoji):

| File | Size | |
| :--- | ---: | :-- |
| `NotoColorEmoji-COLRv1.ttf` | 5 MB | In color |
| `NotoEmoji-Mono.ttf` | 0.9 MB | Outlines that use the current `COLOR` |

To make one of them a part of your program:

```vb
$EMBED:'./NotoColorEmoji-COLRv1.ttf','emoji'
emoji& = _LOADFONT(_EMBEDDED$("emoji"), 16, "memory, color")
```

> A path in `$EMBED` is only relative to the source file if it starts with `./`.

Their license is the SIL Open Font License 1.1. It doesn't affect the license of your program, but it does ask for its text
to be distributed too: see [licenses/license_noto_emoji.txt](../licenses/license_noto_emoji.txt).
`-f:GenerateLicenseFile=true` doesn't know about embedded fonts, so you have to add this one yourself.

## `_FONTFALLBACK`

```vb
_FONTFALLBACK fontHandle&, fallbackFontHandle&
_FONTFALLBACK fontHandle&, 0
```

The first one adds a font to the end of the fallback list of `fontHandle&`. The second one removes the whole list.

- `fontHandle&` can be any font, including the built-in ones: 8, 14 and 16.
- `fallbackFontHandle&` has to be a font from `_LOADFONT`.
- Adding a font again doesn't change anything. A font can't be its own fallback.
- The list belongs to the font, not to a screen. It works everywhere the font is used.
- The fallback lists of the fallbacks themselves are not used.
- `_FREEFONT` removes a font from all lists.

A font without a list works exactly as if `_FONTFALLBACK` didn't exist.

### What comes from the list

| Statement | Emoji | Other characters |
| :-------- | :---: | :--------------: |
| `PRINT`, `PRINT USING`, `WRITE` | ✅ | |
| `_PRINTSTRING`, `_PRINTWIDTH` | ✅ | |
| `_UPRINTSTRING`, `_UPRINTWIDTH`, `_UCHARPOS` with a UTF encoding | ✅ | ✅ |
| `_UPRINTSTRING`, `_UPRINTWIDTH`, `_UCHARPOS` without one | ✅ | |

`PRINT` shows one character of [code page 437](https://en.wikipedia.org/wiki/Code_page_437) for every byte. That is still true
for everything except for emoji, so `PRINT "é"` in UTF-8 still shows two characters. A text in code page 437 that happens to
contain the bytes of an emoji would show that emoji. This needs something like `≡ƒÿâ`, so it is very unlikely in a real text.

Emoji are as high as the font of the text, no matter which size the fallback font was loaded with. Other characters have the
size of the font they come from, and are on the same baseline as the rest of the text. So use the same size for these.

### Which font is used

1. An emoji comes from the first font of the list that has it.
2. A few symbols, like ♂ or ❤, are also in many normal fonts. These come from the font of the text, unless they are followed by
   the selector U+FE0F, which asks for an emoji. The constants include it.
3. If the font of the text is a color font, then its own emoji come first.
4. If no font has exactly this emoji then the closest one is used, for example the one without the skin tone.
5. An emoji that isn't in any font is an empty box.

### `SCREEN 0`

There are no emoji on text screens. Every byte is a character there, with or without a fallback list.

## The constants

The names are `_EMOJI_` followed by the [official name](https://unicode.org/emoji/charts/full-emoji-list.html), with
underscores: 🚀 *rocket* is `_EMOJI_ROCKET`, 👍 *thumbs up* is `_EMOJI_THUMBS_UP`, 🇯🇵 *flag: Japan* is `_EMOJI_FLAG_JAPAN`. Many
also have the shorter name that chat programs use, like `_EMOJI_SMILEY`. The complete list is in
[internal/support/emoji/emoji.bi](../internal/support/emoji/emoji.bi).

They are normal string constants that contain UTF-8. So they can be joined, compared, stored in variables and files, and
used in other `CONST`s. Emoji from anywhere else work as well, as long as they are UTF-8:

```vb
greeting$ = "Good morning " + _EMOJI_SUN + _EMOJI_HOT_BEVERAGE
PRINT greeting$
PRINT _READFILE$("message.txt") ' emoji in this file show up too
```

`LEN` returns the number of bytes, usually 4 or more per emoji. Use `_PRINTWIDTH` to find out how much space one takes.

The constants alone don't make a program any larger, and programs that don't use them don't take longer to compile.

### Color or not

Add one of these **directly after an emoji, using `+`**, to choose its style:

| Constant | Style |
| :------- | :---- |
| `_EMOJI_STYLE_COLOR` | Its own colors. Uses the first font that was loaded with `"color"` |
| `_EMOJI_STYLE_MONO` | The current `COLOR`. Uses the first font that was loaded without it |

```vb
_FONTFALLBACK 16, colorFont&
_FONTFALLBACK 16, monoFont&
COLOR _RGB32(255, 0, 0)
PRINT _EMOJI_RED_HEART                      ' from colorFont&
PRINT _EMOJI_RED_HEART + _EMOJI_STYLE_MONO  ' from monoFont&, in red
```

The second font isn't necessary: if all fonts are in color, then `_EMOJI_STYLE_MONO` makes an image in the current `COLOR` from
one of these. An actual outline font like `NotoEmoji-Mono.ttf` looks better.

> With `PRINT _EMOJI_RED_HEART; _EMOJI_STYLE_MONO` these are two separate texts, so this doesn't work.

### Skin tones and joined emoji

A skin tone goes directly after an emoji of a person or a hand:

```vb
PRINT _EMOJI_THUMBS_UP + _EMOJI_SKIN_TONE_MEDIUM
```

There are `_EMOJI_SKIN_TONE_LIGHT`, `_MEDIUM_LIGHT`, `_MEDIUM`, `_MEDIUM_DARK` and `_DARK`. There are no constants for the
combinations since that would be thousands.

`_EMOJI_JOINER` makes one emoji out of several. This only works for combinations that Unicode defines:

```vb
PRINT _EMOJI_WOMAN + _EMOJI_JOINER + _EMOJI_LAPTOP                            ' a woman at a computer
PRINT _EMOJI_WOMAN + _EMOJI_SKIN_TONE_DARK + _EMOJI_JOINER + _EMOJI_LAPTOP    ' with a skin tone
```

A style goes at the very end, after all of these.

## Screen modes

| Screen | Color emoji | Mono emoji |
| :----- | :---------- | :--------- |
| 32-bit | All colors, blended with the background | Smooth |
| 256 colors, `SCREEN 13` | The closest colors of the palette | Yes |
| 16 colors, `SCREEN 7`, `8`, `9`, `12` | The closest colors of the palette | Yes |
| `SCREEN 1`, `2`, `10`, `11` | Drawn as mono, there aren't enough colors | Yes |
| `SCREEN 0` | No | No |

In the screen modes with characters of 8x8 pixels there isn't much space for details. Use a larger font to make emoji more
readable, for example `_FONT 16`.

## Position and width

An emoji is square. In a font with a fixed width it takes **two columns** if the characters are narrow, as in `_FONT 14`
and `_FONT 16`, and one if they are about as wide as high, as in `_FONT 8`. So text after it is still aligned to the
columns. An emoji that doesn't fit into the line goes to the next one. In other fonts the width is the same as the
height of the font.

All `_PRINTMODE`s work. The background is what isn't covered by the emoji.

## Color fonts

```vb
SCREEN _NEWIMAGE(800, 600, 32)
f& = _LOADFONT("SomeColorFont.ttf", 64, "color")
_FONT f&
PRINT "Colorful!"
```

`"color"` can be combined with the other options, like `"monospace, color"` or `"memory, color"`. It has no effect on fonts
without colors. Without the option everything is drawn in the text color. If a font only has the colors and no outlines, then
dark parts of a glyph get more of the text color than bright ones.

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
- A color font on its own can only print emoji with `_UPRINTSTRING`, because `PRINT` and `_PRINTSTRING` use code page 437.
  Add it to the fallback list of another font for these.
- Ligatures are used in color fonts, for flags and the like. This reads the OpenType table for it (GSUB). Apple Color Emoji
  only has Apple's own table (morx), so there the parts of a joined emoji are drawn one after the other.
- In QB64-PE a number like `&HFE0F` is negative. Write `&HFE0F~&` when making UTF-32 text with `MKL$`.
- Glyphs with colors need a graphics screen with at least 16 colors. The text color is used on all others.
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
| `internal/c/parts/video/font/font.cpp` | The fallback lists, and splitting text into parts that use a single font |
| `internal/c/parts/video/font/system_emoji.cpp` | Finds the emoji font of the system |
| `internal/c/parts/video/font/color/color_glyph.cpp` | Draws color glyphs. Only depends on FreeType |
| `internal/c/parts/video/font/color/ligatures.cpp` | Reads the ligatures of a font. Only depends on FreeType |
| `internal/c/parts/video/font/color/png_shim.cpp` | Lets FreeType use `stb_image` for bitmaps, instead of libpng |
| `internal/c/parts/video/font/emoji/emoji_parser.cpp` | Finds emoji in text. No dependencies |
| `internal/c/parts/video/font/emoji/emoji_data.h` | Which characters are emoji (generated) |
| `internal/c/parts/video/font/emoji/emoji_renderer.cpp` | Selects the font for an emoji, draws and caches it. Only depends on FreeType |
| `internal/c/libqb/include/emoji.h` | What the rest of libqb uses |

All of this is a part of the font library, so programs without `_LOADFONT` don't have it. `stub_font.cpp` replaces it there.

### The constants

The prepass of `source/qb64pe.bas` looks for `_EMOJI_` in the source code. If it finds any, it recompiles with `emoji.bi` as an
[automatic include](auto-including.md). That is why the constants don't cost anything in programs without them. `emoji.bi`
is one of the files that are allowed to define names with a leading underscore.

### Finding emoji

The parser follows [UTS #51](https://www.unicode.org/reports/tr51/), and always takes the longest possible sequence. Text
goes through these steps:

- `EmojiIsEnabled` says if the current font has a fallback list. If not, nothing else here is ever called.
- `EmojiMatchUTF8` returns an id and a length. The id stands for the sequence and its style.
- `EmojiCellCount` and `EmojiPixelWidth` say how much space it takes.
- `EmojiDraw` draws it to the current page using the rules of the screen mode.

A selector says how to draw an emoji. U+FE0E is mono and U+FE0F is color. But U+FE0F is also a normal part of some emoji:
❤️ is U+2764 U+FE0F. If that would count as a request for color, then these would ignore the order of the list. So the first
U+FE0F after a character that is text by default is ignored, and a second one means color.

### Drawing

`ColorGlyph` uses FreeType's API for COLR and does the painting itself, with floating point colors: solid colors, linear,
radial and sweep gradients, all transformations, clipping and all blend modes. A nesting limit protects it from
malicious fonts. Bitmaps are scaled down from the next larger size.

On screens without blending a pixel can only be on or off. The outlines of small emoji are thinner than a pixel, so instead
of a fixed limit of 50% this chooses as many pixels as the outline would cover.

The emoji font of the system is read from disk as needed, since Apple Color Emoji is larger than 100 MB.

### The fonts

| File | Source | Changes |
| :--- | :----- | :------ |
| `NotoColorEmoji-COLRv1.ttf` | [Noto Color Emoji](https://github.com/googlefonts/noto-emoji) | None |
| `NotoEmoji-Mono.ttf` | [Noto Emoji](https://github.com/google/fonts/tree/main/ofl/notoemoji) | Fixed to a medium weight |

### Updating to a new version of Unicode

1. Change the versions, URLs and hashes at the top of `internal/support/emoji/generate_emoji.py`.
2. Run `uv run internal/support/emoji/generate_emoji.py`. [uv](https://docs.astral.sh/uv/) installs the Python packages that
   it needs. The script stops if a download doesn't match its hash.
3. Look at the changes of `emoji.bi`. Constants should not disappear, since programs use them.
4. Build and run the tests. `emoji_test` checks that every constant has a glyph.

### Tests

| Test | What it checks |
| :--- | :------------- |
| `tests/c/emoji.cpp` | The parser (including invalid text), the constants, and how the font for an emoji is selected |
| `tests/c/color_glyph.cpp` | All formats, ligatures, and thousands of damaged fonts |
| `tests/compile_tests/emoji` | Programs that draw emoji and color fonts in all graphics modes and look at the pixels |
| `tests/example_tests.sh` | Compiles everything in `docs/examples` |
| `tests/fonts/make_color_fonts.py` | Creates the small fonts for these tests |
