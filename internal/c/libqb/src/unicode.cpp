#include "unicode.h"
#include "error_handle.h"

namespace Unicode {
    CodePage437 &CodePage437::Get() {
        static CodePage437 instance;
        return instance;
    }

    const CodePage437::Table &CodePage437::DefaultMapping() noexcept {
        return DefaultTable;
    }

    std::optional<uint8_t> CodePage437::FromDefaultCodepoint(char32_t cp) noexcept {
        static const auto reverseIndex = [] {
            std::array<ReverseEntry, GlyphCount> entries{};
            for (std::size_t i = 0; i < GlyphCount; ++i)
                entries[i] = {DefaultTable[i], static_cast<uint8_t>(i)};

            std::sort(entries.begin(), entries.end(),
                      [](const ReverseEntry &a, const ReverseEntry &b) { return a.codepoint != b.codepoint ? a.codepoint < b.codepoint : a.glyph < b.glyph; });
            return entries;
        }();

        const auto it =
            std::lower_bound(reverseIndex.begin(), reverseIndex.end(), cp, [](const ReverseEntry &entry, char32_t value) { return entry.codepoint < value; });
        if (it != reverseIndex.end() && it->codepoint == cp)
            return it->glyph;

        return std::nullopt;
    }

    CodePage437::CodePage437() : glyphToCodepoint_(DefaultTable) {
        RebuildReverseIndex();
    }

    std::optional<uint8_t> CodePage437::FromCodepoint(char32_t cp) const noexcept {
        const auto first = codepointToGlyph_.begin();
        const auto last = first + uniqueCodepointCount_;
        const auto it = std::lower_bound(first, last, cp, [](const ReverseEntry &e, char32_t value) { return e.codepoint < value; });

        if (it != last && it->codepoint == cp)
            return it->glyph;

        return std::nullopt;
    }

    bool CodePage437::Remap(uint8_t glyph, char32_t cp) {
        if (!IsScalarValue(cp))
            return false;

        glyphToCodepoint_[glyph] = cp;
        RebuildReverseIndex();

        return true;
    }

    bool CodePage437::RemapAll(const Table &table) {
        if (!std::all_of(table.begin(), table.end(), IsScalarValue))
            return false;

        glyphToCodepoint_ = table;
        RebuildReverseIndex();

        return true;
    }

    void CodePage437::Reset() {
        glyphToCodepoint_ = DefaultTable;
        RebuildReverseIndex();
    }

    void CodePage437::RebuildReverseIndex() {
        for (std::size_t i = 0; i < GlyphCount; ++i)
            codepointToGlyph_[i] = {glyphToCodepoint_[i], static_cast<uint8_t>(i)};

        std::sort(codepointToGlyph_.begin(), codepointToGlyph_.end(),
                  [](const ReverseEntry &a, const ReverseEntry &b) { return a.codepoint != b.codepoint ? a.codepoint < b.codepoint : a.glyph < b.glyph; });

        // std::unique keeps the first entry of each run, i.e. the lowest glyph for a duplicated codepoint.
        const auto end = std::unique(codepointToGlyph_.begin(), codepointToGlyph_.end(),
                                     [](const ReverseEntry &a, const ReverseEntry &b) { return a.codepoint == b.codepoint; });
        uniqueCodepointCount_ = static_cast<std::size_t>(end - codepointToGlyph_.begin());
    }

    void Transcoder::DecodeCP437(std::span<const uint8_t> bytes) {
        const auto &codePage = CodePage437::Get();
        codepoints_.resize(bytes.size());
        for (std::size_t i = 0; i < bytes.size(); ++i)
            codepoints_[i] = codePage.ToCodepoint(bytes[i]);
    }

    std::string Transcoder::EncodeCP437(char fallback) const {
        const auto &codePage = CodePage437::Get();
        std::string out;
        out.reserve(codepoints_.size());
        for (char32_t cp : codepoints_) {
            if (const auto glyph = codePage.FromCodepoint(cp))
                out.push_back(static_cast<char>(*glyph));
            else
                out.push_back(fallback);
        }
        return out;
    }
} // namespace Unicode

/// @brief Maps a Unicode code point to an ASCII character code.
void sub__mapunicode(char32_t unicode_code, int32_t ascii_code) {
    if (is_error_pending())
        return;

    if (ascii_code < 0 || ascii_code > 255) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return;
    }

    if (!Unicode::CodePage437::Get().Remap(static_cast<uint8_t>(ascii_code), unicode_code))
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
}

/// @brief Returns the Unicode code point value of a mapped ASCII character code.
char32_t func__mapunicode(int32_t ascii_code) {
    if (is_error_pending())
        return 0;

    if (ascii_code < 0 || ascii_code > 255) {
        error(QB_ERROR_ILLEGAL_FUNCTION_CALL);
        return 0;
    }

    return Unicode::CodePage437::Get().ToCodepoint(static_cast<uint8_t>(ascii_code));
}
