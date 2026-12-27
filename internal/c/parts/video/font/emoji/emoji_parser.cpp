//----------------------------------------------------------------------------------------------------------------------
// QB64-PE emoji parser
//----------------------------------------------------------------------------------------------------------------------

#include "emoji_parser.h"

#include "emoji_data.h"

#include <algorithm>
#include <iterator>

namespace Emoji {
    namespace {
        constexpr char32_t Invalid = 0xFFFFFFFFu;
        constexpr char32_t Keycap = 0x20E3u;
        constexpr size_t MaxCodepoints = 32; // the longest one that Unicode has is 10. This only guards against garbage

        template <size_t N> bool InRanges(const CodepointRange (&ranges)[N], char32_t cp) {
            auto range = std::upper_bound(std::begin(ranges), std::end(ranges), cp, [](char32_t value, const CodepointRange &r) { return value < r.first; });
            return range != std::begin(ranges) && cp <= std::prev(range)->last;
        }

        inline bool IsRegionalIndicator(char32_t cp) {
            return cp >= 0x1F1E6u && cp <= 0x1F1FFu;
        }

        inline bool IsTag(char32_t cp) {
            return cp >= 0xE0020u && cp <= 0xE007Fu;
        }

        inline bool IsSelector(char32_t cp) {
            return cp == TextSelector || cp == ColorSelector;
        }

        /// @brief Walks through the codepoints of an UTF-8 string
        class UTF8Reader {
          public:
            UTF8Reader(const uint8_t *text, size_t length) : text_(text), length_(length) {}

            /// @brief Returns the codepoint at the current position or Invalid
            char32_t Peek(size_t *size = nullptr) const {
                size_t bytes = 1;
                auto cp = Decode(bytes);
                if (size)
                    *size = bytes;
                return cp;
            }

            void Next() {
                size_t bytes;
                Peek(&bytes);
                position_ += bytes;
            }

            size_t Position() const {
                return position_;
            }

          private:
            char32_t Decode(size_t &bytes) const {
                if (position_ >= length_)
                    return Invalid;

                char32_t lead = text_[position_], cp, smallest;
                if (lead < 0x80u)
                    return lead;
                if (lead >= 0xC2u && lead <= 0xDFu) {
                    bytes = 2;
                    cp = lead & 0x1Fu;
                    smallest = 0x80u;
                } else if ((lead & 0xF0u) == 0xE0u) {
                    bytes = 3;
                    cp = lead & 0x0Fu;
                    smallest = 0x800u;
                } else if (lead >= 0xF0u && lead <= 0xF4u) {
                    bytes = 4;
                    cp = lead & 0x07u;
                    smallest = 0x10000u;
                } else {
                    return Invalid;
                }

                if (bytes > length_ - position_)
                    return Invalid;
                for (size_t i = 1; i < bytes; i++) {
                    char32_t next = text_[position_ + i];
                    if ((next & 0xC0u) != 0x80u)
                        return Invalid;
                    cp = (cp << 6) | (next & 0x3Fu);
                }

                return cp < smallest || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu) ? Invalid : cp;
            }

            const uint8_t *text_;
            size_t length_, position_ = 0;
        };

        class UTF32Reader {
          public:
            UTF32Reader(const char32_t *text, size_t length) : text_(text), length_(length) {}

            char32_t Peek() const {
                return position_ < length_ ? text_[position_] : Invalid;
            }

            void Next() {
                position_++;
            }

            size_t Position() const {
                return position_;
            }

          private:
            const char32_t *text_;
            size_t length_, position_ = 0;
        };

        /// @brief Consumes variation selectors
        /// @param needsSelector True if the emoji before this only is one because of the selector. Since that is how such emoji are normally written, the
        /// first selector does not count as asking for the color style.
        template <typename Reader> bool ParseSelectors(Reader &reader, bool needsSelector, Sequence &out) {
            auto found = false;
            while (IsSelector(reader.Peek())) {
                auto cp = reader.Peek();
                reader.Next();
                if (cp == TextSelector)
                    out.style = Style::Text;
                else if (!needsSelector || found)
                    out.style = Style::Color;
                found = true;
            }
            return found;
        }

        template <typename Reader> bool Parse(Reader reader, Sequence &out) {
            out = {};

            auto finish = [&]() {
                out.length = reader.Position();
                return true;
            };

            auto cp = reader.Peek();

            // Keycaps, e.g. "1" + color selector + keycap
            if ((cp >= '0' && cp <= '9') || cp == '#' || cp == '*') {
                reader.Next();
                if (IsSelector(reader.Peek()))
                    reader.Next();
                if (reader.Peek() != Keycap)
                    return false;
                reader.Next();
                out.codepoints = {cp, Keycap};
                out.preferred = true;
                ParseSelectors(reader, false, out);
                return finish();
            }

            // Flags are a pair of letters
            if (IsRegionalIndicator(cp)) {
                reader.Next();
                out.codepoints = {cp};
                out.preferred = true;
                if (IsRegionalIndicator(reader.Peek())) {
                    out.codepoints += reader.Peek();
                    reader.Next();
                }
                ParseSelectors(reader, false, out);
                return finish();
            }

            for (;;) {
                cp = reader.Peek();
                if (!IsEmoji(cp))
                    return false; // this can only be the first one because of the check at the end of the loop

                reader.Next();
                out.codepoints += cp;

                auto selected = ParseSelectors(reader, !IsColorByDefault(cp), out);
                if (cp < 0x100u && !selected && out.codepoints.size() == 1)
                    return false; // the copyright and registered signs are regular text unless told otherwise
                out.preferred = out.preferred || selected || IsColorByDefault(cp);

                if (IsSkinTone(reader.Peek())) {
                    out.codepoints += reader.Peek();
                    out.preferred = true;
                    reader.Next();
                    ParseSelectors(reader, false, out);
                }

                // Flags of regions such as Scotland
                while (IsTag(reader.Peek()) && out.codepoints.size() < MaxCodepoints) {
                    out.codepoints += reader.Peek();
                    reader.Next();
                }

                if (reader.Peek() != Joiner || out.codepoints.size() >= MaxCodepoints)
                    return finish();

                auto ahead = reader;
                ahead.Next();
                if (!IsEmoji(ahead.Peek()) || IsRegionalIndicator(ahead.Peek()))
                    return finish();
                reader = ahead;
                out.codepoints += Joiner;
                out.preferred = true;
            }
        }
    } // namespace

    bool IsEmoji(char32_t cp) {
        return InRanges(EmojiRanges, cp);
    }

    bool IsColorByDefault(char32_t cp) {
        return InRanges(ColorByDefaultRanges, cp);
    }

    bool IsSkinTone(char32_t cp) {
        return cp >= 0x1F3FBu && cp <= 0x1F3FFu;
    }

    bool ParseUTF8(const uint8_t *text, size_t length, Sequence &out) {
        return Parse(UTF8Reader(text, length), out);
    }

    bool ParseUTF32(const char32_t *text, size_t length, Sequence &out) {
        return Parse(UTF32Reader(text, length), out);
    }
} // namespace Emoji
