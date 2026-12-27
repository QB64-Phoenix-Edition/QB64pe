//----------------------------------------------------------------------------------------------------------------------
// QB64-PE emoji renderer
//
// Picks the font that an emoji is drawn with from a list of fonts, and draws and caches it.
//
// This only depends on FreeType so that it can be unit tested without the rest of libqb. It is not thread safe.
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include "../color/ligatures.h"
#include "emoji_parser.h"

#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H

namespace Emoji {
    /// @brief A font that emoji can be drawn with
    struct FontRef {
        FT_Face face;
        const ColorGlyph::Ligatures *ligatures;
        uint32_t id;  // has to be unique for as long as the renderer exists, even if the font is freed
        bool isColor; // draw it using its own colors?
    };

    class Renderer {
      public:
        /// @brief Returns a value that stands for a sequence and its style. Never zero
        uint32_t GetId(const Sequence &sequence);

        /// @brief Returns the same emoji, but in the text style
        static uint32_t AsText(uint32_t id);

        /// @brief Selects the font to draw an emoji with
        /// @param fonts The font of the text, followed by its fallbacks
        /// @param glyph Receives the glyph index
        /// @return The index of the font, or a negative number if none of the fonts has the emoji
        int32_t SelectFont(uint32_t id, std::span<const FontRef> fonts, FT_UInt &glyph) const;

        /// @brief Renders an emoji, scaled to fit into a box. It is an empty rectangle if none of the fonts has it
        /// @param foreground The BGRA text color. Alpha is ignored
        /// @param smooth True to use anti-aliasing. All pixels are either transparent or opaque without it
        /// @param pixels Receives width * height BGRA pixels with straight alpha
        /// @return False if the arguments are not valid
        bool Render(uint32_t id, std::span<const FontRef> fonts, int32_t width, int32_t height, uint32_t foreground, bool smooth,
                    std::vector<uint32_t> &pixels);

      private:
        /// @brief A rendered emoji. This has coverage if it uses the text color, and pixels otherwise
        struct Image {
            std::vector<uint32_t> pixels;
            std::vector<uint8_t> coverage;
            bool usesForeground = false; // true if some of the pixels have the text color
            uint32_t foreground = 0;
        };
        using Key = std::tuple<uint32_t, FT_UInt, bool, int32_t, int32_t>; // font, glyph, text style, width, height

        const Image &GetImage(const FontRef &font, FT_UInt glyph, bool asText, int32_t width, int32_t height, uint32_t foreground);

        std::vector<std::u32string> sequences_;
        std::map<std::u32string, uint32_t> indexes_;
        std::map<Key, Image> cache_;
        size_t cachedPixels_ = 0;
    };
} // namespace Emoji
