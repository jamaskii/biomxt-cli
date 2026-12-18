#pragma once
#include <filesystem>
#include <string>
#include <system_error>


namespace biomxt::cli {

/**
 * @brief Check whether two paths refer to the same file.
 *
 * Uses filesystem::equivalent when both paths exist (handles relative
 * paths, symlinks and hard links), and falls back to weakly_canonical
 * for paths that do not exist yet.
 */
inline bool same_file(const std::string& a, const std::string& b) {
    std::error_code ec;
    const bool exists_a = std::filesystem::exists(a, ec) && !ec;
    ec.clear();
    const bool exists_b = std::filesystem::exists(b, ec) && !ec;
    if (exists_a && exists_b) {
        ec.clear();
        const bool equivalent = std::filesystem::equivalent(a, b, ec);
        if (!ec) return equivalent;
    }

    ec.clear();
    const auto canonical_a = std::filesystem::weakly_canonical(a, ec);
    if (ec) return a == b;
    ec.clear();
    const auto canonical_b = std::filesystem::weakly_canonical(b, ec);
    if (ec) return a == b;
    return canonical_a == canonical_b;
}

/**
 * @brief Remove a file if it exists, ignoring errors.
 */
inline void remove_file_quiet(const std::string& path) noexcept {
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

/**
 * @brief Rename `from` onto `to`, replacing `to` if it already exists.
 *
 * On POSIX this is an atomic rename. On Windows rename does not replace an
 * existing file, so fall back to removing the target first.
 */
inline bool rename_replace(const std::string& from, const std::string& to) noexcept {
    std::error_code ec;
    std::filesystem::rename(from, to, ec);
    if (!ec) return true;
    std::error_code remove_ec;
    std::filesystem::remove(to, remove_ec);
    ec.clear();
    std::filesystem::rename(from, to, ec);
    return !ec;
}

} // namespace biomxt::cli
