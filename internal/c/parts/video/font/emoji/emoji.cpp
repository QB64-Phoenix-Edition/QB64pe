//----------------------------------------------------------------------------------------------------------------------
// QB64-PE $EMOJI support
//----------------------------------------------------------------------------------------------------------------------

#include "libqb-common.h"

#include "emoji.h"

#include "../color/color_glyph.h"
#include "../color/ligatures.h"
#include "emoji_fonts.h"
#include "emoji_parser.h"
#include "font.h"
#include "graphics.h"
#include "image.h"
#include "mutex.h"

#include <algorithm>
#include <map>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H

namespace {
    // The style is a part of the id. The rest is the index of the sequence plus one. The two highest bits are not used so that text cells have space for more
    constexpr uint32_t IdStyleShift = 28;
    constexpr uint32_t IdStyleMask = 3u << IdStyleShift;
    constexpr uint32_t IdIndexMask = (1u << IdStyleShift) - 1;

    // Text cells consist of an id together with these
    constexpr uint32_t CellSecondHalf = 1u << 30; // the right half of an emoji that is two characters wide
    constexpr uint32_t CellWide = 1u << 31;       // set for both halves of an emoji that is two characters wide

    constexpr size_t MaxCachedPixels = 16 * 1024 * 1024;

    class EmojiManager {
      public:
        EmojiManager() : mutex_(libqb_mutex_new()) {}

        ~EmojiManager() {
            if (library_)
                FT_Done_FreeType(library_); // this also frees the faces
            libqb_mutex_free(mutex_);
        }

        EmojiManager(const EmojiManager &) = delete;
        EmojiManager &operator=(const EmojiManager &) = delete;

        void SetDefaultStyle(int32_t style) {
            libqb_mutex_guard lock(mutex_);
            defaultStyle_ = style == EMOJI_STYLE_MONO ? Emoji::Style::Text : Emoji::Style::Color;
            cache_.clear();
            cachedPixels_ = 0;
        }

        /// @brief Returns the id for a sequence
        uint32_t GetId(const Emoji::Sequence &sequence) {
            libqb_mutex_guard lock(mutex_);

            auto [entry, inserted] = indexes_.try_emplace(sequence.codepoints, uint32_t(sequences_.size()));
            if (inserted)
                sequences_.push_back(sequence.codepoints);

            return (uint32_t(sequence.style) << IdStyleShift) | (entry->second + 1);
        }

        bool Render(uint32_t id, int32_t width, int32_t height, uint32_t foreground, bool smooth, std::vector<uint32_t> &pixels) {
            libqb_mutex_guard lock(mutex_);

            auto image = GetImage(id, width, height);
            if (!image)
                return false;

            auto threshold = image->coverage.empty() ? 128u : FindThreshold(image->coverage);
            pixels.resize(image->coverage.empty() ? image->pixels.size() : image->coverage.size());
            for (size_t i = 0; i < pixels.size(); i++) {
                auto pixel = image->coverage.empty() ? image->pixels[i] : image_set_bgra_alpha(foreground, image->coverage[i]);
                if (!smooth)
                    pixel = image_get_bgra_alpha(pixel) >= threshold ? image_set_bgra_alpha(pixel, 255) : 0;
                pixels[i] = pixel;
            }

            return true;
        }

        // ---- Text mode ----

        void PutCells(const void *screen, size_t size, size_t position, uint32_t id, int32_t cells) {
            libqb_mutex_guard lock(mutex_);

            auto &buffer = screens_[screen];
            buffer.resize(size);
            if (position + size_t(cells) > size)
                return;
            buffer[position] = cells > 1 ? id | CellWide : id;
            if (cells > 1)
                buffer[position + 1] = id | CellWide | CellSecondHalf;
        }

        void RemoveCell(const void *screen, size_t position) {
            libqb_mutex_guard lock(mutex_);

            if (auto buffer = FindScreen(screen); buffer && position < buffer->size())
                (*buffer)[position] = 0;
        }

        void MoveCells(const void *screen, size_t to, size_t from, size_t count) {
            libqb_mutex_guard lock(mutex_);

            auto buffer = FindScreen(screen);
            if (!buffer || to + count > buffer->size() || from + count > buffer->size())
                return;
            auto data = buffer->begin();
            if (to < from)
                std::copy(data + ptrdiff_t(from), data + ptrdiff_t(from + count), data + ptrdiff_t(to));
            else
                std::copy_backward(data + ptrdiff_t(from), data + ptrdiff_t(from + count), data + ptrdiff_t(to + count));
        }

        void CopyCells(const void *toScreen, size_t size, size_t to, const void *fromScreen, size_t from, size_t count) {
            libqb_mutex_guard lock(mutex_);

            auto source = FindScreen(fromScreen);
            auto target = FindScreen(toScreen);
            if (!source && !target)
                return;
            if (!target) {
                target = &screens_[toScreen];
                source = FindScreen(fromScreen); // the line above may have moved it
            }
            target->resize(size);
            for (size_t i = 0; i < count && to + i < size; i++)
                (*target)[to + i] = source && from + i < source->size() ? (*source)[from + i] : 0;
        }

        void ForgetScreen(const void *screen) {
            libqb_mutex_guard lock(mutex_);

            screens_.erase(screen);
        }

        void GetCells(const uint8_t *text, int32_t columns, int32_t rows, std::vector<uint32_t> &cells) {
            cells.clear();

            libqb_mutex_guard lock(mutex_);

            auto buffer = FindScreen(text);
            if (!buffer || buffer->size() != size_t(columns) * size_t(rows))
                return;

            // Returns the emoji of a cell if its placeholder is still there
            auto getValid = [&](size_t i) {
                auto cell = (*buffer)[i];
                return cell && text[i * 2] == (cell & CellSecondHalf ? EMOJI_CELL_SECOND : EMOJI_CELL_FIRST) ? cell : 0u;
            };

            cells.resize(buffer->size());
            for (size_t i = 0; i < cells.size(); i++) {
                auto cell = getValid(i);
                if (cell & CellWide) {
                    auto column = i % size_t(columns);
                    auto isSecond = (cell & CellSecondHalf) != 0;
                    auto hasOther = isSecond ? column > 0 && getValid(i - 1) == (cell & ~CellSecondHalf)
                                             : column + 1 < size_t(columns) && getValid(i + 1) == (cell | CellSecondHalf);
                    if (!hasOther)
                        cell = EMOJI_CELL_BROKEN;
                }
                cells[i] = cell;
            }
        }

      private:
        /// @brief A rendered emoji. This has coverage if it uses the text color, and pixels otherwise
        struct Image {
            std::vector<uint32_t> pixels;
            std::vector<uint8_t> coverage;
        };

        struct Font {
            FT_Face face = nullptr;
            ColorGlyph::Ligatures ligatures;
        };

        /// @brief Finds the lowest coverage that should be drawn if pixels can only be on or off. The lines of small outlines are thinner than a pixel and would
        /// disappear with a fixed limit of one half. So this selects as many pixels as the outline has ink.
        static uint32_t FindThreshold(const std::vector<uint8_t> &coverage) {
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

        std::vector<uint32_t> *FindScreen(const void *screen) {
            auto entry = screens_.find(screen);
            return entry == screens_.end() ? nullptr : &entry->second;
        }

        bool LoadFonts() {
            if (library_)
                return colorFont_.face && textFont_.face;

            if (FT_Init_FreeType(&library_)) {
                library_ = nullptr;
                image_log_error("Failed to initialize FreeType for emoji");
                return false;
            }

            auto load = [&](std::span<const uint8_t> data, Font &font) {
                if (FT_New_Memory_Face(library_, data.data(), FT_Long(data.size()), 0, &font.face)) {
                    font.face = nullptr;
                    image_log_error("Failed to load emoji font");
                    return;
                }
                font.ligatures.Load(font.face);
            };
            load(Emoji::GetColorFont(), colorFont_);
            load(Emoji::GetTextFont(), textFont_);

            return colorFont_.face && textFont_.face;
        }

        /// @brief Finds the glyph for a sequence
        /// @return The glyph index or zero. If the font does not have a glyph for exactly that sequence then this returns the closest one, e.g. a person
        /// without the skin tone or the first emoji of a joined one.
        static FT_UInt FindGlyph(const Font &font, const std::u32string &codepoints) {
            auto shape = [&](const std::u32string &s) -> FT_UInt {
                auto glyphs = font.ligatures.Shape(font.face, s.data(), s.size());
                return glyphs.size() == 1 ? glyphs[0].index : 0;
            };

            if (auto glyph = shape(codepoints))
                return glyph;

            std::u32string simple;
            for (auto cp : codepoints) {
                if (!Emoji::IsSkinTone(cp) || simple.empty())
                    simple += cp;
            }

            for (;;) {
                if (auto glyph = shape(simple))
                    return glyph;
                auto joiner = simple.rfind(Emoji::Joiner);
                if (joiner == std::u32string::npos)
                    break;
                simple.resize(joiner);
            }

            return simple.size() > 1 ? shape(simple.substr(0, 1)) : 0;
        }

        const Image *GetImage(uint32_t id, int32_t width, int32_t height) {
            auto index = (id & IdIndexMask) - 1;
            if (index >= sequences_.size() || width < 1 || height < 1 || !LoadFonts())
                return nullptr;

            auto style = Emoji::Style((id & IdStyleMask) >> IdStyleShift);
            if (style == Emoji::Style::Default)
                style = defaultStyle_;

            auto key = std::make_tuple(index, style, width, height);
            if (auto cached = cache_.find(key); cached != cache_.end())
                return &cached->second;

            Image image;
            auto &codepoints = sequences_[index];

            if (style == Emoji::Style::Text) {
                auto glyph = FindGlyph(textFont_, codepoints);
                if (glyph)
                    ColorGlyph::RenderOutlineToBox(textFont_.face, glyph, width, height, image.coverage);
            }

            if (image.coverage.empty()) {
                ColorGlyph::Bitmap bitmap;
                auto glyph = FindGlyph(colorFont_, codepoints);
                if (!glyph || !ColorGlyph::RenderToBox(colorFont_.face, glyph, width, height, 0xFF000000u, bitmap)) {
                    image_log_warn("No glyph for emoji U+%lX", (unsigned long)codepoints[0]);
                    bitmap.pixels.assign(size_t(width) * size_t(height), 0);
                }

                if (style == Emoji::Style::Text) {
                    // The monochrome font is missing some of the newer emoji. Make one from the color version, where dark means more of the text color
                    for (auto pixel : bitmap.pixels) {
                        auto luminosity = (image_get_bgra_red(pixel) * 299u + image_get_bgra_green(pixel) * 587u + image_get_bgra_blue(pixel) * 114u) / 1000u;
                        image.coverage.push_back(uint8_t(image_get_bgra_alpha(pixel) * (255u - luminosity * 3u / 4u) / 255u));
                    }
                } else {
                    image.pixels = std::move(bitmap.pixels);
                }
            }

            cachedPixels_ += size_t(width) * size_t(height);
            if (cachedPixels_ > MaxCachedPixels) {
                cache_.clear();
                cachedPixels_ = size_t(width) * size_t(height);
            }

            return &(cache_[key] = std::move(image));
        }

        libqb_mutex *mutex_; // the text screen is drawn by another thread
        FT_Library library_ = nullptr;
        Font colorFont_, textFont_;
        Emoji::Style defaultStyle_ = Emoji::Style::Color;

        std::vector<std::u32string> sequences_;
        std::map<std::u32string, uint32_t> indexes_;
        std::map<std::tuple<uint32_t, Emoji::Style, int32_t, int32_t>, Image> cache_;
        size_t cachedPixels_ = 0;
        std::unordered_map<const void *, std::vector<uint32_t>> screens_;
    };

    EmojiManager &GetManager() {
        // This is never destroyed since the display thread might still be using it on exit
        static auto manager = new EmojiManager;
        return *manager;
    }

    void FillMatch(const Emoji::Sequence &sequence, EmojiMatch &match) {
        match.id = GetManager().GetId(sequence);
        match.length = sequence.length;
        match.preferred = sequence.preferred;
    }

    /// @brief True if an UTF-8 string starting with this byte can be an emoji. This is just for speed
    inline bool CanStartEmoji(uint8_t byte) {
        return byte >= 0xC2 || (byte >= '0' && byte <= '9') || byte == '#' || byte == '*';
    }
} // namespace

bool EmojiIsEnabled() {
    return true;
}

void EmojiSetDefaultStyle(int32_t style) {
    GetManager().SetDefaultStyle(style);
}

bool EmojiMatchUTF8(const uint8_t *text, size_t length, EmojiMatch &match) {
    Emoji::Sequence sequence;
    if (!length || !CanStartEmoji(text[0]) || !Emoji::ParseUTF8(text, length, sequence))
        return false;

    FillMatch(sequence, match);
    return true;
}

bool EmojiMatchUTF32(const char32_t *text, size_t length, EmojiMatch &match) {
    Emoji::Sequence sequence;
    if (!Emoji::ParseUTF32(text, length, sequence))
        return false;

    FillMatch(sequence, match);
    return true;
}

bool EmojiFindUTF8(const uint8_t *text, size_t length) {
    Emoji::Sequence sequence;
    for (size_t i = 0; i < length; i++) {
        if (CanStartEmoji(text[i]) && Emoji::ParseUTF8(text + i, length - i, sequence))
            return true;
    }
    return false;
}

int32_t EmojiCellCount(int32_t fontWidth, int32_t fontHeight) {
    // Emoji are square, and most fixed width fonts are about half as wide as they are high
    return fontWidth > 0 && fontHeight * 4 > fontWidth * 5 ? 2 : 1;
}

int32_t EmojiPixelWidth(int32_t fontWidth, int32_t fontHeight) {
    return fontWidth > 0 ? fontWidth * EmojiCellCount(fontWidth, fontHeight) : fontHeight;
}

bool EmojiRender(uint32_t id, int32_t width, int32_t height, uint32_t foreground, bool smooth, std::vector<uint32_t> &pixels) {
    return GetManager().Render(id, width, height, foreground, smooth, pixels);
}

void EmojiDraw(uint32_t id, int32_t x, int32_t y, int32_t width, int32_t height, bool clip) {
    auto im = write_page;
    auto isPaletted = im->bytes_per_pixel == 1;

    if (isPaletted && !FontCanDrawColor(im)) {
        // Not enough colors, so use the text style unless that is what it is already
        id = (id & ~IdStyleMask) | (uint32_t(Emoji::Style::Text) << IdStyleShift);
    }

    std::vector<uint32_t> pixels;
    auto foreground = isPaletted ? im->pal[im->color & im->mask] : im->color;
    if (EmojiRender(id, width, height, foreground, !isPaletted && !im->alpha_disabled, pixels))
        FontDrawBGRA(x, y, width, height, pixels.data(), clip);
}

void EmojiCellsPut(const void *screen, size_t size, size_t position, uint32_t id, int32_t cells) {
    GetManager().PutCells(screen, size, position, id, cells);
}

void EmojiCellsRemove(const void *screen, size_t position) {
    GetManager().RemoveCell(screen, position);
}

void EmojiCellsMove(const void *screen, size_t to, size_t from, size_t count) {
    GetManager().MoveCells(screen, to, from, count);
}

void EmojiCellsCopy(const void *toScreen, size_t size, size_t to, const void *fromScreen, size_t from, size_t count) {
    GetManager().CopyCells(toScreen, size, to, fromScreen, from, count);
}

void EmojiCellsForget(const void *screen) {
    GetManager().ForgetScreen(screen);
}

void EmojiCellsGet(const uint8_t *text, int32_t columns, int32_t rows, std::vector<uint32_t> &cells) {
    GetManager().GetCells(text, columns, rows, cells);
}

bool EmojiCellRender(uint32_t cell, int32_t fontWidth, int32_t fontHeight, uint32_t foreground, std::vector<uint32_t> &pixels) {
    pixels.assign(size_t(fontWidth) * size_t(fontHeight), 0);
    if (cell == EMOJI_CELL_BROKEN)
        return true;

    auto columns = cell & CellWide ? 2 : 1;
    std::vector<uint32_t> whole;
    if (!EmojiRender(cell & (IdStyleMask | IdIndexMask), fontWidth * columns, fontHeight, foreground, true, whole))
        return false;

    auto offset = cell & CellSecondHalf ? fontWidth : 0;
    for (int32_t y = 0; y < fontHeight; y++)
        std::copy_n(whole.begin() + ptrdiff_t(y) * fontWidth * columns + offset, fontWidth, pixels.begin() + ptrdiff_t(y) * fontWidth);

    return true;
}
