#pragma once

#include <string_view>

namespace LibQB {
    namespace ASCII {
        // Locale-independent ASCII character case conversion.
        constexpr unsigned char ToUpper(unsigned char ch) noexcept {
            return (ch >= 'a' && ch <= 'z') ? static_cast<unsigned char>(ch - ('a' - 'A')) : ch;
        }

        constexpr unsigned char ToLower(unsigned char ch) noexcept {
            return (ch >= 'A' && ch <= 'Z') ? static_cast<unsigned char>(ch + ('a' - 'A')) : ch;
        }

        constexpr char ToUpper(char ch) noexcept {
            return static_cast<char>(ToUpper(static_cast<unsigned char>(ch)));
        }

        constexpr char ToLower(char ch) noexcept {
            return static_cast<char>(ToLower(static_cast<unsigned char>(ch)));
        }

        constexpr bool StringEqualsIgnoreCase(std::string_view a, std::string_view b) noexcept {
            if (a.size() != b.size())
                return false;

            for (std::size_t i = 0; i < a.size(); ++i) {
                if (ToUpper(a[i]) != ToUpper(b[i]))
                    return false;
            }

            return true;
        }
    } // namespace ASCII
} // namespace LibQB
