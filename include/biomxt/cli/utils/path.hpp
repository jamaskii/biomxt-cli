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

} // namespace biomxt::cli
