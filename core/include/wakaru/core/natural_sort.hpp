#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace wakaru {

[[nodiscard]] std::string to_lower_ascii(std::string_view input);

[[nodiscard]] std::string extension_lower(const std::filesystem::path& path);

// Strict weak ordering natural alphanumeric comparison (case-insensitive primary,
// exact byte tie-breaker so std::sort invariants always hold).
[[nodiscard]] bool natural_less(std::string_view lhs, std::string_view rhs) noexcept;

}  // namespace wakaru
