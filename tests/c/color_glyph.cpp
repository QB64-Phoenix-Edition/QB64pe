// Tests for the color glyph renderer. See tests/fonts/make_color_fonts.py for what the fonts look like

#include <fstream>
#include <iterator>
#include <stdio.h>
#include <string>
#include <vector>

#include "color_glyph.h"
#include "ligatures.h"
#include "test.h"

static const uint32_t Red = 0xFFFF0000u, Green = 0xFF00FF00u, Blue = 0xFF0000FFu, Yellow = 0xFFFFFF00u, White = 0xFFFFFFFFu, Foreground = 0xFF204060u;

struct Font {
    std::vector<char> data;
    FT_Library library = nullptr;
    FT_Face face = nullptr;

    explicit Font(const char *name) {
        std::ifstream file(std::string("tests/fonts/") + name, std::ios::binary);
        data.assign(std::istreambuf_iterator<char>(file), {});
        Open();
    }
    explicit Font(std::vector<char> contents) : data(std::move(contents)) {
        Open();
    }
    ~Font() {
        FT_Done_FreeType(library);
    }

    void Open() {
        FT_Init_FreeType(&library);
        if (FT_New_Memory_Face(library, reinterpret_cast<const FT_Byte *>(data.data()), FT_Long(data.size()), 0, &face))
            face = nullptr;
    }
    FT_UInt Glyph(char c) const {
        return FT_Get_Char_Index(face, FT_ULong(c));
    }
};

// Resampled bitmaps are not exact
static bool is_near(uint32_t a, uint32_t b) {
    for (int shift = 0; shift < 32; shift += 8) {
        int difference = int(a >> shift & 255) - int(b >> shift & 255);
        if (difference < -4 || difference > 4)
            return false;
    }
    return true;
}

static uint32_t at(const ColorGlyph::Bitmap &bitmap, int x, int y) {
    x -= bitmap.left;
    y -= 32 - bitmap.top; // relative to the top of a line that is 32 pixels high
    if (x < 0 || y < 0 || x >= bitmap.width || y >= bitmap.height)
        return 0;
    return bitmap.pixels[size_t(y) * size_t(bitmap.width) + size_t(x)];
}

static void check_halves(const char *file, char c, uint32_t left, uint32_t right, bool usesForeground) {
    Font font(file);
    test_assert_with_name(file, font.face != nullptr);
    if (!font.face)
        return;

    test_assert_with_name(file, ColorGlyph::IsColorFont(font.face));

    ColorGlyph::Bitmap bitmap;
    test_assert_with_name(file, ColorGlyph::Render(font.face, font.Glyph(c), 32.0f, Foreground, bitmap));
    test_assert_ints_with_name(file, 32, bitmap.advance);
    test_assert_ints_with_name(file, size_t(bitmap.width) * size_t(bitmap.height), bitmap.pixels.size());
    test_assert_ints_with_name(file, usesForeground, bitmap.usesForeground);
    for (int y = 3; y < 32; y += 13) {
        test_assert_with_name(file, is_near(at(bitmap, 4, y), left));
        test_assert_with_name(file, is_near(at(bitmap, 12, y), left));
        test_assert_with_name(file, is_near(at(bitmap, 20, y), right));
        test_assert_with_name(file, is_near(at(bitmap, 28, y), right));
    }
}

void test_colr0() {
    check_halves("color-colr0.ttf", 'A', Red, Green, false);
    check_halves("color-colr0.ttf", 'B', Blue, Foreground, true);
}

void test_colr1() {
    check_halves("color-colr1.ttf", 'A', Red, Green, false);
    check_halves("color-colr1.ttf", 'B', Blue, Foreground, true);
}

void test_cbdt() {
    check_halves("color-cbdt.ttf", 'A', Red, Green, false);
    check_halves("color-cbdt.ttf", 'B', Blue, White, false);
}

void test_sbix() {
    check_halves("color-sbix.ttf", 'A', Red, Green, false);
    check_halves("color-sbix.ttf", 'B', Blue, White, false);
}

void test_gradient() {
    Font font("color-colr1.ttf");
    ColorGlyph::Bitmap bitmap;
    test_assert(font.face && ColorGlyph::Render(font.face, font.Glyph('D'), 32.0f, Foreground, bitmap));

    bool ordered = true;
    for (int x = 1; x < 32; x++) {
        auto a = at(bitmap, x - 1, 16), b = at(bitmap, x, 16);
        ordered = ordered && (b >> 16 & 255) <= (a >> 16 & 255) && (b & 255) >= (a & 255) && b >> 24 == 255;
    }
    test_assert(ordered);
    test_assert((at(bitmap, 0, 16) >> 16 & 255) > 240);
    test_assert((at(bitmap, 31, 16) & 255) > 240);
}

void test_box() {
    for (auto file : {"color-colr0.ttf", "color-colr1.ttf", "color-cbdt.ttf", "color-sbix.ttf"}) {
        Font font(file);
        ColorGlyph::Bitmap bitmap;
        test_assert_with_name(file, font.face && ColorGlyph::RenderToBox(font.face, font.Glyph('A'), 40, 20, Foreground, bitmap));
        test_assert_ints_with_name(file, 40 * 20, bitmap.pixels.size());
        if (bitmap.pixels.size() != 40 * 20)
            continue;
        // It is square, so it has to be in the center
        test_assert_ints_with_name(file, 0, bitmap.pixels[10 * 40 + 2] >> 24);
        test_assert_ints_with_name(file, 0, bitmap.pixels[10 * 40 + 37] >> 24);
        test_assert_with_name(file, is_near(bitmap.pixels[10 * 40 + 14], Red));
        test_assert_with_name(file, is_near(bitmap.pixels[10 * 40 + 25], Green));
    }
}

// The glyphs are 1000 units high although the font says that a line is only 500
void test_tall_glyphs() {
    Font font("color-tall.ttf");
    test_assert(font.face != nullptr);
    if (!font.face)
        return;
    auto extents = ColorGlyph::GetLineExtents(font.face);
    test_assert_ints(1000, extents.unitsPerEm);
    test_assert_ints(1000, extents.ascent);
    test_assert_ints(0, extents.descent);

    ColorGlyph::Bitmap bitmap;
    test_assert(ColorGlyph::RenderToBox(font.face, font.Glyph('A'), 20, 20, Foreground, bitmap));
    test_assert(bitmap.pixels.size() == 400 && bitmap.pixels[20 + 1] == Red && bitmap.pixels[18 * 20 + 18] == Green);
}

void test_no_color() {
    Font font("color-colr1.ttf");
    ColorGlyph::Bitmap bitmap;
    test_assert(font.face && !ColorGlyph::Render(font.face, font.Glyph('C'), 32.0f, Foreground, bitmap));

    std::vector<uint8_t> coverage;
    test_assert(font.face && ColorGlyph::RenderOutlineToBox(font.face, font.Glyph('C'), 10, 10, coverage));
    test_assert_ints(100, coverage.size());
    test_assert(coverage.size() == 100 && coverage[55] == 255);
}

void test_ligatures() {
    Font font("color-colr1.ttf");
    ColorGlyph::Ligatures ligatures;
    ligatures.Load(font.face);
    test_assert(!ligatures.Empty());

    auto glyphs = ligatures.Shape(font.face, U"BACA", 4);
    test_assert_ints(3, glyphs.size());
    if (glyphs.size() == 3) {
        test_assert(!glyphs[0].ligated && glyphs[1].ligated && !glyphs[2].ligated);
        test_assert_ints(1, glyphs[1].first);
        test_assert_ints(2, glyphs[1].count);
        test_assert_ints(3, glyphs[2].first);

        ColorGlyph::Bitmap bitmap;
        test_assert(ColorGlyph::Render(font.face, glyphs[1].index, 32.0f, Foreground, bitmap));
        test_assert(is_near(at(bitmap, 16, 16), Yellow));
    }

    test_assert_ints(1, ligatures.Shape(font.face, U"A\uFE0FC", 3).size()); // selectors don't stop a ligature
    test_assert_ints(0, ligatures.Shape(font.face, U"", 0).size());
}

// Damaged fonts may not render, but must not crash either
void test_damaged_fonts() {
    for (auto file : {"color-colr0.ttf", "color-colr1.ttf", "color-cbdt.ttf", "color-sbix.ttf"}) {
        Font original(file);
        for (size_t i = 0; i < original.data.size(); i += 3) {
            for (int change : {0x01, 0x80, 0xFF}) {
                auto data = original.data;
                data[i] = char(data[i] ^ change);
                Font font(std::move(data));
                if (!font.face)
                    continue;
                ColorGlyph::Ligatures ligatures;
                ligatures.Load(font.face);
                ColorGlyph::IsColorFont(font.face);
                for (auto &glyph : ligatures.Shape(font.face, U"ABCDAC", 6)) {
                    ColorGlyph::Bitmap bitmap;
                    ColorGlyph::Render(font.face, glyph.index, 16.0f, Foreground, bitmap);
                    ColorGlyph::RenderToBox(font.face, glyph.index, 16, 16, Foreground, bitmap);
                }
            }
        }
    }
    test_assert(true);
}

int main() {
    struct unit_test tests[] = {
        {test_colr0, "test-colr-v0"},
        {test_colr1, "test-colr-v1"},
        {test_cbdt, "test-cbdt"},
        {test_sbix, "test-sbix"},
        {test_gradient, "test-gradient"},
        {test_box, "test-box"},
        {test_tall_glyphs, "test-tall-glyphs"},
        {test_no_color, "test-no-color"},
        {test_ligatures, "test-ligatures"},
        {test_damaged_fonts, "test-damaged-fonts"},
    };

    return run_tests("color_glyph", tests, sizeof(tests) / sizeof(*tests));
}
