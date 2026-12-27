//----------------------------------------------------------------------------------------------------------------------
// QB64-PE OpenType ligature support
//
// The table layout is documented here:
// https://learn.microsoft.com/en-us/typography/opentype/spec/gsub
//----------------------------------------------------------------------------------------------------------------------

#include "ligatures.h"

#include <algorithm>

#include FT_TRUETYPE_TABLES_H

namespace ColorGlyph {
    namespace {
        constexpr uint16_t LookupTypeLigature = 4;
        constexpr uint16_t LookupTypeExtension = 7;

        constexpr uint32_t Tag(char a, char b, char c, char d) {
            return (uint32_t(uint8_t(a)) << 24) | (uint32_t(uint8_t(b)) << 16) | (uint32_t(uint8_t(c)) << 8) | uint32_t(uint8_t(d));
        }

        /// @brief Reads big endian values. Anything outside of the table reads as zero, so a damaged font cannot crash us
        class Table {
          public:
            explicit Table(const std::vector<uint8_t> &data) : data_(data) {}

            uint16_t U16(size_t offset) const {
                return offset + 2 <= data_.size() ? uint16_t((data_[offset] << 8) | data_[offset + 1]) : uint16_t(0);
            }

            uint32_t U32(size_t offset) const {
                return (uint32_t(U16(offset)) << 16) | U16(offset + 2);
            }

          private:
            const std::vector<uint8_t> &data_;
        };

        std::vector<uint16_t> ReadCoverage(const Table &table, size_t offset) {
            std::vector<uint16_t> glyphs;
            auto format = table.U16(offset);
            auto count = table.U16(offset + 2);

            if (format == 1) {
                for (size_t i = 0; i < count; i++)
                    glyphs.push_back(table.U16(offset + 4 + i * 2));
            } else if (format == 2) {
                for (size_t i = 0; i < count; i++) {
                    auto range = offset + 4 + i * 6;
                    uint32_t start = table.U16(range), end = table.U16(range + 2);
                    for (auto glyph = start; glyph <= end && glyphs.size() < 65536; glyph++)
                        glyphs.push_back(uint16_t(glyph));
                }
            }

            return glyphs;
        }

        inline bool IsVariationSelector(char32_t cp) {
            return cp >= 0xFE00u && cp <= 0xFE0Fu;
        }
    } // namespace

    void Ligatures::Load(FT_Face face) {
        lookups_.clear();

        FT_ULong length = 0;
        if (!face || FT_Load_Sfnt_Table(face, Tag('G', 'S', 'U', 'B'), 0, nullptr, &length) || length < 10)
            return;

        std::vector<uint8_t> data(length);
        if (FT_Load_Sfnt_Table(face, Tag('G', 'S', 'U', 'B'), 0, data.data(), &length))
            return;

        Table table(data);

        // Collect the lookups of the features that are on by default
        std::vector<uint16_t> indexes;
        size_t featureList = table.U16(6);
        auto featureCount = featureList ? table.U16(featureList) : uint16_t(0);
        for (size_t i = 0; i < featureCount; i++) {
            auto record = featureList + 2 + i * 6;
            auto tag = table.U32(record);
            if (tag != Tag('c', 'c', 'm', 'p') && tag != Tag('l', 'i', 'g', 'a') && tag != Tag('r', 'l', 'i', 'g'))
                continue;
            auto feature = featureList + table.U16(record + 4);
            auto lookupCount = table.U16(feature + 2);
            for (size_t j = 0; j < lookupCount; j++)
                indexes.push_back(table.U16(feature + 4 + j * 2));
        }
        std::sort(indexes.begin(), indexes.end());
        indexes.erase(std::unique(indexes.begin(), indexes.end()), indexes.end());

        size_t lookupList = table.U16(8);
        if (!lookupList)
            return;

        for (auto index : indexes) {
            if (index >= table.U16(lookupList))
                continue;

            auto lookupOffset = lookupList + table.U16(lookupList + 2 + size_t(index) * 2);
            auto type = table.U16(lookupOffset);
            auto subtableCount = table.U16(lookupOffset + 4);
            Lookup lookup;

            for (size_t i = 0; i < subtableCount; i++) {
                auto subtable = lookupOffset + table.U16(lookupOffset + 6 + i * 2);
                auto subtableType = type;
                if (subtableType == LookupTypeExtension) {
                    subtableType = table.U16(subtable + 2);
                    subtable += table.U32(subtable + 4);
                }
                if (subtableType != LookupTypeLigature || table.U16(subtable) != 1)
                    continue;

                auto firsts = ReadCoverage(table, subtable + table.U16(subtable + 2));
                auto setCount = std::min<size_t>(table.U16(subtable + 4), firsts.size());
                for (size_t j = 0; j < setCount; j++) {
                    auto set = subtable + table.U16(subtable + 6 + j * 2);
                    auto ligatureCount = table.U16(set);
                    for (size_t k = 0; k < ligatureCount; k++) {
                        auto ligature = set + table.U16(set + 2 + k * 2);
                        auto componentCount = table.U16(ligature + 2);
                        if (componentCount < 2 || ligature + 4 + size_t(componentCount - 1) * 2 > data.size())
                            continue;
                        Ligature entry;
                        entry.glyph = table.U16(ligature);
                        for (size_t c = 0; c + 1 < componentCount; c++)
                            entry.components.push_back(table.U16(ligature + 4 + c * 2));
                        lookup[firsts[j]].push_back(std::move(entry));
                    }
                }
            }

            if (!lookup.empty())
                lookups_.push_back(std::move(lookup));
        }
    }

    std::vector<ShapedGlyph> Ligatures::Shape(FT_Face face, const char32_t *codepoints, size_t count) const {
        std::vector<ShapedGlyph> glyphs;
        glyphs.reserve(count);

        for (size_t i = 0; i < count; i++) {
            if (IsVariationSelector(codepoints[i]) && !glyphs.empty()) {
                glyphs.back().count++;
                continue;
            }
            glyphs.push_back({FT_Get_Char_Index(face, codepoints[i]), i, 1, false});
        }

        for (auto &lookup : lookups_) {
            size_t read = 0, write = 0;
            while (read < glyphs.size()) {
                auto glyph = glyphs[read++];
                auto candidates = lookup.find(uint16_t(glyph.index));
                if (glyph.index && candidates != lookup.end()) {
                    for (auto &ligature : candidates->second) {
                        auto length = ligature.components.size();
                        if (length > glyphs.size() - read ||
                            !std::equal(ligature.components.begin(), ligature.components.end(), glyphs.begin() + ptrdiff_t(read),
                                        [](uint16_t a, const ShapedGlyph &b) { return a == b.index; }))
                            continue;
                        auto &last = glyphs[read + length - 1];
                        glyph.index = ligature.glyph;
                        glyph.count = last.first + last.count - glyph.first;
                        glyph.ligated = true;
                        read += length;
                        break;
                    }
                }
                glyphs[write++] = glyph;
            }
            glyphs.resize(write);
        }

        return glyphs;
    }
} // namespace ColorGlyph
