#pragma once

#include <cstddef>
#include <string_view>

namespace LibQB {
    namespace ASCII {
        /// @brief Converts a character to uppercase if it is a lowercase letter; otherwise, returns the character unchanged.
        /// @param ch The character to convert.
        /// @return The uppercase equivalent of the character if it is a lowercase letter; otherwise, the original character.
        constexpr unsigned char ToUpper(unsigned char ch) noexcept {
            return (ch >= 'a' && ch <= 'z') ? static_cast<unsigned char>(ch - ('a' - 'A')) : ch;
        }

        /// @brief Converts a character to lowercase if it is an uppercase letter; otherwise, returns the character unchanged.
        /// @param ch The character to convert.
        /// @return The lowercase equivalent of the character if it is an uppercase letter; otherwise, the original character.
        constexpr unsigned char ToLower(unsigned char ch) noexcept {
            return (ch >= 'A' && ch <= 'Z') ? static_cast<unsigned char>(ch + ('a' - 'A')) : ch;
        }

        /// @brief Converts a character to uppercase if it is a lowercase letter; otherwise, returns the character unchanged.
        /// @param ch The character to convert.
        /// @return The uppercase equivalent of the character if it is a lowercase letter; otherwise, the original character.
        constexpr char ToUpper(char ch) noexcept {
            return static_cast<char>(ToUpper(static_cast<unsigned char>(ch)));
        }

        /// @brief Converts a character to lowercase if it is an uppercase letter; otherwise, returns the character unchanged.
        /// @param ch The character to convert.
        /// @return The lowercase equivalent of the character if it is an uppercase letter; otherwise, the original character.
        constexpr char ToLower(char ch) noexcept {
            return static_cast<char>(ToLower(static_cast<unsigned char>(ch)));
        }

        /// @brief Compares two strings for equality, ignoring case.
        /// @param a The first string to compare.
        /// @param b The second string to compare.
        /// @return true if the strings are equal (ignoring case), false otherwise.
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
