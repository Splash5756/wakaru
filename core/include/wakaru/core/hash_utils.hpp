#pragma once

#include "wakaru/core/result.hpp"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace wakaru {

[[nodiscard]] std::string sha256_hex(std::span<const std::uint8_t> data);

[[nodiscard]] std::string sha256_hex(std::string_view text);

// Fast, deterministic content fingerprint for files:
// SHA-256 of (file_size + first 64 KiB + last 64 KiB) for large files,
// or full content + file_size for files <= 128 KiB.
[[nodiscard]] Result<std::string> compute_file_fingerprint(const std::filesystem::path& path);

}  // namespace wakaru
