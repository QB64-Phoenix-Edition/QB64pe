//----------------------------------------------------------------------------------------------------------------------
// QB64-PE emoji support
//
// Fonts that have a fallback list (see _FONTFALLBACK) can draw emoji in any string using UTF-8. PRINT, _PRINTSTRING and
// friends call the functions here to find these. All strings are plain code page 437 text with any other font.
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include <cstddef>
#include <cstdint>

struct img_struct;

/// @brief An emoji that was found in a string
struct EmojiMatch {
    uint32_t id;    // identifies the emoji and its style. Never zero
    size_t length;  // how many bytes (UTF-8) or codepoints (UTF-32) it takes up
    bool preferred; // false if this is a symbol that many regular fonts have too, and no emoji was explicitly asked for
};

/// @brief Returns true if text on this image can contain emoji. This is never the case for text screens
bool EmojiIsEnabled(const img_struct *im);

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

/// @brief Draws an emoji to the current write page (graphics modes only) using the current colors and print mode
/// @param qb64_fh The font whose fallback list is used
void EmojiDraw(int32_t qb64_fh, uint32_t id, int32_t x, int32_t y, int32_t width, int32_t height, bool clip);
