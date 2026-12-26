//----------------------------------------------------------------------------------------------------------------------
// QB64-PE OpenType ligature support
//
// Emoji such as flags, families and skin tones are sequences of codepoints that a font combines into a single glyph
// using the ligature lookups of its GSUB table. This reads just those, since a full text shaper is not needed for it.
//
// This only depends on FreeType so that it can be unit tested without the rest of libqb.
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H

namespace ColorGlyph {
    /// @brief A glyph together with the range of codepoints that it was made from
    struct ShapedGlyph {
        FT_UInt index = 0;   // glyph index (zero if the font has no such glyph)
        size_t first = 0;    // position of the first codepoint
        size_t count = 0;    // number of codepoints (more than one if the glyph is a ligature)
        bool ligated = false; // true if the glyph is the result of a ligature
    };

    class Ligatures {
      public:
        /// @brief Reads the ligatures of a font. A font without any is not an error
        void Load(FT_Face face);

        bool Empty() const {
            return lookups_.empty();
        }

        /// @brief Converts codepoints to glyphs and combines them where the font asks for it.
        /// Variation selectors do not produce any glyph. They are counted as a part of the glyph before them.
        std::vector<ShapedGlyph> Shape(FT_Face face, const char32_t *codepoints, size_t count) const;

      private:
        struct Ligature {
            std::vector<uint16_t> components; // the glyphs that have to follow the first one
            uint16_t glyph;
        };
        using Lookup = std::unordered_map<uint16_t, std::vector<Ligature>>;

        std::vector<Lookup> lookups_;
    };
} // namespace ColorGlyph
