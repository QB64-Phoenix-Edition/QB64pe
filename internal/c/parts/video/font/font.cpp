//----------------------------------------------------------------------------------------------------------------------
// QB64-PE Font Library
// Powered by FreeType (https://freetype.org/)
//----------------------------------------------------------------------------------------------------------------------

#include "../../../common.h"

#include "libqb-common.h"

#include "color/color_glyph.h"
#include "color/ligatures.h"
#include "emoji.h"
#include "emoji/emoji_renderer.h"
#include "error_handle.h"
#include "font.h"
#include "graphics.h"
#include "gui.h"
#include "image.h"
#include "mutex.h"
#include "rounding.h"
#include "sg_psf/sg_psf.h"
#include "system_emoji.h"
#include "unicode.h"

#include <codecvt>
#include <cstdio>
#include <locale>
#include <string>
#include <unordered_map>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MODULE_H
#include FT_TRUETYPE_TABLES_H

// Note: QB64 expects invalid font handles to be zero
#define IS_VALID_FONT_HANDLE(_h_) ((_h_) > INVALID_FONT_HANDLE && (_h_) < fontManager.fonts.size() && fontManager.fonts[_h_]->isUsed)
#define IS_VALID_QB64_FONT_HANDLE(_h_) ((_h_) <= lastfont && ((fontwidth[_h_] && fontheight[_h_]) || ((_h_) >= 32 && font[_h_])))
#define IS_VALID_UTF_ENCODING(_e_) ((_e_) == 0 || (_e_) == 8 || (_e_) == 16 || (_e_) == 32)

void pset(int32_t x, int32_t y, uint32_t col);
void pset_and_clip(int32_t x, int32_t y, uint32_t col);

// Glyphs that are the result of a ligature do not have a codepoint. Fonts loaded using the "color" option use this bit together with the glyph index to
// identify those, which works because it is not a part of any valid codepoint
static constexpr char32_t GLYPH_INDEX_FLAG = 0x80000000u;

/// @brief This class manages all font handles, bitmaps, hashmaps of glyph bitmaps etc.
struct FontManager {
    FT_Library library;       // FreeType library object
    int32_t lowestFreeHandle; // the lowest free handle that can be allocated
    int32_t reservedHandle;   // this is set to handle 0 so that it is not returned to QB64
    uint32_t lastSerial = 0;  // the number of fonts that were loaded so far

    Emoji::Renderer emoji;
    std::unordered_map<int32_t, std::vector<int32_t>> fallbacks; // the fallback list of each font. These are QB64 handles

    /// @brief Manages a single font
    struct Font {
        bool isUsed;           // is this handle in use?
        uint8_t *fontData;     // raw font data (we always store a copy as long as the font is in use)
        FT_Face face;          // FreeType face object
        FT_Pos monospaceWidth; // the monospace width (if font was loaded as monospace, else zero)
        FT_Pos defaultHeight;  // default (max) pixel height the user wants
        FT_Pos emHeight;       // pixels per em that the font is scaled to (same as defaultHeight unless this is a color font)
        FT_Pos baseline;       // font baseline in pixels
        int32_t options;       // fonts options that were passed by QB64 while loading the font
        uint32_t serial;       // a number that no other font ever has
        bool hasColorGlyphs;   // does the font have colors, no matter if we should use them or not?
        bool hasLigatures;     // was `ligatures` loaded?
        ColorGlyph::Ligatures ligatures; // glyph sequences that form a single glyph (only used by fonts with emoji)

        /// @brief Manages a single glyph in a font
        struct Glyph {
            // Usually the bitmap size & metrics returned by FT for mono and gray can be the same
            // But it's a bad idea to assume that is the case every time
            struct Bitmap {
                uint8_t *data;       // pointer to the raw pixels
                FT_Vector size;      // bitmap width & height in pixels
                FT_Pos advanceWidth; // glyph advance width in pixels
                FT_Vector bearing;   // glyph left and top side bearing in pixels
            };

            FT_UInt index;  // glyph index
            Bitmap bmpMono; // monochrome bitmap in 8-bit format
            Bitmap bmpGray; // anti-aliased bitmap in 8-bit format
            Bitmap *bitmap; // pointer to the currently selected bitmap (mono / gray)

            bool isColor;                 // does this glyph have its own colors?
            uint32_t colorForeground;     // the text color that `color` was rendered with
            ColorGlyph::Bitmap color;     // color bitmap (same size and metrics as the other ones)

            // Delete copy and move constructors and assignments
            Glyph(const Glyph &) = delete;
            Glyph &operator=(const Glyph &) = delete;
            Glyph(Glyph &&) = delete;
            Glyph &operator=(Glyph &&) = delete;

            /// @brief Just initializes everything
            Glyph() {
                index = 0;
                bmpMono = {};
                bmpGray = {};
                bitmap = nullptr;
                isColor = false;
                colorForeground = 0;
            }

            /// @brief Frees any cached glyph bitmap
            ~Glyph() {
                // image_log_trace("Freeing bitmaps %p, %p", bmpMono.data, bmpGray.data);

                free(bmpGray.data);
                free(bmpMono.data);
            }

            /// @brief Assuming a glyph was previously loaded and rendered by FreeType, this will prepare an internal bitmap struct
            /// @param bmp A pointer to a bitmap struct to prepare
            /// @param parentFont The parent font object
            /// @return True if successful, false otherwise
            bool PrepareBitmap(Bitmap *bmp, Font *parentFont) {
                // IMAGE_DEBUG_CHECK(bmp && !bmp->data);

                // First get all needed glyph metrics
                bmp->size.x = parentFont->face->glyph->bitmap.width;         // get the width of the bitmap
                bmp->size.y = parentFont->face->glyph->bitmap.rows;          // get the height of the bitmap
                bmp->advanceWidth = parentFont->face->glyph->advance.x >> 6; // get the advance width of the glyph
                bmp->bearing.x = parentFont->face->glyph->bitmap_left;       // get the bitmap left side bearing
                bmp->bearing.y = parentFont->face->glyph->bitmap_top;        // get the bitmap top side bearing

                // Check if the glyph has a valid bitmap
                if (!parentFont->face->glyph->bitmap.buffer || bmp->size.x < 1 || bmp->size.y < 1 ||
                    (parentFont->face->glyph->bitmap.pixel_mode != FT_PIXEL_MODE_MONO && parentFont->face->glyph->bitmap.pixel_mode != FT_PIXEL_MODE_GRAY)) {
                    // Ok, this means the font does not have a glyph for the codepoint index
                    // Simply make a blank bitmap and update width and height
                    // image_log_trace("Entering missing glyph path");

                    bmp->size.x = std::max(bmp->advanceWidth, bmp->size.x);
                    if (bmp->size.x < 1) {
                        image_log_error("Failed to get default width for empty glyph");
                        *bmp = {};
                        return false; // something seriously went wrong
                    }
                    bmp->size.y = parentFont->defaultHeight;

                    // image_log_trace("Creating empty (%i x %i) bitmap for missing glyph", bmp->size.x, bmp->size.y);

                    // Allocate zeroed memory for monochrome bitmap
                    bmp->data = (uint8_t *)calloc(bmp->size.x, bmp->size.y);
                    if (!bmp->data) {
                        image_log_error("Failed to allocate memory for empty glyph bitmap");
                        *bmp = {};
                        return false; // memory allocation failed
                    }
                } else {
                    // The bitmap rendered successfully
                    // image_log_trace("(%i x %i) bitmap found", bmp->size.x, bmp->size.y);

                    // So, we have a valid glyph bitmap. We'll use that
                    // Allocate zeroed memory for the bitmap
                    bmp->data = (uint8_t *)calloc(bmp->size.x, bmp->size.y);
                    if (!bmp->data) {
                        image_log_error("Failed to allocate memory for glyph bitmap");
                        *bmp = {};
                        return false; // memory allocation failed
                    }

                    auto src = parentFont->face->glyph->bitmap.buffer;
                    auto dst = bmp->data;

                    // Copy the bitmap based on the pixel mode
                    if (parentFont->face->glyph->bitmap.pixel_mode == FT_PIXEL_MODE_MONO) {
                        for (FT_Pos y = 0; y < bmp->size.y; y++, src += parentFont->face->glyph->bitmap.pitch, dst += bmp->size.x) {
                            for (FT_Pos x = 0; x < bmp->size.x; x++) {
                                dst[x] = (((src[x >> 3]) >> (7 - (x & 7))) & 1) * 255; // this looks at each bit and then sets the pixel
                            }
                        }
                    } else if (parentFont->face->glyph->bitmap.pixel_mode == FT_PIXEL_MODE_GRAY) {
                        for (FT_Pos y = 0; y < bmp->size.y; y++, src += parentFont->face->glyph->bitmap.pitch, dst += bmp->size.x) {
                            memcpy(dst, src, bmp->size.x); // simply copy the line
                        }
                    } else {
                        image_log_error("Unknown bitmap pixel mode %i", (int)parentFont->face->glyph->bitmap.pixel_mode); // this should never happen
                        free(bmp->data);
                        *bmp = {};
                        return false;
                    }
                }

                return true;
            }

            /// @brief Renders the color bitmap, and derives the other ones from it so that everything else works as usual
            /// @param parentFont The parent font object
            /// @param foreground The text color
            /// @return True if the glyph has colors
            bool CacheColorBitmap(Font *parentFont, uint32_t foreground) {
                if (!ColorGlyph::Render(parentFont->face, index, float(parentFont->emHeight), foreground, color))
                    return false;

                auto pixels = color.pixels.size();
                Bitmap mono = {}, gray = {};
                mono.data = (uint8_t *)malloc(pixels);
                gray.data = (uint8_t *)malloc(pixels);
                if (!mono.data || !gray.data) {
                    image_log_error("Failed to allocate memory for color glyph bitmap");
                    free(mono.data);
                    free(gray.data);
                    return false;
                }

                auto useColor = (parentFont->options & FONT_LOAD_COLOR) != 0;
                for (size_t i = 0; i < pixels; i++) {
                    gray.data[i] = useColor ? image_get_bgra_alpha(color.pixels[i]) : ColorGlyph::InkFromColor(color.pixels[i]);
                    mono.data[i] = gray.data[i] >= 128 ? 255 : 0;
                }

                gray.size.x = color.width;
                gray.size.y = color.height;
                gray.advanceWidth = color.advance;
                gray.bearing.x = color.left;
                gray.bearing.y = color.top;
                mono.size = gray.size;
                mono.advanceWidth = gray.advanceWidth;
                mono.bearing = gray.bearing;

                bmpMono = mono;
                bmpGray = gray;
                colorForeground = foreground;
                isColor = useColor;

                return true;
            }

            /// @brief Returns true if there is no outline, so that the only way to draw the glyph is to use its colors
            bool NeedsColors(Font *parentFont) {
                if (!parentFont->hasColorGlyphs)
                    return false;
                return !FT_IS_SCALABLE(parentFont->face) || FT_Load_Glyph(parentFont->face, index, FT_LOAD_NO_BITMAP) ||
                       (parentFont->face->glyph->format == FT_GLYPH_FORMAT_OUTLINE && !parentFont->face->glyph->outline.n_points);
            }

            /// @brief Returns the color bitmap for the given text color. Only call this if isColor is set
            const uint32_t *GetColorPixels(Font *parentFont, uint32_t foreground) {
                foreground |= 0xFF000000u; // the alpha of the text color applies to the whole text, so it is up to the caller
                if (color.usesForeground && foreground != colorForeground) {
                    ColorGlyph::Bitmap updated;
                    if (ColorGlyph::Render(parentFont->face, index, float(parentFont->emHeight), foreground, updated) &&
                        updated.pixels.size() == color.pixels.size()) {
                        color = std::move(updated);
                        colorForeground = foreground;
                    }
                }

                return color.pixels.data();
            }

            /// @brief Caches a glyph bitmap with a given codepoint and this happens only once
            /// @param codepoint A valid UTF-32 codepoint
            /// @param parentFont The parent font object
            /// @return True if successful or if bitmap is already cached
            bool CacheBitmap(char32_t codepoint, Font *parentFont) {
                if (!bitmap) {
                    // Get the glyph index first and store it
                    // Note that this can return a valid glyph index but the index need not have any glyph bitmap
                    index = (codepoint & GLYPH_INDEX_FLAG) ? FT_UInt(codepoint & ~GLYPH_INDEX_FLAG) : FT_Get_Char_Index(parentFont->face, codepoint);
                    if (!index) {
                        image_log_error("Got glyph index zero for codepoint %lu", codepoint);
                    }

                    if (((parentFont->options & FONT_LOAD_COLOR) || NeedsColors(parentFont)) && CacheColorBitmap(parentFont, 0xFF000000u)) {
                        bitmap = &bmpGray;
                        return true;
                    }

                    // Fonts that only have color bitmaps have nothing else to offer
                    if (parentFont->hasColorGlyphs && !FT_IS_SCALABLE(parentFont->face)) {
                        color = {};
                        color.advance = color.width = std::max<int32_t>(int32_t(parentFont->defaultHeight / 2), 1);
                        color.height = 1;
                        bmpMono.advanceWidth = bmpGray.advanceWidth = color.advance;
                        bmpMono.size.x = bmpGray.size.x = color.width;
                        bmpMono.size.y = bmpGray.size.y = color.height;
                        bmpMono.data = (uint8_t *)calloc(color.width, 1);
                        bmpGray.data = (uint8_t *)calloc(color.width, 1);
                        if (!bmpMono.data || !bmpGray.data)
                            return false; // the destructor frees these
                        bitmap = &bmpGray;
                        return true;
                    }

                    // Load the mono glyph to query details and render
                    if (FT_Load_Glyph(parentFont->face, index, FT_LOAD_TARGET_MONO)) {
                        image_log_error("Failed to load mono glyph for codepoint %lu (%u)", codepoint, index);
                    }

                    // We'll attempt to render the monochrome font first
                    if (FT_Render_Glyph(parentFont->face->glyph, FT_RENDER_MODE_MONO)) {
                        image_log_error("Failed to render mono glyph for codepoint %lu (%u)", codepoint, index);
                    }

                    if (!PrepareBitmap(&bmpMono, parentFont)) {
                        image_log_error("Failed to prepare mono glyph for codepoint %lu (%u)", codepoint, index);
                        return false;
                    }

                    // Load the gray glyph to query details and render
                    if (FT_Load_Glyph(parentFont->face, index, FT_LOAD_RENDER)) {
                        image_log_error("Failed to load gray glyph for codepoint %lu (%u)", codepoint, index);
                    }

                    // Render the gray bitmap
                    if (FT_Render_Glyph(parentFont->face->glyph, FT_RENDER_MODE_NORMAL)) {
                        image_log_error("Failed to render gray glyph for codepoint %lu (%u)", codepoint, index);
                    }

                    if (!PrepareBitmap(&bmpGray, parentFont)) {
                        image_log_error("Failed to prepare gray glyph for codepoint %lu (%u)", codepoint, index);
                        free(bmpMono.data); // free mono bitmap
                        bmpMono = {};
                        return false;
                    }

                    /*
                    image_log_trace("Bitmap cached (%p, %p) for codepoint %u, index %i", bmpMono.data, bmpGray.data, codepoint, index);
                    image_log_trace("Mono: W = %i, H = %i, AW = %i, BX = %i, BY = %i", bmpMono.size.x, bmpMono.size.y, bmpMono.advanceWidth, bmpMono.bearing.x,
                                    bmpMono.bearing.y);
                    image_log_trace("Gray: W = %i, H = %i, AW = %i, BX = %i, BY = %i", bmpGray.size.x, bmpGray.size.y, bmpGray.advanceWidth, bmpGray.bearing.x,
                                    bmpGray.bearing.y);
                    */

                    bitmap = &bmpGray; // set bitmap to gray bitmap by default
                }

                return bitmap != nullptr;
            }

            /// @brief Renders the glyph bitmap to the target bitmap using "alpha blending"
            /// @param dst The target bitmap to render to
            /// @param dstW The width of the target bitmap
            /// @param dstH The height of the target bitmap
            /// @param dstL The x position on the target bitmap where the rendering should start
            /// @param dstT The y position on the target bitmap where the rendering should start
            /// @return True if successful
            void RenderBitmap(uint8_t *dst, FT_Pos dstW, FT_Pos dstH, FT_Pos dstL, FT_Pos dstT) {
                // IMAGE_DEBUG_CHECK(bitmap && dst);

                auto dstR = dstL + bitmap->size.x; // right of dst + 1 where we will end
                auto dstB = dstT + bitmap->size.y; // bottom of dst + 1 where we will end
                auto alphaSrc = bitmap->data;
                for (FT_Pos dy = dstT; dy < dstB; dy++) {
                    for (FT_Pos dx = dstL; dx < dstR; dx++) {
                        if (dx >= 0 && dx < dstW && dy >= 0 && dy < dstH) { // if we are not clipped
                            auto dstP = (dst + dstW * dy + dx);             // dst pointer
                            if (*alphaSrc > *dstP)                          // blend both alpha and save to dst pointer
                                *dstP = *alphaSrc;
                        }
                        ++alphaSrc;
                    }
                }
            }

            /// @brief Renders the glyph to a BGRA target. Glyphs without their own colors are drawn using the text color
            void RenderColorBitmap(uint32_t *dst, FT_Pos dstW, FT_Pos dstH, FT_Pos dstL, FT_Pos dstT, uint32_t foreground, Font *parentFont) {
                auto colorSrc = isColor ? GetColorPixels(parentFont, foreground) : nullptr;
                auto alphaSrc = bitmap->data;
                auto isMono = bitmap == &bmpMono;

                for (FT_Pos y = 0; y < bitmap->size.y; y++) {
                    for (FT_Pos x = 0; x < bitmap->size.x; x++) {
                        auto dx = dstL + x, dy = dstT + y;
                        if (dx < 0 || dx >= dstW || dy < 0 || dy >= dstH)
                            continue;
                        auto i = bitmap->size.x * y + x;
                        auto alpha = alphaSrc[i];
                        if (!alpha)
                            continue;
                        auto src = isColor ? image_set_bgra_alpha(colorSrc[i], isMono ? 255 : image_get_bgra_alpha(colorSrc[i]))
                                           : image_set_bgra_alpha(foreground, alpha);
                        auto dstP = dst + dstW * dy + dx;
                        *dstP = image_blend_bgra(src, *dstP);
                    }
                }
            }
        };

        std::unordered_map<char32_t, Glyph *> glyphs; // holds pointers to cached glyph data for codepoints

        // Delete copy and move constructors and assignments
        Font(const Font &) = delete;
        Font &operator=(const Font &) = delete;
        Font(Font &&) = delete;
        Font &operator=(Font &&) = delete;

        /// @brief Initializes all members
        Font() {
            isUsed = false;
            fontData = nullptr;
            face = nullptr;
            monospaceWidth = defaultHeight = emHeight = baseline = options = 0;
            serial = 0;
            hasColorGlyphs = hasLigatures = false;
        }

        /// @brief Frees any cached glyph
        ~Font() {
            // Free the FreeType face object
            if (FT_Done_Face(face)) {
                image_log_error("Failed to free FreeType face object (%p)", face);
            } else {
                image_log_trace("FreeType face object freed");
            }

            // Free the buffered font data
            free(fontData);
            image_log_trace("Raw font data buffer freed");

            image_log_trace("Freeing cached glyphs");
            // Free any allocated glyph manager
            // This should also call the glyphs destructor freeing the bitmap data
            for (auto &it : glyphs)
                delete it.second;
        }

        /// @brief Creates a glyph belonging to a codepoint, caches its bitmap + info and adds it to the hash map
        /// @param codepoint A valid UTF-32 codepoint
        /// @param isMono True for mono bitmap and false for gray
        /// @return The glyph pointer if successful or if the glyph is already in the map, nullptr otherwise
        Glyph *GetGlyph(char32_t codepoint, bool isMono) {
            if (glyphs.count(codepoint) == 0) {
                // The glyph is not cached yet
                auto newGlyph = new Glyph;

                if (!newGlyph) {
                    image_log_error("Failed to allocate memory");
                    return nullptr; // failed to allocate memory
                }

                // Cache the glyph info and bitmap
                if (!newGlyph->CacheBitmap(codepoint, this)) {
                    delete newGlyph;
                    image_log_error("Failed to cache glyph data");
                    return nullptr; // failed to cache bitmap
                }

                glyphs[codepoint] = newGlyph;                                        // save the Glyph pointer to the map using the codepoint as key
                newGlyph->bitmap = isMono ? &newGlyph->bmpMono : &newGlyph->bmpGray; // select the correct bitmap

                image_log_trace("Glyph data for codepoint %u successfully cached", codepoint);

                return newGlyph; // return the glyph pointer
            }

            auto glyph = glyphs[codepoint];                             // we already have the glyph cached, so simply return the pointer
            glyph->bitmap = isMono ? &glyph->bmpMono : &glyph->bmpGray; // select the correct bitmap

            return glyph;
        }

        /// @brief Returns true if the string has to go through Shape() before rendering
        bool NeedsShaping() const {
            return hasColorGlyphs;
        }

        void LoadLigatures() {
            if (!hasLigatures)
                ligatures.Load(face);
            hasLigatures = true;
        }

        /// @brief Combines codepoints that form a single glyph (flags, families, skin tones etc.)
        /// @param codepoint The codepoint array (string)
        /// @param codepoints The number of codepoints in the array
        /// @param clusters Optional. Receives the position of the first codepoint of each glyph
        /// @return Values for GetGlyph()
        std::vector<char32_t> Shape(const char32_t *codepoint, size_t codepoints, std::vector<size_t> *clusters = nullptr) const {
            std::vector<char32_t> keys;
            for (auto &glyph : ligatures.Shape(face, codepoint, codepoints)) {
                auto cp = codepoint[glyph.first];
                if (cp == 0x200Du && !glyph.ligated)
                    continue; // a joiner that did not join anything is invisible
                keys.push_back(glyph.ligated ? (GLYPH_INDEX_FLAG | glyph.index) : cp);
                if (clusters)
                    clusters->push_back(glyph.first);
            }
            return keys;
        }

        /// @brief This returns the length of a UTF32 codepoint array in pixels
        /// @param codepoint The codepoint array (string)
        /// @param codepoints The number of codepoints in the array
        /// @return The length of the string in pixels
        FT_Pos GetStringPixelWidth(const char32_t *codepoint, size_t codepoints) {
            if (NeedsShaping()) {
                auto keys = Shape(codepoint, codepoints);
                return GetGlyphsPixelWidth(keys.data(), keys.size());
            }

            return GetGlyphsPixelWidth(codepoint, codepoints);
        }

        /// @brief Same as GetStringPixelWidth(), but for a string that already went through Shape()
        FT_Pos GetGlyphsPixelWidth(const char32_t *codepoint, size_t codepoints) {
            if (monospaceWidth) // return monospace width simply by multiplying the fixed width by the codepoints
                return monospaceWidth * codepoints;

            FT_Pos width = 0;                       // the calculated width in pixel
            auto hasKerning = FT_HAS_KERNING(face); // set to true if font has kerning info
            Glyph *glyph = nullptr;
            Glyph *previousGlyph = nullptr;
            auto isMonochrome = (write_page->bytes_per_pixel == 1) || ((write_page->bytes_per_pixel == 4) && (write_page->alpha_disabled)) ||
                                (options & FONT_LOAD_DONTBLEND); // monochrome or AA?

            for (size_t i = 0; i < codepoints; i++) {
                auto cp = codepoint[i];

                glyph = GetGlyph(cp, isMonochrome);
                if (glyph) {
                    // Add kerning advance width if kerning table is available
                    if (hasKerning && previousGlyph && glyph) {
                        FT_Vector delta;
                        FT_Get_Kerning(face, previousGlyph->index, glyph->index, FT_KERNING_DEFAULT, &delta);
                        width += delta.x >> 6;
                    }

                    width += glyph->bitmap->advanceWidth; // add advance width
                    previousGlyph = glyph;                // save the current glyph pointer for use later
                }
            }

            // Adjust for the last glyph
            if (glyph) {
                auto adjust = glyph->bitmap->advanceWidth;
                if (adjust < glyph->bitmap->size.x)
                    adjust = glyph->bitmap->size.x;
                if (glyph->bitmap->bearing.x > 0 && (glyph->bitmap->size.x + glyph->bitmap->bearing.x) > adjust)
                    adjust = glyph->bitmap->size.x + glyph->bitmap->bearing.x;
                if (glyph->bitmap->bearing.x < 0)
                    adjust += -glyph->bitmap->bearing.x;
                width = width - glyph->bitmap->advanceWidth + adjust;
            }

            return width;
        }
    };

    std::vector<Font *> fonts; // vector that holds all font objects
    libqb_mutex *m;            // we'll use a mutex to give exclusive access to resources used by multiple threads

    FontManager(const FontManager &) = delete;
    FontManager(FontManager &&) = delete;
    FontManager &operator=(const FontManager &) = delete;
    FontManager &operator=(FontManager &&) = delete;

    /// @brief Initializes important stuff and reserves font handle 0
    FontManager() {
        if (FT_Init_FreeType(&library)) {
            gui_alert("Failed to initialize FreeType!");
            exit(5633);
        }

        image_log_info("FreeType library v%i.%i.%i initialized", FREETYPE_MAJOR, FREETYPE_MINOR, FREETYPE_PATCH);

        if (FT_Add_Module(library, reinterpret_cast<const FT_Module_Class *>(&psf_driver_class))) {
            image_log_warn("Failed to add PSF driver");
        } else {
            image_log_info("PSF driver added successfully");
        }

        m = libqb_mutex_new();

        lowestFreeHandle = 0;
        reservedHandle = -1; // we cannot set 0 here since 0 is a valid internal handle

        // Reserve handle 0 so that nothing else can use it
        // We are doing this because QB64 treats handle 0 as invalid
        reservedHandle = CreateHandle();
        IMAGE_DEBUG_CHECK(reservedHandle == 0); // the first handle must return 0
    }

    /// @brief Frees any used resources
    ~FontManager() {
        // Free all font handles here
        for (size_t handle = 0; handle < fonts.size(); handle++) {
            ReleaseHandle(handle); // release the handle first
            delete fonts[handle];  // now free the object created by CreateHandle()
        }

        // Now that all fonts are closed and font objects are freed, clear the vector
        fonts.clear();

        libqb_mutex_free(m);

        if (FT_Done_FreeType(library)) {
            image_log_error("Failed to finalize FreeType!");
        }

        image_log_info("FreeType library finalized");
    }

    /// @brief Creates are recycles a font handle
    /// @return An unused font handle
    int32_t CreateHandle() {
        size_t h, vectorSize = fonts.size(); // save the vector size

        // Scan the vector starting from lowestFreeHandle
        // This will help us quickly allocate a free handle
        for (h = lowestFreeHandle; h < vectorSize; h++) {
            if (!fonts[h]->isUsed) {
                image_log_trace("Recent font handle %i recycled", h);
                break;
            }
        }

        if (h >= vectorSize) {
            // Scan through the entire vector and return a slot that is not being used
            // Ideally this should execute in extremely few (if at all) scenarios
            // Also, this loop should not execute if size is 0
            for (h = 0; h < vectorSize; h++) {
                if (!fonts[h]->isUsed) {
                    image_log_trace("Font handle %i recycled", h);
                    break;
                }
            }
        }

        if (h >= vectorSize) {
            // If we have reached here then either the vector is empty or there are no empty slots
            // Simply create a new handle at the back of the vector
            auto newHandle = new Font; // allocate and initialize

            if (!newHandle)
                return -1; // we cannot return 0 here since 0 is a valid internal handle

            fonts.push_back(newHandle);
            size_t newVectorSize = fonts.size();

            // If newVectorSize == vectorSize then push_back() failed
            if (newVectorSize <= vectorSize) {
                delete newHandle;
                return -1; // we cannot return 0 here since 0 is a valid internal handle
            }

            h = newVectorSize - 1; // the handle is simply newVectorSize - 1

            image_log_trace("Font handle %i created", h);
        }

        // IMAGE_DEBUG_CHECK(fonts[h]->isUsed == false);

        fonts[h]->fontData = nullptr;
        fonts[h]->face = nullptr;
        fonts[h]->monospaceWidth = 0;
        fonts[h]->defaultHeight = 0;
        fonts[h]->emHeight = 0;
        fonts[h]->ligatures = {};
        fonts[h]->hasColorGlyphs = fonts[h]->hasLigatures = false;
        fonts[h]->serial = ++lastSerial;
        fonts[h]->baseline = 0;
        fonts[h]->options = 0;
        fonts[h]->isUsed = true;

        lowestFreeHandle = h + 1; // set lowestFreeHandle to allocated handle + 1

        image_log_trace("Font handle %i returned", h);

        return (int32_t)h;
    }

    /// @brief This will mark a handle as free so that it's put up for recycling
    /// @param handle A font handle
    void ReleaseHandle(int32_t handle) {
        if (handle >= 0 && handle < fonts.size() && fonts[handle]->isUsed) {
            // Free the FreeType face object
            if (FT_Done_Face(fonts[handle]->face)) {
                image_log_error("Failed to free FreeType face object (%p)", fonts[handle]->face);
            } else {
                image_log_trace("FreeType face object freed");
            }
            fonts[handle]->face = nullptr;

            // Free the buffered font data
            free(fonts[handle]->fontData);
            fonts[handle]->fontData = nullptr;
            image_log_trace("Raw font data buffer freed");

            image_log_trace("Freeing cached glyphs");
            // Free cached glyph data
            // This should also call the glyphs destructor freeing the bitmap data
            for (auto &it : fonts[handle]->glyphs)
                delete it.second;

            // Reset the hash map
            fonts[handle]->glyphs.clear();
            image_log_trace("Hash map cleared");

            // Now simply set the 'isUsed' member to false so that the handle can be recycled
            fonts[handle]->isUsed = false;

            // Save the free handle to lowestFreeHandle if it is lower than lowestFreeHandle
            if (handle < lowestFreeHandle)
                lowestFreeHandle = handle;

            image_log_trace("Font handle %i marked as free", handle);
        }
    }
};

/// @brief Global font manager object
static FontManager fontManager;

/// @brief Loads a whole font file from disk to memory.
/// This will search for the file in known places if it is not found in the current directory
/// @param file_path_name The font file name. This can be a relative path
/// @param out_bytes The size of the data that was loaded. This cannot be NULL
/// @return A pointer to a buffer with the data. NULL on failure. The caller is responsible for freeing this memory
uint8_t *FontLoadFileToMemory(const char *file_path_name, int32_t *out_bytes) {
    // This is simply a list of known locations to look for a font
    static const char *const FONT_PATHS[][2] = {
#ifdef QB64_WINDOWS
        {"%s/Microsoft/Windows/Fonts/%s", "LOCALAPPDATA"}, {"%s/Fonts/%s", "SystemRoot"}
#elif defined(QB64_MACOSX)
        {"%s/Library/Fonts/%s", "HOME"}, {"%s/Library/Fonts/%s", nullptr}, {"%s/System/Library/Fonts/%s", nullptr}
#elif defined(QB64_LINUX)
        {"%s/.fonts/%s", "HOME"},
        {"%s/.local/share/fonts/%s", "HOME"},
        {"%s/usr/local/share/fonts/%s", nullptr},
        {"%s/usr/share/fonts/%s", nullptr},
        {"%s/usr/share/fonts/opentype/%s", nullptr},
        {"%s/usr/share/fonts/truetype/%s", nullptr}
#endif
    };

    // Attempt to open the file with the current file pathname
    auto fontFile = fopen(file_path_name, "rb");
    if (!fontFile) {
        image_log_trace("Failed to open font file: %s", file_path_name);
        image_log_trace("Attempting to load font file using known paths");

        static const auto PATH_BUFFER_SIZE = 4096;
        auto pathName = (char *)malloc(PATH_BUFFER_SIZE);
        if (!pathName) {
            image_log_error("Failed to allocate working buffer");
            return nullptr;
        }
        image_log_trace("Allocate working buffer");

        // Go over the known locations and see what works
        for (auto i = 0; i < (sizeof(FONT_PATHS) / sizeof(uintptr_t) / 2); i++) {
            memset(pathName, 0, PATH_BUFFER_SIZE);

            if (FONT_PATHS[i][1] && getenv(FONT_PATHS[i][1]))
                std::snprintf(pathName, PATH_BUFFER_SIZE, FONT_PATHS[i][0], getenv(FONT_PATHS[i][1]), file_path_name);
            else
                std::snprintf(pathName, PATH_BUFFER_SIZE, FONT_PATHS[i][0], "", file_path_name);

            image_log_trace("Attempting to load %s", pathName);

            fontFile = fopen(pathName, "rb");
            if (fontFile)
                break; // exit the loop if something worked
        }

        free(pathName);
        image_log_trace("Working buffer freed");

        if (!fontFile) {
            image_log_trace("No know locations worked");
            return nullptr; // return NULL if all attempts failed
        }
    }

    if (fseek(fontFile, 0, SEEK_END) != 0) {
        image_log_error("Failed to seek end of font file: %s", file_path_name);
        fclose(fontFile);
        return nullptr;
    }

    *out_bytes = ftell(fontFile);
    if (*out_bytes < 0) {
        image_log_error("Failed to determine size of font file: %s", file_path_name);
        fclose(fontFile);
        return nullptr;
    }

    if (fseek(fontFile, 0, SEEK_SET) != 0) {
        image_log_error("Failed to seek beginning of font file: %s", file_path_name);
        fclose(fontFile);
        return nullptr;
    }

    auto buffer = (uint8_t *)malloc(*out_bytes);
    if (!buffer) {
        image_log_error("Failed to allocate memory for font file: %s", file_path_name);
        fclose(fontFile);
        return nullptr;
    }

    if (fread(buffer, *out_bytes, 1, fontFile) != 1) {
        image_log_error("Failed to read font file: %s", file_path_name);
        fclose(fontFile);
        free(buffer);
        return nullptr;
    }

    fclose(fontFile);

    image_log_trace("Successfully loaded font file: %s", file_path_name);
    return buffer;
}

/// @brief Sets the size and baseline of a color font. Color glyphs often fill the whole space between the ascender and the descender (or even more), so
/// unlike other fonts these are scaled to have that fit into the height that was asked for. Otherwise the top and bottom of emoji would be cut off.
static void FontSetupColor(FontManager::Font *fnt, int32_t pixelHeight) {
    auto face = fnt->face;
    auto extents = ColorGlyph::GetLineExtents(face);

    if (auto height = extents.ascent + extents.descent; extents.unitsPerEm > 0 && height > 0) {
        fnt->emHeight = std::max<FT_Pos>(FT_MulDiv(pixelHeight, extents.unitsPerEm, height), 1);
        fnt->baseline = FT_MulDiv(pixelHeight, extents.ascent, height);
    } else {
        fnt->emHeight = fnt->baseline = pixelHeight;
    }

    if (FT_IS_SCALABLE(face) && FT_Set_Pixel_Sizes(face, 0, FT_UInt(fnt->emHeight)))
        image_log_error("FT_Set_Pixel_Sizes() failed");
}

/// @brief Prepares a font for use after its face was opened
/// @param fnt The font
/// @param default_pixel_height The maximum rendering height of the font
/// @param which_font The font index in a font collection
/// @param options [IN/OUT] The font options
/// @return False on failure
static bool FontSetup(FontManager::Font *fnt, int32_t default_pixel_height, int32_t which_font, int32_t &options) {
    // Ignore the color option if the font has no colors, so that it can be used with any font
    fnt->hasColorGlyphs = ColorGlyph::IsColorFont(fnt->face);
    if ((options & FONT_LOAD_COLOR) && !fnt->hasColorGlyphs) {
        image_log_info("Font has no color glyphs. Clearing COLOR flag");
        options &= ~FONT_LOAD_COLOR;
    }

    if (fnt->hasColorGlyphs)
        fnt->LoadLigatures();

    // Fonts that only have color bitmaps work without the option too, but the bitmaps are drawn using the text color
    auto isColor = (options & FONT_LOAD_COLOR) || (fnt->hasColorGlyphs && !FT_IS_SCALABLE(fnt->face));

    if (isColor) {
        FontSetupColor(fnt, default_pixel_height);
    } else if (FT_Set_Pixel_Sizes(fnt->face, 0, default_pixel_height)) { // Set the font pixel height
        image_log_error("FT_Set_Pixel_Sizes() failed");
        return false;
    }

    fnt->defaultHeight = default_pixel_height; // save default pixel height

    if (!isColor)
        fnt->emHeight = default_pixel_height;

    // Calculate the baseline using font metrics only if it is scalable
    if (!isColor && FT_IS_SCALABLE(fnt->face))
        fnt->baseline = FT_MulDiv(FT_MulFix(fnt->face->ascender, fnt->face->size->metrics.y_scale), default_pixel_height, fnt->face->size->metrics.height);

    image_log_trace("Font baseline = %d", fnt->baseline);

    image_log_trace("AUTOMONO requested: %s", (options & FONT_LOAD_AUTOMONO) ? "yes" : "no");

    // Check if automatic fixed width font detection was requested
    if ((options & FONT_LOAD_AUTOMONO) && FT_IS_FIXED_WIDTH(fnt->face)) {
        image_log_trace("Fixed-width font detected. Setting MONOSPACE flag");
        // Force set monospace flag and pass it upstream if the font is fixed width
        options |= FONT_LOAD_MONOSPACE;
    }

    if (options & FONT_LOAD_MONOSPACE) {
        const FT_ULong testCP = 'W'; // since W is usually the widest

        // Load using monochrome rendering
        if (FT_Load_Char(fnt->face, testCP, FT_LOAD_RENDER | FT_LOAD_MONOCHROME | FT_LOAD_TARGET_MONO)) {
            image_log_warn("FT_Load_Char() (monochrome) failed");
            // Retry using gray-level rendering
            if (FT_Load_Char(fnt->face, testCP, FT_LOAD_RENDER)) {
                image_log_warn("FT_Load_Char() (gray) failed");
            }
        }

        if (isColor) {
            // Emoji fonts often do not have any letters, so use the space that a square glyph needs in that case
            auto index = FT_Get_Char_Index(fnt->face, testCP);
            if (index && FT_IS_SCALABLE(fnt->face) && !FT_Load_Glyph(fnt->face, index, FT_LOAD_DEFAULT))
                fnt->monospaceWidth = fnt->face->glyph->advance.x >> 6;
            fnt->monospaceWidth = std::max<FT_Pos>(fnt->monospaceWidth, default_pixel_height);
        } else if (fnt->face->glyph) {
            fnt->monospaceWidth = std::max<FT_Pos>(fnt->face->glyph->advance.x >> 6, fnt->face->glyph->bitmap.width); // save the max width

            image_log_trace("Monospace font (width = %li) requested", fnt->monospaceWidth);

            // Set the baseline to bitmap_top if the font is not scalable
            if (!FT_IS_SCALABLE(fnt->face))
                fnt->baseline = fnt->face->glyph->bitmap_top; // for bitmap fonts bitmap_top is the same for all glyph bitmaps
        }

        // Clear the monospace flag is we failed to get the monospace width
        if (!fnt->monospaceWidth)
            options &= ~FONT_LOAD_MONOSPACE;
    }

    fnt->options = options; // save the options for use later

    image_log_trace("Font (height = %i, index = %i) successfully initialized", default_pixel_height, which_font);
    return true;
}

/// @brief Loads a FreeType font from memory. The font data is locally copied and is kept alive while in use
/// @param content_original The original font data in memory that is copied
/// @param content_bytes The length of the data in bytes
/// @param default_pixel_height The maximum rendering height of the font
/// @param which_font The font index in a font collection (< 0 means default)
/// @param options [IN/OUT] 16=monospace (all old flags are ignored like it always was since forever)
/// @return A valid font handle (> 0) or 0 on failure
int32_t FontLoad(const uint8_t *content_original, int32_t content_bytes, int32_t default_pixel_height, int32_t which_font, int32_t &options) {
    libqb_mutex_guard lock(fontManager.m);

    // Allocate a font handle
    auto h = fontManager.CreateHandle();
    if (h <= INVALID_FONT_HANDLE)
        return INVALID_FONT_HANDLE;

    // Allocate memory to duplicate content
    // Note: You must not deallocate the memory before calling FT_Done_Face
    fontManager.fonts[h]->fontData = (uint8_t *)malloc(content_bytes);
    // Return invalid handle if memory allocation failed
    if (!fontManager.fonts[h]->fontData) {
        fontManager.ReleaseHandle(h);
        image_log_error("Failed to allocate memory");
        return INVALID_FONT_HANDLE;
    }

    memcpy(fontManager.fonts[h]->fontData, content_original, content_bytes); // duplicate content

    // Adjust font index
    if (which_font < 1)
        which_font = 0;

    // Attempt to initialize the font for use
    if (FT_New_Memory_Face(fontManager.library, fontManager.fonts[h]->fontData, content_bytes, which_font, &fontManager.fonts[h]->face)) {
        fontManager.ReleaseHandle(h); // this will also free the memory allocated above
        image_log_error("FT_New_Memory_Face() failed");
        return INVALID_FONT_HANDLE;
    }

    if (!FontSetup(fontManager.fonts[h], default_pixel_height, which_font, options)) {
        fontManager.ReleaseHandle(h); // this will also free the memory allocated above
        return INVALID_FONT_HANDLE;
    }

    return h;
}

/// @brief Loads the emoji font that comes with the operating system. It is read from disk as needed, since some of these are very large
/// @param default_pixel_height The maximum rendering height of the font
/// @param which_font The font index in a font collection (< 0 means default)
/// @param options [IN/OUT] The font options
/// @return A valid font handle (> 0) or 0 if there is no such font
int32_t FontLoadSystemEmoji(int32_t default_pixel_height, int32_t which_font, int32_t &options) {
    auto paths = FontFindSystemEmoji();
    libqb_mutex_guard lock(fontManager.m);

    for (auto &path : paths) {
        auto h = fontManager.CreateHandle();
        if (h <= INVALID_FONT_HANDLE)
            break;

        auto fnt = fontManager.fonts[h];
        auto fontOptions = options;
        if (FT_New_Face(fontManager.library, path.c_str(), std::max(which_font, 0), &fnt->face)) {
            fnt->face = nullptr;
        } else if (FT_Get_Char_Index(fnt->face, 0x1F603) && FontSetup(fnt, default_pixel_height, which_font, fontOptions)) {
            image_log_info("System emoji font: %s", path.c_str());
            options = fontOptions;
            return h;
        }

        image_log_warn("Cannot use system emoji font: %s", path.c_str());
        fontManager.ReleaseHandle(h);
    }

    image_log_info("No system emoji font");
    return INVALID_FONT_HANDLE;
}

/// @brief Frees the font and any locally cached data
/// @param fh A valid font handle
void FontFree(int32_t fh) {
    libqb_mutex_guard lock(fontManager.m);

    if (IS_VALID_FONT_HANDLE(fh))
        fontManager.ReleaseHandle(fh);
}

/// @brief Returns the font width
/// @param fh A valid font handle
/// @return The width of the font if the font is monospaced or zero otherwise
int32_t FontWidth(int32_t fh) {
    libqb_mutex_guard lock(fontManager.m);

    // Note: We don't check the validity of the font handle here because it is already checked in libqb.
    // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(fh));

    return fontManager.fonts[fh]->monospaceWidth;
}

/// @brief Returns the length of an UTF32 codepoint string in pixels
/// @param fh A valid font
/// @param codepoint The UTF32 codepoint array
/// @param codepoints The number of codepoints
/// @return Length in pixels
int32_t FontPrintWidthUTF32(int32_t fh, const char32_t *codepoint, int32_t codepoints) {
    libqb_mutex_guard lock(fontManager.m);

    if (codepoints > 0) {
        // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(fh));

        // image_log_trace("codepoint = %p, codepoints = %i", codepoint, codepoints);

        // Get the actual width in pixels
        return fontManager.fonts[fh]->GetStringPixelWidth(codepoint, codepoints);
    }

    return 0;
}

/// @brief Returns the length of an ASCII codepoint string in pixels
/// @param fh A valid font
/// @param codepoint The ASCII codepoint array
/// @param codepoints The number of codepoints
/// @return Length in pixels
int32_t FontPrintWidthASCII(int32_t fh, const uint8_t *codepoint, int32_t codepoints) {
    static thread_local Unicode::Transcoder utf32;

    if (codepoints > 0) {
        // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(fh));

        // Attempt to convert the string to UTF32 and get the actual width in pixels
        utf32.DecodeCP437(std::span<const uint8_t>(codepoint, codepoints));
        return FontPrintWidthUTF32(fh, utf32.Codepoints().data(), utf32.Codepoints().size());
    }

    return 0;
}

/// @brief Master rendering routine (to be called by all other functions). None of the pointer args can be NULL
/// @param fh A valid font handle
/// @param codepoint A pointer to an array of UTF-32 codepoints that needs to be rendered
/// @param codepoints The number of codepoints in the array
/// @param options 1 = monochrome where black is 0 & white is 255 with nothing in between
/// @param out_data A pointer to a pointer to the output pixel data (alpha values)
/// @param out_x A pointer to the output width of the rendered text in pixels
/// @param out_y A pointer to the output height of the rendered text in pixels
/// @return success = 1, failure = 0
bool FontRenderTextUTF32(int32_t fh, const char32_t *codepoint, int32_t codepoints, int32_t options, uint8_t **out_data, int32_t *out_x, int32_t *out_y) {
    libqb_mutex_guard lock(fontManager.m);

    // Note: We don't check the validity of the font handle here because it is already checked in libqb.
    // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(fh));

    auto fnt = fontManager.fonts[fh];

    // Safety
    *out_data = nullptr;
    *out_x = 0;
    *out_y = fnt->defaultHeight;

    if (codepoints <= 0)
        return codepoints == 0; // true if zero, false if -ve

    std::vector<char32_t> shaped;
    if (fnt->NeedsShaping()) {
        shaped = fnt->Shape(codepoint, codepoints);
        codepoint = shaped.data();
        codepoints = int32_t(shaped.size());
    }

    auto isMonochrome = bool(options & FONT_RENDER_MONOCHROME); // do we need to do monochrome rendering?
    FT_Vector strPixSize = {
        fnt->GetGlyphsPixelWidth(codepoint, codepoints), // get the total buffer width
        fnt->defaultHeight                               // height is always set by the QB64
    };
    auto outBuf = (uint8_t *)calloc(strPixSize.x, strPixSize.y);
    if (!outBuf)
        return false;

    // image_log_trace("Allocated (%lu x %lu) buffer", strPixSize.x, strPixSize.y);

    FT_Pos penX = 0;

    if (fnt->monospaceWidth) {
        for (size_t i = 0; i < codepoints; i++) {
            auto cp = codepoint[i];

            auto glyph = fnt->GetGlyph(cp, isMonochrome);
            if (glyph) {
                glyph->RenderBitmap(outBuf, strPixSize.x, strPixSize.y,
                                    penX + glyph->bitmap->bearing.x + (fnt->monospaceWidth >> 1) - (glyph->bitmap->advanceWidth >> 1),
                                    fnt->baseline - glyph->bitmap->bearing.y);
                penX += fnt->monospaceWidth;
            }
        }
    } else {
        auto hasKerning = FT_HAS_KERNING(fnt->face); // set to true if font has kerning info
        FontManager::Font::Glyph *glyph = nullptr;
        FontManager::Font::Glyph *previousGlyph = nullptr;

        for (size_t i = 0; i < codepoints; i++) {
            auto cp = codepoint[i];

            glyph = fnt->GetGlyph(cp, isMonochrome);
            if (glyph) {
                // Add kerning advance width if kerning table is available
                if (hasKerning && previousGlyph && glyph) {
                    FT_Vector delta;
                    FT_Get_Kerning(fnt->face, previousGlyph->index, glyph->index, FT_KERNING_DEFAULT, &delta);
                    penX += delta.x >> 6;
                }

                glyph->RenderBitmap(outBuf, strPixSize.x, strPixSize.y, penX + glyph->bitmap->bearing.x, fnt->baseline - glyph->bitmap->bearing.y);
                penX += glyph->bitmap->advanceWidth; // add advance width
                previousGlyph = glyph;               // save the current glyph pointer for use later
            }
        }
    }

    // image_log_trace("Buffer width = %li, render width = %li", strPixSize.x, penX);

    *out_data = outBuf;
    *out_x = strPixSize.x;
    *out_y = strPixSize.y;

    return true;
}

/// @brief This will call FontRenderTextUTF32() after converting the ASCII codepoint array to UTF-32. None of the pointer args can be NULL
/// @param fh A valid font handle
/// @param codepoint A pointer to an array of ASCII codepoints that needs to be rendered
/// @param codepoints The number of codepoints in the array
/// @param options 1 = monochrome where black is 0 & white is 255 with nothing in between
/// @param out_data A pointer to a pointer to the output pixel data (alpha values)
/// @param out_x A pointer to the output width of the rendered text in pixels
/// @param out_y A pointer to the output height of the rendered text in pixels
/// @return success = 1, failure = 0
bool FontRenderTextASCII(int32_t fh, const uint8_t *codepoint, int32_t codepoints, int32_t options, uint8_t **out_data, int32_t *out_x, int32_t *out_y) {
    static thread_local Unicode::Transcoder utf32;

    if (codepoints > 0) {
        // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(fh));

        // Attempt to convert the string to UTF32 and forward to FontRenderTextUTF32()
        utf32.DecodeCP437(std::span<const uint8_t>(codepoint, codepoints));
        return FontRenderTextUTF32(fh, utf32.Codepoints().data(), utf32.Codepoints().size(), options, out_data, out_x, out_y);
    }

    return false;
}

bool FontCanDrawColor(const img_struct *im) {
    // Anything with less than 16 colors is not going to look like the real thing
    return !im->text && (im->bytes_per_pixel == 4 || im->bits_per_pixel >= 4);
}

uint32_t FontClosestColor(const img_struct *im, uint32_t color) {
    uint32_t closest = 0, closestDistance = UINT32_MAX;

    for (uint32_t i = 0; i <= im->mask; i++) {
        auto entry = im->pal[i];
        auto distance = image_get_rgb_euclidean_dist_sq(image_get_bgra_red(color), image_get_bgra_green(color), image_get_bgra_blue(color),
                                                        image_get_bgra_red(entry), image_get_bgra_green(entry), image_get_bgra_blue(entry));
        if (distance < closestDistance) {
            closestDistance = distance;
            closest = i;
        }
    }

    return closest;
}

bool FontUsesColor(int32_t qb64_fh, const img_struct *im) {
    return qb64_fh >= 32 && (fontflags[qb64_fh] & FONT_LOAD_COLOR) && FontCanDrawColor(im);
}

/// @brief Lays out glyphs from left to right
/// @param fnt The font
/// @param keys The glyphs as returned by Font::Shape()
/// @param isMonochrome Use bitmaps without anti-aliasing?
/// @param callback Called with each glyph, its pen position, and the position to draw the left side at. Returning false stops the process
template <typename Callback> static void FontLayoutGlyphs(FontManager::Font *fnt, const std::vector<char32_t> &keys, bool isMonochrome, Callback callback) {
    auto hasKerning = FT_HAS_KERNING(fnt->face);
    FontManager::Font::Glyph *previousGlyph = nullptr;
    FT_Pos penX = 0;

    for (auto key : keys) {
        auto glyph = fnt->GetGlyph(key, isMonochrome);
        if (!glyph)
            continue;

        auto left = penX + glyph->bitmap->bearing.x;
        auto advance = glyph->bitmap->advanceWidth;
        if (fnt->monospaceWidth) {
            left += (fnt->monospaceWidth >> 1) - (glyph->bitmap->advanceWidth >> 1);
            advance = fnt->monospaceWidth;
        } else if (hasKerning && previousGlyph) {
            FT_Vector delta;
            FT_Get_Kerning(fnt->face, previousGlyph->index, glyph->index, FT_KERNING_DEFAULT, &delta);
            penX += delta.x >> 6;
            left += delta.x >> 6;
        }

        if (!callback(glyph, penX, left))
            break;

        penX += advance;
        previousGlyph = glyph;
    }
}

/// @brief Draws a string that went through Font::Shape(). The font manager has to be locked by the caller
/// @param maxWidth Glyphs that do not completely fit into this are not drawn. Zero means that there is no limit
static void FontDrawGlyphsColor(FontManager::Font *fnt, const std::vector<char32_t> &keys, int32_t x, int32_t y, int32_t maxWidth, bool clip) {
    auto im = write_page;
    auto isPaletted = im->bytes_per_pixel == 1;
    auto isMonochrome = isPaletted || im->alpha_disabled || (fnt->options & FONT_LOAD_DONTBLEND);
    auto foreground = isPaletted ? im->pal[im->color & im->mask] : im->color;
    auto width = fnt->GetGlyphsPixelWidth(keys.data(), keys.size());
    auto height = fnt->defaultHeight;

    if (maxWidth && maxWidth < width)
        width = maxWidth;
    if (width < 1 || height < 1)
        return;

    std::vector<uint32_t> pixels(size_t(width) * size_t(height));
    FontLayoutGlyphs(fnt, keys, isMonochrome, [&](FontManager::Font::Glyph *glyph, FT_Pos penX, FT_Pos left) {
        if (maxWidth && penX + (fnt->monospaceWidth ? fnt->monospaceWidth : glyph->bitmap->size.x) > maxWidth)
            return false;
        glyph->RenderColorBitmap(pixels.data(), width, height, left, fnt->baseline - glyph->bitmap->bearing.y, foreground, fnt);
        return true;
    });

    FontDrawBGRA(x, y, int32_t(width), int32_t(height), pixels.data(), clip);
}

void FontDrawTextColorASCII(int32_t qb64_fh, int32_t x, int32_t y, const uint8_t *text, int32_t length, bool clip) {
    if (length < 1)
        return;

    static thread_local Unicode::Transcoder utf32;
    utf32.DecodeCP437(std::span<const uint8_t>(text, length));

    libqb_mutex_guard lock(fontManager.m);

    auto fnt = fontManager.fonts[font[qb64_fh]];
    FontDrawGlyphsColor(fnt, fnt->Shape(utf32.Codepoints().data(), utf32.Codepoints().size()), x, y, 0, clip);
}

void FontDrawBGRA(int32_t x, int32_t y, int32_t width, int32_t height, const uint32_t *pixels, bool clip) {
    auto im = write_page;
    auto background = im->background_color;

    auto plot = [&](int32_t px, int32_t py, uint32_t color) {
        if (clip)
            pset_and_clip(px, py, color);
        else if (px >= 0 && py >= 0 && px < im->width && py < im->height)
            pset(px, py, color);
    };

    if (im->bytes_per_pixel == 1) {
        std::unordered_map<uint32_t, uint32_t> closest;
        closest[image_get_bgra_bgr(im->pal[im->color & im->mask])] = im->color; // make sure that this one always matches exactly

        auto findClosest = [&](uint32_t color) {
            color = image_get_bgra_bgr(color);
            auto [entry, inserted] = closest.try_emplace(color, 0);
            if (inserted)
                entry->second = FontClosestColor(im, color);
            return entry->second;
        };

        for (int32_t py = 0; py < height; py++) {
            for (int32_t px = 0; px < width; px++) {
                auto pixel = *pixels++;
                auto isSet = image_get_bgra_alpha(pixel) >= 128;
                if (isSet && im->print_mode != 2)
                    plot(x + px, y + py, findClosest(pixel));
                else if (!isSet && im->print_mode != 1)
                    plot(x + px, y + py, background);
            }
        }

        return;
    }

    uint32_t foregroundAlpha = image_get_bgra_alpha(im->color), backgroundAlpha = image_get_bgra_alpha(background);

    for (int32_t py = 0; py < height; py++) {
        for (int32_t px = 0; px < width; px++) {
            auto pixel = *pixels++;
            uint32_t alpha = image_get_bgra_alpha(pixel);

            if (im->print_mode == 2) { // only background
                if (alpha != 255)
                    plot(x + px, y + py, image_set_bgra_alpha(background, uint8_t((255 - alpha) * backgroundAlpha / 255)));
                continue;
            }

            pixel = image_set_bgra_alpha(pixel, uint8_t(alpha * foregroundAlpha / 255));
            if (im->print_mode == 1) { // keep background
                if (alpha)
                    plot(x + px, y + py, pixel);
            } else { // fill background
                plot(x + px, y + py, image_blend_bgra(pixel, background));
            }
        }
    }
}

/// @brief Return the true font height in pixel
/// @param qb64_fh A QB64 font handle (this can be a builtin font as well)
/// @param passed Optional arguments flag
/// @return The height in pixels
int32_t func__UFontHeight(int32_t qb64_fh, int32_t passed) {
    libqb_mutex_guard lock(fontManager.m);

    if (is_error_pending())
        return 0;

    if (passed) {
        // Check if a valid font handle was passed
        if (!IS_VALID_QB64_FONT_HANDLE(qb64_fh)) {
            error(QB_ERROR_INVALID_HANDLE);
            return 0;
        }
    } else {
        qb64_fh = write_page->font; // else get the current write page font handle
    }

    if (qb64_fh < 32)
        return fontheight[qb64_fh];

    // Note: We don't check the validity of the font handle here because it is already checked in libqb.
    // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(font[qb64_fh]));

    // Else we will return the FreeType font height
    auto fnt = fontManager.fonts[font[qb64_fh]];
    auto face = fnt->face;

    if (FT_IS_SCALABLE(face) && !(fnt->options & FONT_LOAD_COLOR))
        return FT_MulDiv(((FT_Long)face->ascender - (FT_Long)face->descender), (FT_Long)fnt->defaultHeight, (FT_Long)face->units_per_EM);

    return fnt->defaultHeight;
}

/// @brief A part of a string that is either an emoji, or text that is drawn with a single font
struct TextSegment {
    uint32_t emojiId;    // zero for text
    std::string text;    // encoded as `encoding`
    int32_t encoding;    // UTF encoding of the text (see _UPRINTSTRING)
    size_t codepoints;   // number of codepoints (or bytes, if the encoding is zero)
    int32_t font;        // QB64 handle of the font that has the characters
    bool isCentered;     // a single character of a fallback font that has to fit into the columns of a fixed width font
};

/// @brief Checks if a font has a character
static bool FontHasCharacter(int32_t qb64_fh, char32_t cp) {
    if (qb64_fh < 32)
        return cp < 128 || Unicode::CodePage437::FromDefaultCodepoint(cp).has_value();
    return FT_Get_Char_Index(fontManager.fonts[font[qb64_fh]]->face, cp) != 0;
}

/// @brief Splits a string based on which font of the fallback list is needed to draw it
/// @return Nothing if the font on its own is enough, or if the arguments are not valid. The regular code deals with it in that case
static std::vector<TextSegment> SplitText(const qbs *text, int32_t utf_encoding, int32_t qb64_fh) {
    std::vector<TextSegment> segments;

    if (is_error_pending() || !text->len || !IS_VALID_UTF_ENCODING(utf_encoding) || !IS_VALID_QB64_FONT_HANDLE(qb64_fh) || !FontHasFallbacks(qb64_fh))
        return segments;

    auto isNeeded = false;
    auto isFixedWidth = fontwidth[qb64_fh] > 0;
    auto addEmoji = [&](const EmojiMatch &match) {
        segments.push_back({match.id, {}, 0, match.length, qb64_fh, false});
        isNeeded = true;
    };
    auto addText = [&](const void *data, size_t bytes, int32_t encoding, int32_t fh) {
        auto isCentered = isFixedWidth && fh != qb64_fh;
        if (segments.empty() || segments.back().emojiId || segments.back().font != fh || isCentered)
            segments.push_back({0, {}, encoding, 0, fh, isCentered});
        segments.back().text.append(static_cast<const char *>(data), bytes);
        segments.back().codepoints++;
        isNeeded = isNeeded || fh != qb64_fh;
    };

    EmojiMatch match;

    if (utf_encoding == 0) {
        // Same as PRINT: code page 437 text with UTF-8 emoji in it
        for (size_t i = 0; i < size_t(text->len);) {
            if (EmojiMatchUTF8(text->chr + i, text->len - i, match)) {
                addEmoji(match);
                i += match.length;
            } else {
                addText(text->chr + i, 1, 0, qb64_fh);
                i++;
            }
        }
    } else {
        static thread_local Unicode::Transcoder utf32;
        std::u32string codepoints;
        std::span<const uint8_t> bytes(text->chr, text->len);

        if (utf_encoding == 32) {
            codepoints.resize(bytes.size() / sizeof(char32_t));
            memcpy(codepoints.data(), bytes.data(), codepoints.size() * sizeof(char32_t));
        } else if (utf_encoding == 16 ? utf32.DecodeUTF16(bytes) : utf32.DecodeUTF8(bytes)) {
            codepoints.assign(utf32.Codepoints().begin(), utf32.Codepoints().end());
        }

        for (size_t i = 0; i < codepoints.size();) {
            auto cp = codepoints[i];
            size_t length = 1;
            auto fh = qb64_fh;

            // Symbols that are not necessarily an emoji are normal text, as long as the font has them. A color font can have its own emoji too
            auto isEmoji = EmojiMatchUTF32(codepoints.data() + i, codepoints.size() - i, match);
            if (isEmoji)
                length = match.length;

            {
                libqb_mutex_guard lock(fontManager.m);
                auto isColorFont = qb64_fh >= 32 && (fontManager.fonts[font[qb64_fh]]->options & FONT_LOAD_COLOR);
                if (isEmoji && (!match.preferred || isColorFont) && FontHasCharacter(qb64_fh, cp))
                    isEmoji = false;

                if (!isEmoji && !FontHasCharacter(qb64_fh, cp)) {
                    for (auto fallback : fontManager.fallbacks[qb64_fh]) {
                        if (FontHasCharacter(fallback, cp)) {
                            fh = fallback;
                            break;
                        }
                    }
                }
            }

            if (isEmoji) {
                addEmoji(match);
                i += length;
                continue;
            }

            for (; length; length--, i++)
                addText(&codepoints[i], sizeof(char32_t), 32, fh);
        }
    }

    if (!isNeeded)
        segments.clear();

    return segments;
}

/// @brief Makes a temporary string that is only valid for as long as the segment is
static qbs SegmentToString(TextSegment &segment) {
    qbs str = {};
    str.chr = reinterpret_cast<uint8_t *>(segment.text.data());
    str.len = int32_t(segment.text.size());
    return str;
}

/// @brief Returns the width of a segment in pixels
/// @param qb64_fh The font of the whole string
/// @param natural Optional. Receives the width without the space that was added to fill the columns of a fixed width font
static int32_t SegmentWidth(TextSegment &segment, int32_t qb64_fh, int32_t *natural = nullptr) {
    auto cellWidth = fontwidth[qb64_fh];
    int32_t width;

    if (segment.emojiId) {
        width = EmojiPixelWidth(cellWidth, fontheight[qb64_fh]);
    } else {
        auto str = SegmentToString(segment);
        width = func__UPrintWidth(&str, segment.encoding, segment.font, 1 | 2);
    }

    if (natural)
        *natural = width;

    // Characters can be a bit wider than a column (these overlap), but for example Chinese ones need two of them
    if (segment.isCentered)
        width = cellWidth * std::max((width + cellWidth * 3 / 4 - 1) / cellWidth, 1);

    return width;
}

/// @brief Returns how far below the top of the text _UPRINTSTRING puts the baseline
static int32_t FontUPrintBaseline(int32_t qb64_fh) {
    if (qb64_fh < 32)
        return qb64_fh == 8 ? 7 : (qb64_fh == 14 ? 11 : 12);

    libqb_mutex_guard lock(fontManager.m);
    auto fnt = fontManager.fonts[font[qb64_fh]];
    if (FT_IS_SCALABLE(fnt->face) && !(fnt->options & FONT_LOAD_COLOR))
        return int32_t(FT_Pos(fnt->face->ascender) * fnt->defaultHeight / FT_Pos(fnt->face->units_per_EM));
    return int32_t(fnt->baseline);
}

/// @brief Returns the text width in pixels
/// @param text The text to calculate the width for
/// @param utf_encoding The UTF encoding of the text (0 = ASCII, 8 = UTF-8, 16 - UTF-16, 32 = UTF-32)
/// @param qb64_fh A QB64 font handle (this can be a builtin font as well)
/// @param passed Optional arguments flag
/// @return The width in pixels
int32_t func__UPrintWidth(const qbs *text, int32_t utf_encoding, int32_t qb64_fh, int32_t passed) {
    static Unicode::Transcoder utf32;

    auto actual_fh = (passed & 2) ? qb64_fh : int32_t(write_page->font);
    if (auto segments = SplitText(text, (passed & 1) ? utf_encoding : 0, actual_fh); !segments.empty()) {
        int32_t width = 0;
        for (auto &segment : segments)
            width += SegmentWidth(segment, actual_fh);
        return width;
    }

    libqb_mutex_guard lock(fontManager.m);

    if (is_error_pending() || !text->len)
        return 0;

    // Check UTF argument
    if (passed & 1) {
        if (!IS_VALID_UTF_ENCODING(utf_encoding)) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return 0;
        }
    } else {
        utf_encoding = 0;
    }

    // Check if a valid font handle was passed
    if (passed & 2) {
        if (!IS_VALID_QB64_FONT_HANDLE(qb64_fh)) {
            error(QB_ERROR_INVALID_HANDLE);
            return 0;
        }
    } else {
        qb64_fh = write_page->font; // else get the current write page font handle
    }

    // Convert the string to UTF-32 if needed
    char32_t const *str32 = nullptr;
    size_t codepoints = 0;

    switch (utf_encoding) {
    case 32: // UTF-32: no conversion needed
        str32 = (char32_t *)text->chr;
        codepoints = text->len / sizeof(char32_t);
        break;

    case 16: // UTF-16: conversion required
        if (utf32.DecodeUTF16(std::span<const uint8_t>(text->chr, text->len))) {
            str32 = utf32.Codepoints().data();
            codepoints = utf32.Codepoints().size();
        }
        break;

    case 8: // UTF-8: conversion required
        if (utf32.DecodeUTF8(std::span<const uint8_t>(text->chr, text->len))) {
            str32 = utf32.Codepoints().data();
            codepoints = utf32.Codepoints().size();
        }
        break;

    default: // ASCII: conversion required
        utf32.DecodeCP437(std::span<const uint8_t>(text->chr, text->len));
        str32 = utf32.Codepoints().data();
        codepoints = utf32.Codepoints().size();
    }

    if (qb64_fh < 32)
        return (int32_t)(codepoints * fontwidth[qb64_fh]);

    // Note: We don't check the validity of the font handle here because it is already checked in libqb.
    // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(font[qb64_fh]));

    return (int32_t)fontManager.fonts[font[qb64_fh]]->GetStringPixelWidth(str32, codepoints);
}

/// @brief Returns the vertical line spacing in pixels (font height + extra pixels if any)
/// @param qb64_fh A QB64 font handle (this can be a builtin font as well)
/// @param passed Optional arguments flag
/// @return The vertical spacing in pixels
int32_t func__ULineSpacing(int32_t qb64_fh, int32_t passed) {
    libqb_mutex_guard lock(fontManager.m);

    if (is_error_pending())
        return 0;

    if (passed) {
        // Check if a valid font handle was passed
        if (!IS_VALID_QB64_FONT_HANDLE(qb64_fh)) {
            error(QB_ERROR_INVALID_HANDLE);
            return 0;
        }
    } else {
        qb64_fh = write_page->font; // else get the current write page font handle
    }

    if (qb64_fh < 32)
        return fontheight[qb64_fh];

    // Note: We don't check the validity of the font handle here because it is already checked in libqb.
    // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(font[qb64_fh]));

    auto fnt = fontManager.fonts[font[qb64_fh]];
    auto face = fnt->face;

    if (FT_IS_SCALABLE(face) && !(fnt->options & FONT_LOAD_COLOR))
        return FT_MulDiv((FT_Long)face->height, (FT_Long)fnt->defaultHeight, (FT_Long)face->units_per_EM);

    return fnt->defaultHeight;
}

/// @brief Converts a position to pixels based on the current VIEW and WINDOW settings
static void ResolvePosition(int32_t &start_x, int32_t &start_y) {
    if (write_page->clipping_or_scaling) {
        if (write_page->clipping_or_scaling == 2) {
            start_x = qbr_float_to_long((float)start_x * write_page->scaling_x + write_page->scaling_offset_x) + write_page->view_offset_x;
            start_y = qbr_float_to_long((float)start_y * write_page->scaling_y + write_page->scaling_offset_y) + write_page->view_offset_y;
        } else {
            start_x += write_page->view_offset_x;
            start_y += write_page->view_offset_y;
        }
    }
}

/// @brief This renders text on an active destination (graphics mode only) using the currently selected color
/// @param start_x The starting x position
/// @param start_y The starting y position
/// @param text The text that needs to be rendered
/// @param max_width [optional] The maximum width of the text (rendering will be clipped beyond width)
/// @param utf_encoding [optional] The UTF encoding of the text (0 = ASCII, 8 = UTF-8, 16 - UTF-16, 32 = UTF-32)
/// @param qb64_fh [optional] A QB64 font handle (this can be a builtin font as well)
/// @param dst_img [optional] A QB64 image handle (zero designates current SCREEN page)
/// @param passed Optional arguments flag
/// @param is_resolved True if the position is in pixels, i.e. VIEW and WINDOW have already been taken care of
static void UPrintString(int32_t start_x, int32_t start_y, const qbs *text, int32_t max_width, int32_t utf_encoding, int32_t qb64_fh, int32_t dst_img,
                         int32_t passed, bool is_resolved) {
    static Unicode::Transcoder utf32;
    libqb_mutex_guard lock(fontManager.m);

    if (is_error_pending() || !text->len)
        return;

    // Check max width
    if (passed & 1) {
        if (max_width < 1) {
            return;
        }
    } else {
        max_width = 0;
    }

    // Check UTF argument
    if (passed & 2) {
        if (!IS_VALID_UTF_ENCODING(utf_encoding)) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return;
        }
    } else {
        utf_encoding = 0;
    }

    int32_t old_dst_img;

    if (passed & 8) {
        old_dst_img = func__dest();
        sub__dest(dst_img);
    }

    // Check if we are in text mode and generate an error if we are
    if (write_page->text) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        if (passed & 8)
            sub__dest(old_dst_img);
        return;
    }

    // image_log_trace("Graphics mode set. Proceeding...");

    // Check if a valid font handle was passed
    if (passed & 4) {
        if (!IS_VALID_QB64_FONT_HANDLE(qb64_fh)) {
            error(QB_ERROR_INVALID_HANDLE);
            if (passed & 8)
                sub__dest(old_dst_img);
            return;
        }
    } else {
        qb64_fh = write_page->font; // else get the current write page font handle
    }

    // Convert the string to UTF-32 if needed
    char32_t const *str32 = nullptr;
    size_t codepoints = 0;

    switch (utf_encoding) {
    case 32: // UTF-32: no conversion needed
        // image_log_trace("UTF-32 string. Skipping conversion");
        str32 = (char32_t *)text->chr;
        codepoints = text->len / sizeof(char32_t);
        break;

    case 16: // UTF-16: conversion required
        // image_log_trace("UTF-16 string. Converting to UTF32");
        if (utf32.DecodeUTF16(std::span<const uint8_t>(text->chr, text->len))) {
            str32 = utf32.Codepoints().data();
            codepoints = utf32.Codepoints().size();
        }
        break;

    case 8: // UTF-8: conversion required
        // image_log_trace("UTF-8 string. Converting to UTF32");
        if (utf32.DecodeUTF8(std::span<const uint8_t>(text->chr, text->len))) {
            str32 = utf32.Codepoints().data();
            codepoints = utf32.Codepoints().size();
        }
        break;

    default: // ASCII: conversion required
        // image_log_trace("ASCII string. Converting to UTF32");
        utf32.DecodeCP437(std::span<const uint8_t>(text->chr, text->len));
        str32 = utf32.Codepoints().data();
        codepoints = utf32.Codepoints().size();
    }

    if (!codepoints) {
        if (passed & 8)
            sub__dest(old_dst_img);
        return;
    }

    if (FontUsesColor(qb64_fh, write_page)) {
        auto fnt = fontManager.fonts[font[qb64_fh]];
        if (!is_resolved)
            ResolvePosition(start_x, start_y);
        FontDrawGlyphsColor(fnt, fnt->Shape(str32, codepoints), start_x, start_y, max_width, true);
        if (passed & 8)
            sub__dest(old_dst_img);
        return;
    }

    std::vector<char32_t> shaped;
    if (qb64_fh >= 32 && fontManager.fonts[font[qb64_fh]]->NeedsShaping()) {
        shaped = fontManager.fonts[font[qb64_fh]]->Shape(str32, codepoints);
        str32 = shaped.data();
        codepoints = shaped.size();
    }

    FontManager::Font *fnt = nullptr;
    FT_Face face = nullptr;
    FT_Vector strPixSize, pen;

    if (qb64_fh < 32) {
        strPixSize.x = codepoints * 8;
        strPixSize.y = qb64_fh;
        pen.x = pen.y = 0;
        // image_log_trace("Using built-in font %i", qb64_fh);
    } else {
        // Note: We don't check the validity of the font handle here because it is already checked in libqb.
        // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(font[qb64_fh]));
        fnt = fontManager.fonts[font[qb64_fh]];
        face = fnt->face;
        strPixSize.x = fnt->GetGlyphsPixelWidth(str32, codepoints);
        pen.x = 0;
        if (FT_IS_SCALABLE(face) && !(fnt->options & FONT_LOAD_COLOR)) {
            strPixSize.y = FT_MulDiv(((FT_Long)face->ascender - (FT_Long)face->descender), (FT_Long)fnt->defaultHeight, (FT_Long)face->units_per_EM);
            pen.y = ((FT_Pos)face->ascender * fnt->defaultHeight) / (FT_Pos)face->units_per_EM;
        } else {
            strPixSize.y = fnt->defaultHeight;
            pen.y = fnt->baseline;
        }

        // image_log_trace("pen.y = %i", pen.y);
        // image_log_trace("Using custom font. Scalable = %i", FT_IS_SCALABLE(face));
    }

    if (max_width && max_width < strPixSize.x)
        strPixSize.x = max_width;

    auto drawBuf = (uint8_t *)calloc(strPixSize.x, strPixSize.y);
    if (!drawBuf) {
        if (passed & 8)
            sub__dest(old_dst_img);
        return;
    }

    // image_log_trace("Allocated (%lu x %lu) buffer", strPixSize.x, strPixSize.y);

    auto isMonochrome = (write_page->bytes_per_pixel == 1) || ((write_page->bytes_per_pixel == 4) && (write_page->alpha_disabled)) ||
                        (fontflags[qb64_fh] & FONT_LOAD_DONTBLEND); // do we need to do monochrome rendering?

    if (qb64_fh < 32) {
        // Render using a built-in font
        // image_log_trace("Rendering using built-in font");

        FT_Vector draw, pixmap;
        uint8_t const *builtinFont = nullptr;

        for (size_t i = 0; i < codepoints; i++) {
            auto cp = str32[i];

            if (cp > 127) {
                if (auto glyph = Unicode::CodePage437::FromDefaultCodepoint(cp))
                    cp = *glyph;
                else
                    cp = '?';
            }

            if (max_width && pen.x + 8 > start_x + max_width)
                break;

            switch (qb64_fh) {
            case 8:
                builtinFont = &charset8x8[cp][0][0];
                break;

            case 14:
                builtinFont = &charset8x16[cp][1][0];
                break;

            case 16:
                builtinFont = &charset8x16[cp][0][0];
            }

            for (draw.y = pen.y, pixmap.y = 0; pixmap.y < qb64_fh; draw.y++, pixmap.y++) {
                for (draw.x = pen.x, pixmap.x = 0; pixmap.x < 8; draw.x++, pixmap.x++) {
                    *(drawBuf + strPixSize.x * draw.y + draw.x) = *builtinFont++;
                }
            }

            pen.x += 8;
        }
    } else {
        // Render using custom font
        // image_log_trace("Rendering using TrueType font");

        if (fnt->monospaceWidth) {
            // Monospace rendering
            for (size_t i = 0; i < codepoints; i++) {
                auto cp = str32[i];

                auto glyph = fnt->GetGlyph(cp, isMonochrome);
                if (glyph) {
                    if (max_width && pen.x + fnt->monospaceWidth > start_x + max_width)
                        break;

                    glyph->RenderBitmap(drawBuf, strPixSize.x, strPixSize.y,
                                        pen.x + glyph->bitmap->bearing.x + (fnt->monospaceWidth >> 1) - (glyph->bitmap->advanceWidth >> 1),
                                        pen.y - glyph->bitmap->bearing.y);
                    pen.x += fnt->monospaceWidth;
                }
            }
        } else {
            // Variable width rendering
            auto hasKerning = FT_HAS_KERNING(fnt->face); // set to true if font has kerning info
            FontManager::Font::Glyph *glyph = nullptr;
            FontManager::Font::Glyph *previousGlyph = nullptr;

            for (size_t i = 0; i < codepoints; i++) {
                auto cp = str32[i];

                glyph = fnt->GetGlyph(cp, isMonochrome);
                if (glyph) {

                    if (max_width && pen.x + glyph->bitmap->size.x > start_x + max_width)
                        break;

                    // Add kerning advance width if kerning table is available
                    if (hasKerning && previousGlyph && glyph) {
                        FT_Vector delta;
                        FT_Get_Kerning(fnt->face, previousGlyph->index, glyph->index, FT_KERNING_DEFAULT, &delta);
                        pen.x += delta.x >> 6;
                    }

                    glyph->RenderBitmap(drawBuf, strPixSize.x, strPixSize.y, pen.x + glyph->bitmap->bearing.x, pen.y - glyph->bitmap->bearing.y);
                    pen.x += glyph->bitmap->advanceWidth; // add advance width
                    previousGlyph = glyph;                // save the current glyph pointer for use later
                }
            }
        }
    }

    // Resolve coordinates based on current viewport settings
    if (!is_resolved)
        ResolvePosition(start_x, start_y);

    auto alphaSrc = drawBuf;

    // 8-bit / alpha-disabled 32-bit / dont-blend (alpha may still be applied)
    if (isMonochrome) {
        switch (write_page->print_mode) {
        case 3:
            for (pen.y = 0; pen.y < strPixSize.y; pen.y++) {
                for (pen.x = 0; pen.x < strPixSize.x; pen.x++) {
                    if (*alphaSrc++)
                        pset_and_clip(start_x + pen.x, start_y + pen.y, write_page->color);
                    else
                        pset_and_clip(start_x + pen.x, start_y + pen.y, write_page->background_color);
                }
            }
            break;

        case 1:
            for (pen.y = 0; pen.y < strPixSize.y; pen.y++) {
                for (pen.x = 0; pen.x < strPixSize.x; pen.x++) {
                    if (*alphaSrc++)
                        pset_and_clip(start_x + pen.x, start_y + pen.y, write_page->color);
                }
            }
            break;

        case 2:
            for (pen.y = 0; pen.y < strPixSize.y; pen.y++) {
                for (pen.x = 0; pen.x < strPixSize.x; pen.x++) {
                    if (!(*alphaSrc++))
                        pset_and_clip(start_x + pen.x, start_y + pen.y, write_page->background_color);
                }
            }
        }
    } else {
        uint32_t a = image_get_bgra_alpha(write_page->color) + 1;
        uint32_t a2 = image_get_bgra_alpha(write_page->background_color) + 1;
        uint32_t z = image_get_bgra_bgr(write_page->color);
        uint32_t z2 = image_get_bgra_bgr(write_page->background_color);

        switch (write_page->print_mode) {
        case 3: {
            float alpha1 = image_get_bgra_alpha(write_page->color);
            float r1 = image_get_bgra_red(write_page->color);
            float g1 = image_get_bgra_green(write_page->color);
            float b1 = image_get_bgra_blue(write_page->color);
            float alpha2 = image_get_bgra_alpha(write_page->background_color);
            float r2 = image_get_bgra_red(write_page->background_color);
            float g2 = image_get_bgra_green(write_page->background_color);
            float b2 = image_get_bgra_blue(write_page->background_color);
            float dr = r2 - r1;
            float dg = g2 - g1;
            float db = b2 - b1;
            float da = alpha2 - alpha1;
            float cw =
                alpha1 ? alpha2 / alpha1 : 100000; // color weight multiplier, avoids seeing black when transitioning from RGBA(?,?,?,255) to RGBA(0,0,0,0)

            for (pen.y = 0; pen.y < strPixSize.y; pen.y++) {
                for (pen.x = 0; pen.x < strPixSize.x; pen.x++) {
                    float d = *alphaSrc++;
                    d = 255 - d;
                    d /= 255.0f;
                    float alpha3 = alpha1 + da * d;
                    d *= cw;
                    if (d > 1.0f)
                        d = 1.0f;
                    float r3 = r1 + dr * d;
                    float g3 = g1 + dg * d;
                    float b3 = b1 + db * d;
                    pset_and_clip(start_x + pen.x, start_y + pen.y,
                                  image_make_bgra(qbr_float_to_long(r3), qbr_float_to_long(g3), qbr_float_to_long(b3), qbr_float_to_long(alpha3)));
                }
            }
        } break;

        case 1:
            for (pen.y = 0; pen.y < strPixSize.y; pen.y++) {
                for (pen.x = 0; pen.x < strPixSize.x; pen.x++) {
                    if (*alphaSrc)
                        pset_and_clip(start_x + pen.x, start_y + pen.y, ((*alphaSrc * a) >> 8 << 24) + z);
                    ++alphaSrc;
                }
            }
            break;

        case 2:
            for (pen.y = 0; pen.y < strPixSize.y; pen.y++) {
                for (pen.x = 0; pen.x < strPixSize.x; pen.x++) {
                    if (*alphaSrc != 255)
                        pset_and_clip(start_x + pen.x, start_y + pen.y, (((255 - *alphaSrc) * a2) >> 8 << 24) + z2);
                    ++alphaSrc;
                }
            }
        }
    }

    free(drawBuf);

    if (passed & 8)
        sub__dest(old_dst_img);
}

void sub__UPrintString(int32_t start_x, int32_t start_y, const qbs *text, int32_t max_width, int32_t utf_encoding, int32_t qb64_fh, int32_t dst_img,
                       int32_t passed) {
    if (!is_error_pending() && (!(passed & 1) || max_width > 0)) {
        auto old_dst_img = func__dest();
        if (passed & 8)
            sub__dest(dst_img);

        auto actual_fh = (passed & 4) ? qb64_fh : int32_t(write_page->font);
        std::vector<TextSegment> segments;
        if (!is_error_pending() && !write_page->text)
            segments = SplitText(text, (passed & 2) ? utf_encoding : 0, actual_fh);

        if (!segments.empty()) {
            auto height = fontheight[actual_fh];
            auto fullHeight = func__UFontHeight(actual_fh, 1); // TrueType fonts can be drawn higher than their nominal height here
            auto baseline = FontUPrintBaseline(actual_fh);
            auto remaining = (passed & 1) ? max_width : INT32_MAX;
            auto im = write_page;

            ResolvePosition(start_x, start_y);
            for (auto &segment : segments) {
                int32_t natural;
                auto width = SegmentWidth(segment, actual_fh, &natural);
                auto isMainFont = !segment.emojiId && segment.font == actual_fh;
                if (!isMainFont && width > remaining)
                    break;

                // Other fonts can have a different height, so fill the background here in order to have the same one for all of the text
                auto print_mode = im->print_mode;
                if (!isMainFont && print_mode == 3) {
                    for (int32_t y = 0; y < fullHeight; y++) {
                        for (int32_t x = 0; x < width; x++)
                            pset_and_clip(start_x + x, start_y + y, im->background_color);
                    }
                    im->print_mode = 1;
                }

                if (segment.emojiId) {
                    EmojiDraw(actual_fh, segment.emojiId, start_x, start_y + (fullHeight - height) / 2, width, height, true);
                } else {
                    auto str = SegmentToString(segment);
                    auto x = start_x, y = start_y;
                    if (!isMainFont) {
                        x += (width - natural) / 2;
                        y += baseline - FontUPrintBaseline(segment.font);
                    }
                    UPrintString(x, y, &str, isMainFont ? std::min(width, remaining) : 0, segment.encoding, segment.font, 0, isMainFont ? 1 | 2 | 4 : 2 | 4,
                                 true);
                }

                im->print_mode = print_mode;
                start_x += width;
                remaining -= width;
                if (remaining <= 0)
                    break;
            }
        }

        if (passed & 8)
            sub__dest(old_dst_img);
        if (!segments.empty())
            return;
    }

    UPrintString(start_x, start_y, text, max_width, utf_encoding, qb64_fh, dst_img, passed, false);
}

/// @brief Calculate the starting pixel positions of each codepoint to an array. First one being zero.
/// This also calculates the pixel position of the last + 1 character.
/// @param text Text for which the data needs to be calculated. This can be unicode encoded
/// @param arr A QB64 LONG array. This should be codepoints + 1 long. If the array is shorter additional calculated data is ignored
/// @param utf_encoding The UTF encoding of the text (0 = ASCII, 8 = UTF-8, 16 - UTF-16, 32 = UTF-32)
/// @param qb64_fh A QB64 font handle (this can be a builtin font as well)
/// @param passed Optional arguments flag
/// @return Total codepoints in `text`
int32_t func__UCharPos(const qbs *text, void *arr, int32_t utf_encoding, int32_t qb64_fh, int32_t passed) {
    static Unicode::Transcoder utf32;

    auto actual_fh = (passed & 4) ? qb64_fh : int32_t(write_page->font);
    if (auto segments = SplitText(text, (passed & 2) ? utf_encoding : 0, actual_fh); !segments.empty()) {
        // All codepoints (or bytes) of an emoji are at the same position
        auto element = (passed & 1) ? (uint32_t *)((byte_element_struct *)arr)->offset : nullptr;
        auto elements = element ? size_t(((byte_element_struct *)arr)->length) / sizeof(uint32_t) : 0;
        size_t index = 0;
        uint32_t x = 0;

        for (auto &segment : segments) {
            std::vector<uint32_t> positions(segment.codepoints + 1);
            if (!segment.emojiId && !segment.isCentered) {
                byte_element_struct target = {};
                target.offset = decltype(target.offset)(positions.data());
                target.length = decltype(target.length)(positions.size() * sizeof(uint32_t));
                auto str = SegmentToString(segment);
                func__UCharPos(&str, &target, segment.encoding, segment.font, 1 | 2 | 4);
            }
            for (size_t i = 0; i < segment.codepoints; i++, index++) {
                if (index < elements)
                    element[index] = x + positions[i];
            }
            x += SegmentWidth(segment, actual_fh);
        }

        if (index < elements)
            element[index] = x;
        return int32_t(index);
    }

    libqb_mutex_guard lock(fontManager.m);

    if (is_error_pending() || !text->len)
        return 0;

    // Check if have an array to work with
    // If not then simply return the count of codepoints later
    if (!(passed & 1)) {
        // image_log_trace("Array not passed");
        arr = nullptr;
    }

    // Check UTF argument
    if (passed & 2) {
        if (!IS_VALID_UTF_ENCODING(utf_encoding)) {
            error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
            return 0;
        }
    } else {
        utf_encoding = 0;
    }

    // Check if a valid font handle was passed
    if (passed & 4) {
        if (!IS_VALID_QB64_FONT_HANDLE(qb64_fh)) {
            error(QB_ERROR_INVALID_HANDLE);
            return 0;
        }
    } else {
        qb64_fh = write_page->font; // else get the current write page font handle
    }

    // Convert the string to UTF-32 if needed
    char32_t const *str32 = nullptr;
    size_t codepoints = 0;

    switch (utf_encoding) {
    case 32: // UTF-32: no conversion needed
        str32 = (char32_t *)text->chr;
        codepoints = text->len / sizeof(char32_t);
        break;

    case 16: // UTF-16: conversion required
        if (utf32.DecodeUTF16(std::span<const uint8_t>(text->chr, text->len))) {
            str32 = utf32.Codepoints().data();
            codepoints = utf32.Codepoints().size();
        }
        break;

    case 8: // UTF-8: conversion required
        if (utf32.DecodeUTF8(std::span<const uint8_t>(text->chr, text->len))) {
            str32 = utf32.Codepoints().data();
            codepoints = utf32.Codepoints().size();
        }
        break;

    default: // ASCII: conversion required
        utf32.DecodeCP437(std::span<const uint8_t>(text->chr, text->len));
        str32 = utf32.Codepoints().data();
        codepoints = utf32.Codepoints().size();
    }

    // Simply return the codepoint count if we do not have any array
    if (!arr || !codepoints)
        return (int32_t)codepoints;

    auto element = (uint32_t *)((byte_element_struct *)arr)->offset;
    auto elements = ((byte_element_struct *)arr)->length / sizeof(uint32_t);
    FontManager::Font *fnt = nullptr;
    FT_Pos monospaceWidth;

    if (qb64_fh < 32) {
        monospaceWidth = 8; // built-in fonts always have a width of 8
    } else {
        // IMAGE_DEBUG_CHECK(IS_VALID_FONT_HANDLE(font[qb64_fh]));
        fnt = fontManager.fonts[font[qb64_fh]];
        monospaceWidth = fnt->monospaceWidth;
    }

    if (fnt && fnt->NeedsShaping()) {
        // Several codepoints can form a single glyph here. All of those are at the position of that glyph
        auto isMonochrome =
            (write_page->bytes_per_pixel == 1) || ((write_page->bytes_per_pixel == 4) && (write_page->alpha_disabled)) || (fnt->options & FONT_LOAD_DONTBLEND);
        std::vector<size_t> clusters;
        auto keys = fnt->Shape(str32, codepoints, &clusters);
        size_t i = 0, glyphIndex = 0;
        FT_Pos end = 0, current = 0;

        FontLayoutGlyphs(fnt, keys, isMonochrome, [&](FontManager::Font::Glyph *glyph, FT_Pos penX, FT_Pos) {
            for (; i < codepoints && i < clusters[glyphIndex]; i++) {
                if (i < elements)
                    element[i] = current;
            }
            glyphIndex++;
            current = penX;
            end = penX + (monospaceWidth ? monospaceWidth : glyph->bitmap->advanceWidth);
            return true;
        });

        for (; i < codepoints; i++) {
            if (i < elements)
                element[i] = current;
        }
        if (codepoints < elements)
            element[codepoints] = end;
    } else if (monospaceWidth) {
        // image_log_trace("Calculating positions for monospaced font");

        // Fixed width font character positions
        for (size_t i = 0; i < codepoints; i++) {
            if (i < elements)
                element[i] = i * monospaceWidth;
        }

        // (element[codepoints] - 1) = the end position of the last char in the string
        if (codepoints < elements)
            element[codepoints] = codepoints * monospaceWidth;
    } else {
        // image_log_trace("Calculating positions for variable width font");

        // Variable width font character positions
        auto face = fnt->face;
        auto hasKerning = FT_HAS_KERNING(fnt->face); // set to true if font has kerning info
        FontManager::Font::Glyph *glyph = nullptr;
        FontManager::Font::Glyph *previousGlyph = nullptr;
        FT_Pos penX = 0;
        auto isMonochrome = (write_page->bytes_per_pixel == 1) || ((write_page->bytes_per_pixel == 4) && (write_page->alpha_disabled)) ||
                            (fontflags[qb64_fh] & FONT_LOAD_DONTBLEND); // monochrome or AA?

        for (size_t i = 0; i < codepoints; i++) {
            auto cp = str32[i];

            glyph = fnt->GetGlyph(cp, isMonochrome);
            if (glyph) {
                if (i < elements)
                    element[i] = penX;

                // Add kerning advance width if kerning table is available
                if (hasKerning && previousGlyph && glyph) {
                    FT_Vector delta;
                    FT_Get_Kerning(fnt->face, previousGlyph->index, glyph->index, FT_KERNING_DEFAULT, &delta);
                    penX += delta.x >> 6;
                }

                penX += glyph->bitmap->advanceWidth; // add advance width
                previousGlyph = glyph;               // save the current glyph pointer for use later
            }
        }

        // (element[codepoints] - 1) = the end position of the last char in the string
        if (codepoints < elements)
            element[codepoints] = penX;
    }

    return (int32_t)codepoints;
}

//----------------------------------------------------------------------------------------------------------------------
// Fallback lists and emoji
//----------------------------------------------------------------------------------------------------------------------

bool FontHasFallbacks(int32_t qb64_fh) {
    libqb_mutex_guard lock(fontManager.m);

    return fontManager.fallbacks.count(qb64_fh) != 0;
}

void FontForgetFallbacks(int32_t qb64_fh) {
    libqb_mutex_guard lock(fontManager.m);

    fontManager.fallbacks.erase(qb64_fh);
    for (auto it = fontManager.fallbacks.begin(); it != fontManager.fallbacks.end();) {
        std::erase(it->second, qb64_fh);
        it = it->second.empty() ? fontManager.fallbacks.erase(it) : std::next(it);
    }
}

/// @brief _FONTFALLBACK fontHandle&, fallbackFontHandle&
/// @param qb64_fh The font to add the fallback to. This can be a built-in font as well
/// @param fallback_fh The font that is used for characters that the font (and the fallbacks it already has) does not have. Zero removes all fallbacks
void sub__FontFallback(int32_t qb64_fh, int32_t fallback_fh) {
    if (is_error_pending())
        return;

    auto isLoaded = [](int32_t fh) { return fh >= 32 && fh <= lastfont && font[fh]; };

    if ((!isLoaded(qb64_fh) && qb64_fh != 8 && qb64_fh != 14 && qb64_fh != 16) || (fallback_fh && !isLoaded(fallback_fh))) {
        error(QB_ERROR_INVALID_HANDLE);
        return;
    }

    if (qb64_fh == fallback_fh) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }

    libqb_mutex_guard lock(fontManager.m);

    if (!fallback_fh) {
        fontManager.fallbacks.erase(qb64_fh);
        return;
    }

    auto &list = fontManager.fallbacks[qb64_fh];
    if (std::find(list.begin(), list.end(), fallback_fh) == list.end())
        list.push_back(fallback_fh);

    // Emoji can be in any of these
    if (qb64_fh >= 32)
        fontManager.fonts[font[qb64_fh]]->LoadLigatures();
    fontManager.fonts[font[fallback_fh]]->LoadLigatures();
}

/// @brief True if an UTF-8 string starting with this byte can be an emoji. This is just for speed
static inline bool CanStartEmoji(uint8_t byte) {
    return byte >= 0xC2 || (byte >= '0' && byte <= '9') || byte == '#' || byte == '*';
}

static void FillEmojiMatch(const Emoji::Sequence &sequence, EmojiMatch &match) {
    libqb_mutex_guard lock(fontManager.m);

    match.id = fontManager.emoji.GetId(sequence);
    match.length = sequence.length;
    match.preferred = sequence.preferred;
}

bool EmojiIsEnabled(const img_struct *im) {
    return !im->text && !im->console && FontHasFallbacks(im->font);
}

bool EmojiMatchUTF8(const uint8_t *text, size_t length, EmojiMatch &match) {
    Emoji::Sequence sequence;
    if (!length || !CanStartEmoji(text[0]) || !Emoji::ParseUTF8(text, length, sequence))
        return false;

    FillEmojiMatch(sequence, match);
    return true;
}

bool EmojiMatchUTF32(const char32_t *text, size_t length, EmojiMatch &match) {
    Emoji::Sequence sequence;
    if (!Emoji::ParseUTF32(text, length, sequence))
        return false;

    FillEmojiMatch(sequence, match);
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

void EmojiDraw(int32_t qb64_fh, uint32_t id, int32_t x, int32_t y, int32_t width, int32_t height, bool clip) {
    auto im = write_page;
    auto isPaletted = im->bytes_per_pixel == 1;
    auto foreground = isPaletted ? im->pal[im->color & im->mask] : im->color;
    std::vector<uint32_t> pixels;

    if (!FontCanDrawColor(im))
        id = Emoji::Renderer::AsText(id);

    {
        libqb_mutex_guard lock(fontManager.m);

        std::vector<Emoji::FontRef> fonts;
        auto addFont = [&](int32_t fh) {
            auto fnt = fontManager.fonts[font[fh]];
            fonts.push_back({fnt->face, &fnt->ligatures, fnt->serial, (fnt->options & FONT_LOAD_COLOR) != 0});
        };

        // The first one is the font of the text. Built-in fonts do not have any emoji
        fonts.push_back({});
        if (qb64_fh >= 32) {
            fonts.clear();
            addFont(qb64_fh);
        }
        if (auto list = fontManager.fallbacks.find(qb64_fh); list != fontManager.fallbacks.end()) {
            for (auto fallback : list->second)
                addFont(fallback);
        }

        if (!fontManager.emoji.Render(id, fonts, width, height, foreground, !isPaletted && !im->alpha_disabled, pixels))
            return;
    }

    FontDrawBGRA(x, y, width, height, pixels.data(), clip);
}
