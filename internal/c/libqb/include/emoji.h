//----------------------------------------------------------------------------------------------------------------------
// QB64-PE $EMOJI support
//
// Programs that use $EMOJI can put emoji in any string using UTF-8. PRINT, _PRINTSTRING and friends call the functions
// here to find these. Programs that do not use $EMOJI are linked to a stub that never finds anything (and does not have
// the emoji fonts), so all strings are plain code page 437 text as ever.
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// How to draw emoji that do not ask for a specific style
#define EMOJI_STYLE_COLOR 0 // using their own colors
#define EMOJI_STYLE_MONO 1  // using the current text color

/// @brief An emoji that was found in a string
struct EmojiMatch {
    uint32_t id;    // identifies the emoji and its style. Never zero
    size_t length;  // how many bytes (UTF-8) or codepoints (UTF-32) it takes up
    bool preferred; // false if this is a symbol that many regular fonts have too, and no emoji was explicitly asked for
};

/// @brief Returns true if the program uses $EMOJI
bool EmojiIsEnabled();

/// @brief Sets the default style. This is called by the program on startup
void EmojiSetDefaultStyle(int32_t style);

/// @brief Checks if a string starts with an emoji
bool EmojiMatchUTF8(const uint8_t *text, size_t length, EmojiMatch &match);
bool EmojiMatchUTF32(const char32_t *text, size_t length, EmojiMatch &match);

/// @brief Returns true if there is an emoji anywhere in the string
bool EmojiFindUTF8(const uint8_t *text, size_t length);

/// @brief Returns how many characters wide an emoji is when using a fixed width font (1 or 2)
int32_t EmojiCellCount(int32_t fontWidth, int32_t fontHeight);

/// @brief Returns how many pixels wide an emoji is
/// @param fontWidth The font width or zero if the font is not fixed width
int32_t EmojiPixelWidth(int32_t fontWidth, int32_t fontHeight);

/// @brief Renders an emoji to a box
/// @param foreground The BGRA text color. Alpha is ignored
/// @param smooth True to use anti-aliasing. All pixels are either transparent or opaque without it
/// @param pixels Receives width * height BGRA pixels with straight alpha
/// @return False on failure
bool EmojiRender(uint32_t id, int32_t width, int32_t height, uint32_t foreground, bool smooth, std::vector<uint32_t> &pixels);

/// @brief Draws an emoji to the current write page (graphics modes only) using the current colors and print mode
void EmojiDraw(uint32_t id, int32_t x, int32_t y, int32_t width, int32_t height, bool clip);

//----------------------------------------------------------------------------------------------------------------------
// Text mode (SCREEN 0) support
//
// Text screens only have a byte for the character and another one for the colors, so there is no space for emoji. These
// are kept in a separate buffer instead. The text screen itself gets placeholder characters, and an emoji only shows as
// long as those are there. That way anything that overwrites the text directly (e.g. POKE or _MEM) also gets rid of it.
//----------------------------------------------------------------------------------------------------------------------

// Placeholders for the first and second half of an emoji: a smiley, and a blank
#define EMOJI_CELL_FIRST 1
#define EMOJI_CELL_SECOND 255

// Returned by EmojiCellsGet() for the remaining half of an emoji that was partially overwritten
#define EMOJI_CELL_BROKEN 0xFFFFFFFFu

/// @brief Places an emoji on a text screen
/// @param screen The text screen. This is just an identifier
/// @param size The number of characters that fit on the screen
/// @param position The index of the character
/// @param cells The number of characters to occupy (1 or 2)
void EmojiCellsPut(const void *screen, size_t size, size_t position, uint32_t id, int32_t cells);

/// @brief Removes the emoji at a position. This is needed when regular text looks just like a placeholder
void EmojiCellsRemove(const void *screen, size_t position);

/// @brief Moves emoji within a text screen (scrolling)
void EmojiCellsMove(const void *screen, size_t to, size_t from, size_t count);

/// @brief Copies emoji from one text screen to another. `size` is the number of characters that fit on the destination
void EmojiCellsCopy(const void *toScreen, size_t size, size_t to, const void *fromScreen, size_t from, size_t count);

/// @brief Has to be called when the memory of a text screen is freed or cleared
void EmojiCellsForget(const void *screen);

/// @brief Gets everything that is needed to draw the emoji of a text screen
/// @param text The characters and attributes of the screen
/// @param cells Receives a value for each character. These are zero if there is no emoji. This is empty if there are none at all
void EmojiCellsGet(const uint8_t *text, int32_t columns, int32_t rows, std::vector<uint32_t> &cells);

/// @brief Renders one character cell. This works just like EmojiRender()
/// @param cell A value from EmojiCellsGet()
bool EmojiCellRender(uint32_t cell, int32_t fontWidth, int32_t fontHeight, uint32_t foreground, std::vector<uint32_t> &pixels);
