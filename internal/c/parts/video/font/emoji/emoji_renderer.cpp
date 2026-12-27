//----------------------------------------------------------------------------------------------------------------------
// QB64-PE emoji renderer
//----------------------------------------------------------------------------------------------------------------------

#include "emoji_renderer.h"

#include "../color/color_glyph.h"

#include <algorithm>

namespace Emoji {
    namespace {
        // The style and whether an emoji was asked for are a part of the id. The rest is the index of the sequence plus one
        constexpr uint32_t StyleShift = 28;
        constexpr uint32_t StyleMask = 3u << StyleShift;
        constexpr uint32_t PreferredFlag = 1u << 30;
        constexpr uint32_t IndexMask = (1u << StyleShift) - 1;

        constexpr size_t MaxCachedPixels = 16 * 1024 * 1024;

        constexpr uint32_t Alpha(uint32_t pixel) {
            return pixel >> 24;
        }

        constexpr uint32_t WithAlpha(uint32_t pixel, uint32_t alpha) {
            return (pixel & 0xFFFFFFu) | (alpha << 24);
        }

        /// @brief Finds the lowest coverage that should be drawn if pixels can only be on or off. The lines of small outlines are thinner than a pixel and would
        /// disappear with a fixed limit of one half. So this selects as many pixels as the outline has ink.
        uint32_t FindThreshold(const std::vector<uint8_t> &coverage) {
            uint32_t histogram[256] = {};
            uint64_t ink = 0;
            for (auto value : coverage) {
                histogram[value]++;
                ink += value;
            }

            uint64_t count = 0;
            uint32_t threshold = 255;
            for (; threshold > 48; threshold--) {
                count += histogram[threshold];
                if (count * 255 >= ink)
                    break;
            }
            return std::min(threshold, 128u);
        }

        /// @brief Returns the glyph for exactly this sequence, or zero
        FT_UInt FindExact(const FontRef &font, const std::u32string &codepoints) {
            if (!font.face)
                return 0; // the built-in fonts do not have a face

            auto glyphs = font.ligatures->Shape(font.face, codepoints.data(), codepoints.size());
            return glyphs.size() == 1 ? glyphs[0].index : 0;
        }

        /// @brief Returns the closest glyph for a sequence, e.g. a person without the skin tone or the first emoji of a joined one
        FT_UInt FindSimilar(const FontRef &font, const std::u32string &codepoints) {
            std::u32string simple;
            for (auto cp : codepoints) {
                if (!IsSkinTone(cp) || simple.empty())
                    simple += cp;
            }

            for (;;) {
                if (auto glyph = FindExact(font, simple))
                    return glyph;
                auto joiner = simple.rfind(Joiner);
                if (joiner == std::u32string::npos)
                    break;
                simple.resize(joiner);
            }

            return simple.size() > 1 ? FindExact(font, simple.substr(0, 1)) : 0;
        }

        /// @brief Makes an outline from a color glyph, where dark means more of the text color
        std::vector<uint8_t> CoverageFromColors(const std::vector<uint32_t> &pixels) {
            std::vector<uint8_t> coverage;
            coverage.reserve(pixels.size());
            for (auto pixel : pixels)
                coverage.push_back(ColorGlyph::InkFromColor(pixel));
            return coverage;
        }
    } // namespace

    uint32_t Renderer::GetId(const Sequence &sequence) {
        auto [entry, inserted] = indexes_.try_emplace(sequence.codepoints, uint32_t(sequences_.size()));
        if (inserted)
            sequences_.push_back(sequence.codepoints);

        return (uint32_t(sequence.style) << StyleShift) | (sequence.preferred ? PreferredFlag : 0) | (entry->second + 1);
    }

    uint32_t Renderer::AsText(uint32_t id) {
        return (id & ~StyleMask) | (uint32_t(Style::Text) << StyleShift);
    }

    int32_t Renderer::SelectFont(uint32_t id, std::span<const FontRef> fonts, FT_UInt &glyph) const {
        glyph = 0;
        auto index = (id & IndexMask) - 1;
        if (index >= sequences_.size())
            return -1;

        auto &codepoints = sequences_[index];
        auto style = Style((id & StyleMask) >> StyleShift);

        // Without a style the first font wins. The one exception is the font of the text. Many of these have a few symbols that look out of place next to
        // real emoji, so it comes last if an emoji was asked for.
        auto comesLast = [&](size_t i) { return i == 0 && (id & PreferredFlag) && !fonts[i].isColor; };
        auto hasStyle = [&](size_t i) { return style == Style::Default || fonts[i].isColor == (style == Style::Color); };

        for (auto [wantStyle, wantLast] : {std::pair(true, false), std::pair(false, false), std::pair(true, true), std::pair(false, true)}) {
            for (auto find : {FindExact, FindSimilar}) {
                for (size_t i = 0; i < fonts.size(); i++) {
                    if (hasStyle(i) == wantStyle && comesLast(i) == wantLast && (glyph = find(fonts[i], codepoints)))
                        return int32_t(i);
                }
            }
        }

        return -1;
    }

    const Renderer::Image &Renderer::GetImage(const FontRef &font, FT_UInt glyph, bool asText, int32_t width, int32_t height, uint32_t foreground) {
        Key key(font.id, glyph, asText, width, height);
        if (auto cached = cache_.find(key); cached != cache_.end()) {
            if (!cached->second.usesForeground || cached->second.foreground == foreground)
                return cached->second;
            cachedPixels_ -= size_t(width) * size_t(height);
            cache_.erase(cached);
        }

        Image image;
        ColorGlyph::Bitmap bitmap;

        if (asText) {
            if (!ColorGlyph::RenderOutlineToBox(font.face, glyph, width, height, image.coverage) &&
                ColorGlyph::RenderToBox(font.face, glyph, width, height, 0xFF000000u, bitmap))
                image.coverage = CoverageFromColors(bitmap.pixels);
        } else if (ColorGlyph::RenderToBox(font.face, glyph, width, height, foreground, bitmap)) {
            image.pixels = std::move(bitmap.pixels);
            image.usesForeground = bitmap.usesForeground;
            image.foreground = foreground;
        } else {
            ColorGlyph::RenderOutlineToBox(font.face, glyph, width, height, image.coverage); // not every glyph of a color font has colors
        }

        if (image.pixels.empty() && image.coverage.empty())
            image.coverage.resize(size_t(width) * size_t(height)); // a blank glyph

        cachedPixels_ += size_t(width) * size_t(height);
        if (cachedPixels_ > MaxCachedPixels) {
            cache_.clear();
            cachedPixels_ = size_t(width) * size_t(height);
        }

        return cache_[key] = std::move(image);
    }

    bool Renderer::Render(uint32_t id, std::span<const FontRef> fonts, int32_t width, int32_t height, uint32_t foreground, bool smooth,
                          std::vector<uint32_t> &pixels) {
        if (width < 1 || height < 1 || (id & IndexMask) - 1 >= sequences_.size())
            return false;

        foreground = WithAlpha(foreground, 255);

        FT_UInt glyph;
        auto selected = SelectFont(id, fonts, glyph);
        if (selected < 0) {
            pixels.assign(size_t(width) * size_t(height), 0);
            auto left = width / 8, top = height / 8, right = width - 1 - left, bottom = height - 1 - top;
            for (auto y = top; y <= bottom; y++) {
                for (auto x = left; x <= right; x++) {
                    if (x == left || x == right || y == top || y == bottom)
                        pixels[size_t(y) * size_t(width) + size_t(x)] = foreground;
                }
            }
            return true;
        }

        auto &font = fonts[size_t(selected)];
        auto asText = !font.isColor || Style((id & StyleMask) >> StyleShift) == Style::Text;
        auto &image = GetImage(font, glyph, asText, width, height, foreground);
        auto hasCoverage = !image.coverage.empty();
        auto threshold = hasCoverage ? FindThreshold(image.coverage) : 128u;

        pixels.resize(size_t(width) * size_t(height));
        for (size_t i = 0; i < pixels.size(); i++) {
            auto pixel = hasCoverage ? WithAlpha(foreground, image.coverage[i]) : image.pixels[i];
            if (!smooth)
                pixel = Alpha(pixel) >= threshold ? WithAlpha(pixel, 255) : 0;
            pixels[i] = pixel;
        }

        return true;
    }
} // namespace Emoji
