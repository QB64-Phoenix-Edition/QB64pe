// Tests for the emoji parser, and for the fonts and constants of $EMOJI

#include <fstream>
#include <stdio.h>
#include <string>
#include <vector>

#include "color_glyph.h"
#include "emoji_fonts.h"
#include "emoji_parser.h"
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

    explicit Font(std::span<const uint8_t> data) {
        if (!FT_Init_FreeType(&library) && !FT_New_Memory_Face(library, data.data(), FT_Long(data.size()), 0, &face))
            ligatures.Load(face);
    }
    ~Font() {
        FT_Done_FreeType(library);
    }
};

// Every constant must be exactly one emoji that the color font has a glyph for
void test_constants() {
    Font font(Emoji::GetColorFont());
    test_assert(font.face != nullptr);
    test_assert(font.face && ColorGlyph::IsColorFont(font.face));
    if (!font.face)
        return;

    std::ifstream file("internal/support/emoji/emoji.bi", std::ios::binary);
    test_assert(file.is_open());

    size_t count = 0, notParsed = 0, notShaped = 0, badNames = 0;
    std::string line;
    while (std::getline(file, line)) {
        auto name = line.find("EMOJI_"), quote = line.find('"');
        if (line.compare(0, 6, "CONST ") || name == std::string::npos || quote == std::string::npos)
            continue;
        auto value = line.substr(quote + 1, line.find('"', quote + 1) - quote - 1);
        auto constant = line.substr(name, line.find(' ', name) - name);
        if (constant.size() > 40)
            badNames++;

        // Parts for building others
        if (constant.rfind("EMOJI_STYLE_", 0) == 0 || constant.rfind("EMOJI_SKIN_TONE_", 0) == 0 || constant == "EMOJI_JOINER")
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
    Font font(Emoji::GetTextFont());
    test_assert(font.face != nullptr);
    if (!font.face)
        return;
    test_assert(!ColorGlyph::IsColorFont(font.face));

    std::vector<uint8_t> coverage;
    test_assert(ColorGlyph::RenderOutlineToBox(font.face, FT_Get_Char_Index(font.face, 0x1F603), 16, 16, coverage));
    test_assert_ints(256, coverage.size());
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
    };

    return run_tests("emoji", tests, sizeof(tests) / sizeof(*tests));
}
