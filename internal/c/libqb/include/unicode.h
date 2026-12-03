#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <codecvt>
#include <cstddef>
#include <cstdint>
#include <locale>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

namespace Unicode {
    inline constexpr char32_t MaxCodepoint = 0x10FFFFu;

    /// @brief True if cp is a surrogate.
    [[nodiscard]] constexpr bool IsSurrogate(char32_t cp) noexcept {
        return cp >= 0xD800u && cp <= 0xDFFFu;
    }

    /// @brief True if cp is a Unicode scalar value (in range and not a surrogate).
    [[nodiscard]] constexpr bool IsScalarValue(char32_t cp) noexcept {
        return cp <= MaxCodepoint && !IsSurrogate(cp);
    }

    /// @brief Meyer's singleton owning the user-remappable CP437 <-> Unicode mapping in both directions.
    class CodePage437 {
      public:
        static constexpr std::size_t GlyphCount = 256;
        using Table = std::array<char32_t, GlyphCount>;

        // clang-format off
        static inline constexpr Table DefaultTable = {
            0x0000, 0x263A, 0x263B, 0x2665, 0x2666, 0x2663, 0x2660, 0x2022, 0x25D8, 0x25CB, 0x25D9, 0x2642, 0x2640, 0x266A, 0x266B, 0x263C,
            0x25BA, 0x25C4, 0x2195, 0x203C, 0x00B6, 0x00A7, 0x25AC, 0x21A8, 0x2191, 0x2193, 0x2192, 0x2190, 0x221F, 0x2194, 0x25B2, 0x25BC,
            0x0020, 0x0021, 0x0022, 0x0023, 0x0024, 0x0025, 0x0026, 0x0027, 0x0028, 0x0029, 0x002A, 0x002B, 0x002C, 0x002D, 0x002E, 0x002F,
            0x0030, 0x0031, 0x0032, 0x0033, 0x0034, 0x0035, 0x0036, 0x0037, 0x0038, 0x0039, 0x003A, 0x003B, 0x003C, 0x003D, 0x003E, 0x003F,
            0x0040, 0x0041, 0x0042, 0x0043, 0x0044, 0x0045, 0x0046, 0x0047, 0x0048, 0x0049, 0x004A, 0x004B, 0x004C, 0x004D, 0x004E, 0x004F,
            0x0050, 0x0051, 0x0052, 0x0053, 0x0054, 0x0055, 0x0056, 0x0057, 0x0058, 0x0059, 0x005A, 0x005B, 0x005C, 0x005D, 0x005E, 0x005F,
            0x0060, 0x0061, 0x0062, 0x0063, 0x0064, 0x0065, 0x0066, 0x0067, 0x0068, 0x0069, 0x006A, 0x006B, 0x006C, 0x006D, 0x006E, 0x006F,
            0x0070, 0x0071, 0x0072, 0x0073, 0x0074, 0x0075, 0x0076, 0x0077, 0x0078, 0x0079, 0x007A, 0x007B, 0x007C, 0x007D, 0x007E, 0x2302,
            0x00C7, 0x00FC, 0x00E9, 0x00E2, 0x00E4, 0x00E0, 0x00E5, 0x00E7, 0x00EA, 0x00EB, 0x00E8, 0x00EF, 0x00EE, 0x00EC, 0x00C4, 0x00C5,
            0x00C9, 0x00E6, 0x00C6, 0x00F4, 0x00F6, 0x00F2, 0x00FB, 0x00F9, 0x00FF, 0x00D6, 0x00DC, 0x00A2, 0x00A3, 0x00A5, 0x20A7, 0x0192,
            0x00E1, 0x00ED, 0x00F3, 0x00FA, 0x00F1, 0x00D1, 0x00AA, 0x00BA, 0x00BF, 0x2310, 0x00AC, 0x00BD, 0x00BC, 0x00A1, 0x00AB, 0x00BB,
            0x2591, 0x2592, 0x2593, 0x2502, 0x2524, 0x2561, 0x2562, 0x2556, 0x2555, 0x2563, 0x2551, 0x2557, 0x255D, 0x255C, 0x255B, 0x2510,
            0x2514, 0x2534, 0x252C, 0x251C, 0x2500, 0x253C, 0x255E, 0x255F, 0x255A, 0x2554, 0x2569, 0x2566, 0x2560, 0x2550, 0x256C, 0x2567,
            0x2568, 0x2564, 0x2565, 0x2559, 0x2558, 0x2552, 0x2553, 0x256B, 0x256A, 0x2518, 0x250C, 0x2588, 0x2584, 0x258C, 0x2590, 0x2580,
            0x03B1, 0x00DF, 0x0393, 0x03C0, 0x03A3, 0x03C3, 0x00B5, 0x03C4, 0x03A6, 0x0398, 0x03A9, 0x03B4, 0x221E, 0x03C6, 0x03B5, 0x2229,
            0x2261, 0x00B1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00F7, 0x2248, 0x00B0, 0x2219, 0x00B7, 0x221A, 0x207F, 0x00B2, 0x25A0, 0x00A0
        };
        // clang-format on

        /// @brief The single shared instance (constructed on first use; initialization is thread-safe).
        [[nodiscard]] static CodePage437 &Get();

        /// @brief The standard CP437 mapping.
        [[nodiscard]] static const Table &DefaultMapping() noexcept;

        /// @brief Unicode codepoint -> glyph in the fixed CP437 mapping used by built-in fonts.
        [[nodiscard]] static std::optional<uint8_t> FromDefaultCodepoint(char32_t cp) noexcept;

        CodePage437(const CodePage437 &) = delete;
        CodePage437 &operator=(const CodePage437 &) = delete;
        CodePage437(CodePage437 &&) = delete;
        CodePage437 &operator=(CodePage437 &&) = delete;

        /// @brief CP437 byte -> Unicode codepoint.
        [[nodiscard]] char32_t ToCodepoint(uint8_t glyph) const noexcept {
            return glyphToCodepoint_[glyph];
        }

        /// @brief Unicode codepoint -> CP437 byte. If several bytes map to cp, the lowest byte wins.
        [[nodiscard]] std::optional<uint8_t> FromCodepoint(char32_t cp) const noexcept;

        /// @brief Remaps a single glyph. Returns false (and changes nothing) if cp is not a scalar value.
        bool Remap(uint8_t glyph, char32_t cp);

        /// @brief Replaces the entire mapping. Returns false (and changes nothing) if any entry is invalid.
        bool RemapAll(const Table &table);

        /// @brief Restores the standard CP437 mapping.
        void Reset();

        /// @brief Read-only view of the current glyph -> codepoint table.
        [[nodiscard]] const Table &Mapping() const noexcept {
            return glyphToCodepoint_;
        }

      private:
        struct ReverseEntry {
            char32_t codepoint;
            uint8_t glyph;
        };

        CodePage437();
        void RebuildReverseIndex();

        Table glyphToCodepoint_;
        std::array<ReverseEntry, GlyphCount> codepointToGlyph_{};
        std::size_t uniqueCodepointCount_ = 0;
    };

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"

    /// @brief Converts between CP437, UTF-8, UTF-16 and an internal UTF-32 buffer using <codecvt>.
    ///
    /// Conversions are all-or-nothing: if any part of the input is malformed, the whole
    /// conversion fails. Failed decodes leave the buffer empty; failed encodes return std::nullopt.
    class Transcoder {
      public:
        Transcoder() = default;

        // wstring_convert is neither copyable nor movable, so neither is Transcoder.
        Transcoder(const Transcoder &) = delete;
        Transcoder &operator=(const Transcoder &) = delete;
        Transcoder(Transcoder &&) = delete;
        Transcoder &operator=(Transcoder &&) = delete;

        /// @brief Decodes CP437 bytes using the current CodePage437 mapping. Cannot fail.
        void DecodeCP437(std::span<const uint8_t> bytes);

        /// @brief Decodes UTF-8. A UTF-8 BOM is not stripped (it decodes to U+FEFF).
        /// @return false if the input is malformed (the buffer is left empty).
        [[nodiscard]] bool DecodeUTF8(std::span<const uint8_t> bytes) {
            return Decode(utf8Converter_, bytes);
        }

        /// @brief Decodes UTF-16. A BOM, if present, selects the byte order and is consumed;
        /// otherwise assumedOrder is used.
        /// @return false if the input is malformed (the buffer is left empty).
        [[nodiscard]] bool DecodeUTF16(std::span<const uint8_t> bytes, std::endian assumedOrder = std::endian::little) {
            std::endian order = assumedOrder;

            if (bytes.size() >= 2) {
                if (bytes[0] == 0xFF && bytes[1] == 0xFE) {
                    order = std::endian::little;
                    bytes = bytes.subspan(2);
                } else if (bytes[0] == 0xFE && bytes[1] == 0xFF) {
                    order = std::endian::big;
                    bytes = bytes.subspan(2);
                }
            }

            return order == std::endian::big ? Decode(utf16BEConverter_, bytes) : Decode(utf16LEConverter_, bytes);
        }

        /// @brief Encodes the buffer as UTF-8 (no BOM).
        /// @return std::nullopt if the buffer contains a non-scalar value.
        [[nodiscard]] std::optional<std::string> EncodeUTF8() {
            return Encode(utf8Converter_);
        }

        /// @brief Encodes the buffer as UTF-16 in the given byte order, optionally prefixed with a BOM.
        /// @return std::nullopt if the buffer contains a non-scalar value.
        [[nodiscard]] std::optional<std::string> EncodeUTF16(std::endian order = std::endian::little, bool writeBOM = false) {
            const bool bigEndian = order == std::endian::big;
            auto encoded = bigEndian ? Encode(utf16BEConverter_) : Encode(utf16LEConverter_);
            if (encoded && writeBOM)
                encoded->insert(0, bigEndian ? "\xFE\xFF" : "\xFF\xFE");
            return encoded;
        }

        /// @brief Encodes the buffer as CP437. Codepoints without a mapping become `fallback`.
        [[nodiscard]] std::string EncodeCP437(char fallback = '?') const;

        [[nodiscard]] const std::u32string &Codepoints() const noexcept {
            return codepoints_;
        }

        void Assign(std::u32string codepoints) {
            codepoints_ = std::move(codepoints);
        }

        void Assign(char32_t cp) {
            codepoints_.assign(1, cp);
        }

        void Clear() noexcept {
            codepoints_.clear();
        }

      private:
        // Byte order is handled explicitly (BOM detected/written above), so no consume_header or
        // generate_header modes are needed, and only one converter per byte order is required.
        using UTF8Converter = std::wstring_convert<std::codecvt_utf8<char32_t, MaxCodepoint>, char32_t>;
        using UTF16LEConverter = std::wstring_convert<std::codecvt_utf16<char32_t, MaxCodepoint, std::little_endian>, char32_t>;
        using UTF16BEConverter = std::wstring_convert<std::codecvt_utf16<char32_t, MaxCodepoint>, char32_t>;

        template <typename Converter> bool Decode(Converter &converter, std::span<const uint8_t> bytes) {
            codepoints_.clear();
            if (bytes.empty())
                return true;

            const auto *first = reinterpret_cast<const char *>(bytes.data());
            try {
                codepoints_ = converter.from_bytes(first, first + bytes.size());
            } catch (const std::range_error &) {
                return false; // malformed input; std::bad_alloc still propagates
            }

            // Some standard libraries let surrogates through; treat that as malformed too.
            if (!std::all_of(codepoints_.begin(), codepoints_.end(), IsScalarValue)) {
                codepoints_.clear();
                return false;
            }

            return true;
        }

        template <typename Converter> std::optional<std::string> Encode(Converter &converter) {
            // Reject up front so the result doesn't depend on how each library handles surrogates.
            if (!std::all_of(codepoints_.begin(), codepoints_.end(), IsScalarValue))
                return std::nullopt;

            try {
                return converter.to_bytes(codepoints_);
            } catch (const std::range_error &) {
                return std::nullopt;
            }
        }

        std::u32string codepoints_; // reusable UTF-32 working buffer
        UTF8Converter utf8Converter_;
        UTF16LEConverter utf16LEConverter_;
        UTF16BEConverter utf16BEConverter_;
    };

#pragma GCC diagnostic pop
} // namespace Unicode

void sub__mapunicode(char32_t unicode_code, int32_t ascii_code);
char32_t func__mapunicode(int32_t ascii_code);
