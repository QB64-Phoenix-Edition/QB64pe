#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace LibQB::ASCII {
    /// @brief Checks whether a character is an ASCII whitespace character (' ', '\t', '\n', '\v', '\f', '\r').
    /// @param ch The character to check.
    /// @return true if the character is ASCII whitespace; false otherwise.
    constexpr bool IsSpace(unsigned char ch) noexcept {
        return ch == ' ' || (ch >= '\t' && ch <= '\r');
    }

    /// @brief Checks whether a character is an ASCII whitespace character (' ', '\t', '\n', '\v', '\f', '\r').
    /// @param ch The character to check.
    /// @return true if the character is ASCII whitespace; false otherwise.
    constexpr bool IsSpace(char ch) noexcept {
        return IsSpace(static_cast<unsigned char>(ch));
    }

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

    /// @brief Converts all ASCII letters in a string to uppercase in place.
    /// @param str The string to modify in place.
    inline void StringToUpper(std::string &str) noexcept {
        for (char &ch : str)
            ch = ToUpper(ch);
    }

    /// @brief Converts all ASCII letters in a string to lowercase in place.
    /// @param str The string to modify in place.
    inline void StringToLower(std::string &str) noexcept {
        for (char &ch : str)
            ch = ToLower(ch);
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

    /// @brief Checks whether haystack contains needle, ignoring ASCII case.
    /// @param haystack The string to search within.
    /// @param needle The substring to search for.
    /// @return true if needle occurs in haystack (or if needle is empty), false otherwise.
    constexpr bool StringContainsIgnoreCase(std::string_view haystack, std::string_view needle) noexcept {
        if (needle.empty())
            return true;
        if (needle.size() > haystack.size())
            return false;

        for (std::size_t i = 0; i <= haystack.size() - needle.size(); ++i) {
            if (StringEqualsIgnoreCase(haystack.substr(i, needle.size()), needle))
                return true;
        }

        return false;
    }
} // namespace LibQB::ASCII
