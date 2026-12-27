//----------------------------------------------------------------------------------------------------------------------
// QB64-PE Color Glyph Renderer
//
// Renders color glyphs from OpenType fonts using FreeType. Supported formats:
//   - COLR v1 (gradients, transforms and compositing)
//   - COLR v0 (flat layers)
//   - CBDT/CBLC and sbix (embedded PNG bitmaps)
//
// This only depends on FreeType so that it can be unit tested without the rest of libqb.
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include <cstdint>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H

namespace ColorGlyph {
    /// @brief A rendered color glyph
    struct Bitmap {
        int32_t width = 0;
        int32_t height = 0;
        int32_t left = 0;             // pixels from the pen position to the left edge of the bitmap
        int32_t top = 0;              // pixels from the baseline up to the top edge of the bitmap
        int32_t advance = 0;          // pixels to move the pen by
        bool usesForeground = false;  // true if any part of the glyph is painted using the foreground color
        std::vector<uint32_t> pixels; // BGRA pixels with straight (i.e. not pre-multiplied) alpha
    };

    /// @brief The space that the glyphs of a font need above and below the baseline, in font units
    struct LineExtents {
        int32_t unitsPerEm = 0; // zero if the font doesn't say anything about its size
        int32_t ascent = 0;
        int32_t descent = 0; // positive if it is below the baseline
    };

    LineExtents GetLineExtents(FT_Face face);

    /// @brief Returns true if the font has any color glyphs that we can render
    bool IsColorFont(FT_Face face);

    /// @brief Returns how much of the text color to use (0 - 255) in order to draw a BGRA pixel of a color glyph with just that color. Dark means more
    constexpr uint8_t InkFromColor(uint32_t pixel) {
        auto luminosity = ((pixel >> 16 & 255u) * 299u + (pixel >> 8 & 255u) * 587u + (pixel & 255u) * 114u) / 1000u;
        return uint8_t((pixel >> 24) * (255u - luminosity * 3u / 4u) / 255u);
    }

    /// @brief Renders a color glyph at the given size, positioned relative to the pen
    /// @param face A valid font face
    /// @param glyphIndex The glyph to render
    /// @param pixelsPerEm The size to render at
    /// @param foreground The BGRA color to use for the parts of the glyph that want the text color
    /// @param out The rendered glyph
    /// @return False if the glyph has no color data. `out` is not usable in that case
    bool Render(FT_Face face, FT_UInt glyphIndex, float pixelsPerEm, uint32_t foreground, Bitmap &out);

    /// @brief Renders a color glyph scaled to fit, and centered in, a box
    /// @return False if the glyph has no color data
    bool RenderToBox(FT_Face face, FT_UInt glyphIndex, int32_t width, int32_t height, uint32_t foreground, Bitmap &out);

    /// @brief Renders the plain outline of a glyph scaled to fit, and centered in, a box
    /// @param coverage Receives width * height coverage values (0 - 255)
    /// @return False if the glyph has no outline
    bool RenderOutlineToBox(FT_Face face, FT_UInt glyphIndex, int32_t width, int32_t height, std::vector<uint8_t> &coverage);
} // namespace ColorGlyph
