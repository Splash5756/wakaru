#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace wakaru::net {

[[nodiscard]] std::string url_encode(std::string_view value);

[[nodiscard]] std::string base64_encode(std::span<const std::uint8_t> data);

// Resolves a relative, root-relative, or protocol-relative reference against base_url.
[[nodiscard]] std::string resolve_relative_url(std::string_view base_url,
                                               std::string_view reference);

}  // namespace wakaru::net
