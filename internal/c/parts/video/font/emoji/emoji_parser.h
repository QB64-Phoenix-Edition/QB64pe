//----------------------------------------------------------------------------------------------------------------------
// QB64-PE emoji parser
//
// Finds emoji in UTF-8 and UTF-32 strings, following the definitions of Unicode Technical Standard #51:
// https://www.unicode.org/reports/tr51/
//
// This has no dependencies so that it can be unit tested without the rest of libqb.
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace Emoji {
    enum class Style : uint8_t { Default, Text, Color };

    struct Sequence {
        std::u32string codepoints; // without variation selectors
        Style style = Style::Default;
        bool preferred = false; // see EmojiMatch
        size_t length = 0;      // in bytes or codepoints, depending on the input
    };

    inline constexpr char32_t TextSelector = 0xFE0Eu;
    inline constexpr char32_t ColorSelector = 0xFE0Fu;
    inline constexpr char32_t Joiner = 0x200Du;

    bool IsEmoji(char32_t cp);
    bool IsColorByDefault(char32_t cp);
    bool IsSkinTone(char32_t cp);

    /// @brief Checks if a string starts with an emoji. Joined emoji and the like are always matched as a whole
    bool ParseUTF8(const uint8_t *text, size_t length, Sequence &out);
    bool ParseUTF32(const char32_t *text, size_t length, Sequence &out);
} // namespace Emoji
