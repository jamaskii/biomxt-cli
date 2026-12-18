#pragma once
#include <charconv>
#include <cstdio>
#include <limits>
#include <string>
#include <type_traits>
#include <utility>


namespace biomxt::cli::detail {

template <typename T, typename = void>
struct has_to_chars : std::false_type {};

template <typename T>
struct has_to_chars<T, std::void_t<decltype(std::to_chars(
    std::declval<char*>(), std::declval<char*>(), std::declval<T>()))>> : std::true_type {};

} // namespace biomxt::cli::detail


namespace biomxt::cli {

/**
 * @brief Format a numeric cell value with full precision.
 *
 * Integers use std::to_chars. Floating-point values use the shortest
 * round-trip representation, falling back to snprintf when std::to_chars
 * for floating-point is unavailable (e.g. older Apple libc++).
 */
template <typename T>
std::string format_cell(T value) {
    char buf[64];
    if constexpr (biomxt::cli::detail::has_to_chars<T>::value) {
        const auto result = std::to_chars(buf, buf + sizeof(buf), value);
        if (result.ec == std::errc()) {
            return std::string(buf, result.ptr);
        }
    }
    if constexpr (std::is_floating_point_v<T>) {
        const int written = std::snprintf(
            buf, sizeof(buf), "%.*g",
            std::numeric_limits<T>::max_digits10,
            static_cast<double>(value)
        );
        if (written > 0) {
            const size_t length = static_cast<size_t>(written) < sizeof(buf)
                ? static_cast<size_t>(written)
                : sizeof(buf) - 1;
            return std::string(buf, length);
        }
    }
    return std::to_string(value);
}

} // namespace biomxt::cli
