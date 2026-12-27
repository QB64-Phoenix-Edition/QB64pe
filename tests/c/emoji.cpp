// Tests for the emoji parser and renderer, and for the emoji constants and the fonts that come with QB64-PE

#include <fstream>
#include <stdio.h>
#include <string>
#include <vector>

#include "color_glyph.h"
#include "emoji_parser.h"
#include "emoji_renderer.h"
#include "ligatures.h"
#include "test.h"

using namespace std::string_literals;

static bool parse(const std::string &text, Emoji::Sequence &out) {
    return Emoji::ParseUTF8(reinterpret_cast<const uint8_t *>(text.data()), text.size(), out);
}

// The number of bytes at the start of the text that are an emoji
static size_t match(const std::string &text) {
    Emoji::Sequence sequence;
    return parse(text, sequence) ? sequence.length : 0;
}

static Emoji::Style style(const std::string &text) {
    Emoji::Sequence sequence;
    return parse(text, sequence) ? sequence.style : Emoji::Style(255);
}

void test_single() {
    test_assert_ints(4, match("\U0001F603"));
    test_assert_ints(4, match("\U0001F603 and text"));
    test_assert_ints(4, match("\U0001F603\U0001F603")); // one at a time
    test_assert_ints(3, match("\u2764"));
    test_assert_ints(6, match("\u2764\uFE0F"));
}

void test_not_emoji() {
    test_assert_ints(0, match(""));
    test_assert_ints(0, match("Hello"));
    test_assert_ints(0, match("1"));
    test_assert_ints(0, match("#"));
    test_assert_ints(0, match("*"));
    test_assert_ints(0, match("\u00E9"));     // e with acute accent
    test_assert_ints(0, match("\u4E2D"));     // a chinese character
    test_assert_ints(0, match("\uFE0F"));     // selectors and joiners need something before them
    test_assert_ints(0, match("\u200D"));
}

void test_malformed_utf8() {
    test_assert_ints(0, match("\xF0"s));
    test_assert_ints(0, match("\xF0\x9F"s));
    test_assert_ints(0, match("\xF0\x9F\x98"s));
    test_assert_ints(0, match("\xF0\x9F\x98 "s));
    test_assert_ints(0, match("\x83\x98\x9F\xF0"s));
    test_assert_ints(0, match("\xFF\xFE"s));
    test_assert_ints(0, match("\xED\xA0\xBD\xED\xB8\x83"s)); // encoded surrogates
    test_assert_ints(4, match("\U0001F603\xF0\x9F"s));       // what follows doesn't matter
    test_assert_ints(4, match("\U0001F468\xE2\x80"s));       // truncated joiner
}

void test_sequences() {
    test_assert_ints(8, match("\U0001F1FA\U0001F1F8"));                             // flag
    test_assert_ints(8, match("\U0001F1FA\U0001F1F8\U0001F1EC\U0001F1E7"));         // two flags
    test_assert_ints(8, match("\U0001F44D\U0001F3FD"));                             // skin tone
    test_assert_ints(25, match("\U0001F468\u200D\U0001F469\u200D\U0001F467\u200D\U0001F466")); // family
    test_assert_ints(16, match("\U0001F3F3\uFE0F\u200D\U0001F308") + 2);            // rainbow flag
    test_assert_ints(7, match("1\uFE0F\u20E3"));                                    // keycap
    test_assert_ints(7, match("#\uFE0F\u20E3"));
    test_assert_ints(28, match("\U0001F3F4\U000E0067\U000E0062\U000E0065\U000E006E\U000E0067\U000E007F")); // England
    test_assert_ints(4, match("\U0001F468\u200D"));                                 // nothing after the joiner
    test_assert_ints(4, match("\U0001F468\u200DX"));
}

void test_styles() {
    test_assert(style("\U0001F603") == Emoji::Style::Default);
    test_assert(style("\U0001F603\uFE0E") == Emoji::Style::Text);
    test_assert(style("\U0001F603\uFE0F") == Emoji::Style::Color);

    // This is how the emoji is supposed to be written, so it isn't a request for color. A second selector is one.
    test_assert(style("\u2764\uFE0F") == Emoji::Style::Default);
    test_assert(style("\u2764\uFE0F\uFE0E") == Emoji::Style::Text);
    test_assert(style("\u2764\uFE0F\uFE0F") == Emoji::Style::Color);
    test_assert_ints(9, match("\u2764\uFE0F\uFE0E"));

    // The style of a joined emoji applies to all of it
    test_assert(style("\U0001F468\u200D\U0001F469\u200D\U0001F467\uFE0E") == Emoji::Style::Text);
}

void test_utf32() {
    Emoji::Sequence sequence;
    const char32_t text[] = U"\U0001F468\u200D\U0001F4BB!";
    test_assert(Emoji::ParseUTF32(text, 4, sequence));
    test_assert_ints(3, sequence.length);
    test_assert_ints(3, sequence.codepoints.size());
    test_assert(!Emoji::ParseUTF32(text + 3, 1, sequence));
    test_assert(!Emoji::ParseUTF32(text, 0, sequence));
}

// Every prefix and every single byte change of some sequences. This is mostly useful together with a sanitizer
void test_garbage() {
    const std::string text = "\U0001F468\U0001F3FD\u200D\u2764\uFE0F\u200D\U0001F468\U0001F3FD1\uFE0F\u20E3\U0001F1FA\U0001F1F8"
                             "\U0001F3F4\U000E0067\U000E0062\U000E007F";
    bool ok = true;
    for (size_t length = 0; length <= text.size(); length++) {
        for (size_t start = 0; start < length; start++)
            ok = ok && match(text.substr(start, length - start)) <= length - start;
    }
    for (size_t i = 0; i < text.size(); i++) {
        for (int value = 0; value < 256; value++) {
            auto changed = text;
            changed[i] = char(value);
            for (size_t start = 0; start < changed.size(); start++)
                ok = ok && match(changed.substr(start)) <= changed.size() - start;
        }
    }
    test_assert(ok);
}

struct Font {
    FT_Library library = nullptr;
    FT_Face face = nullptr;
    ColorGlyph::Ligatures ligatures;

    explicit Font(const char *path) {
        if (!FT_Init_FreeType(&library) && !FT_New_Face(library, path, 0, &face))
            ligatures.Load(face);
    }
    ~Font() {
        FT_Done_FreeType(library);
    }

    Emoji::FontRef Ref(uint32_t id, bool isColor) const {
        return {face, &ligatures, id, isColor};
    }
};

static const char *const ColorFont = "internal/support/emoji/NotoColorEmoji-COLRv1.ttf";
static const char *const MonoFont = "internal/support/emoji/NotoEmoji-Mono.ttf";
static const char *const TextFont = "tests/compile_tests/font/LiberationSans-Regular.ttf";

// Every constant must be exactly one emoji that the color font has a glyph for
void test_constants() {
    Font font(ColorFont);
    test_assert(font.face != nullptr);
    test_assert(font.face && ColorGlyph::IsColorFont(font.face));
    if (!font.face)
        return;

    std::ifstream file("internal/support/emoji/emoji.bi", std::ios::binary);
    test_assert(file.is_open());

    size_t count = 0, notParsed = 0, notShaped = 0, badNames = 0;
    std::string line;
    while (std::getline(file, line)) {
        auto name = line.find("_EMOJI_"), quote = line.find('"');
        if (line.compare(0, 6, "CONST ") || name == std::string::npos || quote == std::string::npos)
            continue;
        auto value = line.substr(quote + 1, line.find('"', quote + 1) - quote - 1);
        auto constant = line.substr(name, line.find(' ', name) - name);
        if (constant.size() > 40)
            badNames++;

        // Parts for building others
        if (constant.rfind("_EMOJI_STYLE_", 0) == 0 || constant.rfind("_EMOJI_SKIN_TONE_", 0) == 0 || constant == "_EMOJI_JOINER")
            continue;
        count++;

        Emoji::Sequence sequence;
        if (!parse(value, sequence) || sequence.length != value.size() || sequence.style != Emoji::Style::Default) {
            printf("%s is not a single emoji\n", constant.c_str());
            notParsed++;
            continue;
        }

        auto glyphs = font.ligatures.Shape(font.face, sequence.codepoints.data(), sequence.codepoints.size());
        if (glyphs.size() != 1 || !glyphs[0].index) {
            printf("%s has no glyph\n", constant.c_str());
            notShaped++;
        }
    }

    test_assert(count > 1900);
    test_assert_ints(0, notParsed);
    test_assert_ints(0, notShaped);
    test_assert_ints(0, badNames);
}

void test_text_font() {
    Font font(MonoFont);
    test_assert(font.face != nullptr);
    if (!font.face)
        return;
    test_assert(!ColorGlyph::IsColorFont(font.face));

    std::vector<uint8_t> coverage;
    test_assert(ColorGlyph::RenderOutlineToBox(font.face, FT_Get_Char_Index(font.face, 0x1F603), 16, 16, coverage));
    test_assert_ints(256, coverage.size());
}

static uint32_t getId(Emoji::Renderer &renderer, const std::string &text) {
    Emoji::Sequence sequence;
    return parse(text, sequence) ? renderer.GetId(sequence) : 0;
}

void test_select_font() {
    Font text(TextFont), color(ColorFont), mono(MonoFont);
    test_assert(text.face && color.face && mono.face);
    if (!text.face || !color.face || !mono.face)
        return;

    Emoji::Renderer renderer;
    Emoji::FontRef builtin = {};
    FT_UInt glyph;
    auto select = [&](const std::string &s, std::vector<Emoji::FontRef> fonts) { return renderer.SelectFont(getId(renderer, s), fonts, glyph); };
    auto t = text.Ref(1, false), c = color.Ref(2, true), m = mono.Ref(3, false);

    // In the order of the list, unless there is a style
    test_assert_ints(1, select("\U0001F680", {builtin, c, m}));
    test_assert(glyph != 0);
    test_assert_ints(1, select("\U0001F680", {builtin, m, c}));
    test_assert_ints(2, select("\U0001F680\uFE0E", {builtin, c, m}));
    test_assert_ints(2, select("\U0001F680\uFE0F", {builtin, m, c}));

    // The style is only a preference
    test_assert_ints(1, select("\U0001F680\uFE0E", {builtin, c}));
    test_assert_ints(1, select("\U0001F680\uFE0F", {builtin, m}));

    // The font of the text comes first for symbols, but not if an emoji was asked for
    test_assert(FT_Get_Char_Index(text.face, 0x2642) != 0);
    test_assert_ints(0, select("\u2642", {t, c}));
    test_assert_ints(1, select("\u2642\uFE0F", {t, c}));
    test_assert_ints(0, select("\u2642\uFE0F", {t}));

    // Nobody has it
    test_assert_ints(-1, select("\U0001F680", {builtin}));
    test_assert_ints(-1, select("\U0001F680", {t}));
    test_assert_ints(-1, select("\U0001F680", {}));
    test_assert_ints(0, glyph);
    test_assert_ints(-1, renderer.SelectFont(0, {}, glyph));
    test_assert_ints(-1, renderer.SelectFont(12345, {}, glyph));

    // Combinations that do not exist use the closest one that does
    test_assert_ints(1, select("\U0001F680\u200D\U0001F355", {builtin, c}));
    auto combined = glyph;
    test_assert_ints(1, select("\U0001F680", {builtin, c}));
    test_assert_ints(glyph, combined);
}

void test_render() {
    Font color(ColorFont), mono(MonoFont);
    if (!color.face || !mono.face)
        return;

    Emoji::Renderer renderer;
    std::vector<Emoji::FontRef> fonts = {{}, color.Ref(1, true)}, monoFonts = {{}, mono.Ref(2, false)}, uncolored = {{}, color.Ref(1, false)};
    std::vector<uint32_t> pixels;
    auto rocket = getId(renderer, "\U0001F680");

    auto isColorful = [&]() {
        for (auto p : pixels) {
            if ((p >> 24) > 128 && (p & 0xFFFFFF) != 0x123456)
                return true;
        }
        return false;
    };
    auto opaque = [&]() {
        size_t count = 0;
        for (auto p : pixels)
            count += (p >> 24) >= 128;
        return count;
    };

    test_assert(renderer.Render(rocket, fonts, 32, 24, 0xFF123456u, true, pixels));
    test_assert_ints(32 * 24, pixels.size());
    test_assert(isColorful());

    // Everything that isn't in color only has the text color
    for (auto &list : {monoFonts, uncolored}) {
        test_assert(renderer.Render(rocket, list, 32, 32, 0xFF123456u, true, pixels));
        test_assert(!isColorful());
        test_assert(opaque() > 60 && opaque() < 900);
    }
    test_assert(renderer.Render(Emoji::Renderer::AsText(rocket), fonts, 32, 32, 0xFF123456u, true, pixels));
    test_assert(!isColorful());

    // Without smoothing pixels are on or off
    bool ok = true;
    test_assert(renderer.Render(rocket, monoFonts, 16, 16, 0xFF123456u, false, pixels));
    for (auto p : pixels)
        ok = ok && (p == 0 || p == 0xFF123456u);
    test_assert(ok);

    // An empty box if there is no such emoji
    std::vector<Emoji::FontRef> none = {{}};
    test_assert(renderer.Render(rocket, none, 16, 16, 0xFF123456u, true, pixels));
    test_assert_ints(0, pixels[8 * 16 + 8]);
    test_assert_ints(0xFF123456u, pixels[2 * 16 + 2]);
    for (int size = 1; size < 10; size++)
        test_assert(renderer.Render(rocket, none, size, size, 0xFF123456u, true, pixels));

    test_assert(!renderer.Render(rocket, fonts, 0, 16, 0, true, pixels));
    test_assert(!renderer.Render(rocket, fonts, 16, -1, 0, true, pixels));
    test_assert(!renderer.Render(0, fonts, 16, 16, 0, true, pixels));
}

int main() {
    struct unit_test tests[] = {
        {test_single, "test-single"},
        {test_not_emoji, "test-not-emoji"},
        {test_malformed_utf8, "test-malformed-utf8"},
        {test_sequences, "test-sequences"},
        {test_styles, "test-styles"},
        {test_utf32, "test-utf32"},
        {test_garbage, "test-garbage"},
        {test_constants, "test-constants"},
        {test_text_font, "test-text-font"},
        {test_select_font, "test-select-font"},
        {test_render, "test-render"},
    };

    return run_tests("emoji", tests, sizeof(tests) / sizeof(*tests));
}
