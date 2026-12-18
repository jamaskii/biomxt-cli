#pragma once
#include <charconv>
#include <cstddef>
#include <string>


namespace biomxt::cli {

/**
 * @brief Parse a non-negative decimal integer, consuming the whole string.
 *
 * Rejects empty strings, signs, whitespace and trailing characters.
 */
inline bool parse_size(const std::string& text, size_t& out) {
    if (text.empty()) return false;
    if (text[0] < '0' || text[0] > '9') return false;
    size_t value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc() || result.ptr != text.data() + text.size()) {
        return false;
    }
    out = value;
    return true;
}

} // namespace biomxt::cli
