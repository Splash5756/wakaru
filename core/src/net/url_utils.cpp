#include "wakaru/net/url_utils.hpp"

#include <cctype>
#include <cstdio>
#include <sstream>
#include <vector>

namespace wakaru::net {

namespace {

bool is_unreserved(unsigned char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '-' || c == '_' || c == '.' || c == '~';
}

std::string normalize_dot_segments(std::string_view path) {
    const bool leading_slash = !path.empty() && path.front() == '/';
    const bool trailing_slash = path.size() > 1 && path.back() == '/';

    std::vector<std::string_view> stack;
    std::size_t pos = 0;
    while (pos <= path.size()) {
        const std::size_t slash = path.find('/', pos);
        const std::string_view seg =
            (slash == std::string_view::npos) ? path.substr(pos) : path.substr(pos, slash - pos);

        if (seg == "..") {
            if (!stack.empty()) {
                stack.pop_back();
            }
        } else if (!seg.empty() && seg != ".") {
            stack.push_back(seg);
        }

        if (slash == std::string_view::npos) break;
        pos = slash + 1;
    }

    std::string out;
    if (leading_slash) out.push_back('/');
    for (std::size_t i = 0; i < stack.size(); ++i) {
        if (i > 0) out.push_back('/');
        out.append(stack[i]);
    }
    if (trailing_slash && (out.empty() || out.back() != '/')) {
        out.push_back('/');
    }
    return out;
}

}  // namespace

std::string url_encode(std::string_view value) {
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out;
    out.reserve(value.size() * 2);
    for (char ch : value) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (is_unreserved(c)) {
            out.push_back(ch);
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0x0Fu]);
            out.push_back(kHex[c & 0x0Fu]);
        }
    }
    return out;
}

std::string base64_encode(std::span<const std::uint8_t> data) {
    static constexpr char kTable[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4);

    std::size_t i = 0;
    while (i + 3 <= data.size()) {
        const std::uint32_t triple = (static_cast<std::uint32_t>(data[i]) << 16) |
                                     (static_cast<std::uint32_t>(data[i + 1]) << 8) |
                                     static_cast<std::uint32_t>(data[i + 2]);
        out.push_back(kTable[(triple >> 18) & 0x3Fu]);
        out.push_back(kTable[(triple >> 12) & 0x3Fu]);
        out.push_back(kTable[(triple >> 6) & 0x3Fu]);
        out.push_back(kTable[triple & 0x3Fu]);
        i += 3;
    }

    const std::size_t rem = data.size() - i;
    if (rem == 1) {
        const std::uint32_t val = static_cast<std::uint32_t>(data[i]) << 16;
        out.push_back(kTable[(val >> 18) & 0x3Fu]);
        out.push_back(kTable[(val >> 12) & 0x3Fu]);
        out.push_back('=');
        out.push_back('=');
    } else if (rem == 2) {
        const std::uint32_t val = (static_cast<std::uint32_t>(data[i]) << 16) |
                                  (static_cast<std::uint32_t>(data[i + 1]) << 8);
        out.push_back(kTable[(val >> 18) & 0x3Fu]);
        out.push_back(kTable[(val >> 12) & 0x3Fu]);
        out.push_back(kTable[(val >> 6) & 0x3Fu]);
        out.push_back('=');
    }

    return out;
}

std::string resolve_relative_url(std::string_view base_url, std::string_view reference) {
    // Trim whitespace around reference.
    while (!reference.empty() && std::isspace(static_cast<unsigned char>(reference.front()))) {
        reference.remove_prefix(1);
    }
    while (!reference.empty() && std::isspace(static_cast<unsigned char>(reference.back()))) {
        reference.remove_suffix(1);
    }
    if (reference.empty()) {
        return {};
    }

    // Already absolute (http://, https://, data:, etc.).
    if (reference.find("://") != std::string_view::npos || reference.rfind("data:", 0) == 0) {
        return std::string(reference);
    }

    const std::size_t scheme_end = base_url.find("://");
    if (scheme_end == std::string_view::npos) {
        return std::string(reference);
    }

    const std::string_view scheme = base_url.substr(0, scheme_end);
    const std::size_t auth_start = scheme_end + 3;
    const std::size_t path_start = base_url.find('/', auth_start);
    const std::string_view origin =
        (path_start == std::string_view::npos) ? base_url : base_url.substr(0, path_start);

    // Protocol-relative URL: //cdn.example.com/img.png
    if (reference.rfind("//", 0) == 0) {
        return std::string(scheme) + ":" + std::string(reference);
    }

    // Split query/fragment from reference so dot-segment normalization doesn't touch query.
    const std::size_t qf = reference.find_first_of("?#");
    const std::string_view ref_path =
        (qf == std::string_view::npos) ? reference : reference.substr(0, qf);
    const std::string_view ref_suffix =
        (qf == std::string_view::npos) ? std::string_view{} : reference.substr(qf);

    if (!ref_path.empty() && ref_path.front() == '/') {
        return std::string(origin) + normalize_dot_segments(ref_path) + std::string(ref_suffix);
    }

    // Relative to base directory path.
    std::string_view base_path =
        (path_start == std::string_view::npos) ? std::string_view{"/"} : base_url.substr(path_start);
    if (const std::size_t base_qf = base_path.find_first_of("?#");
        base_qf != std::string_view::npos) {
        base_path = base_path.substr(0, base_qf);
    }
    const std::size_t last_slash = base_path.rfind('/');
    const std::string_view base_dir =
        (last_slash == std::string_view::npos) ? std::string_view{"/"} : base_path.substr(0, last_slash + 1);

    std::string merged(base_dir);
    merged.append(ref_path);
    return std::string(origin) + normalize_dot_segments(merged) + std::string(ref_suffix);
}

}  // namespace wakaru::net
