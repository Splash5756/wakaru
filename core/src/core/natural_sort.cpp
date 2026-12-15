#include "wakaru/core/natural_sort.hpp"

#include <cctype>
#include <cstddef>

namespace wakaru {

namespace {

[[nodiscard]] inline bool is_ascii_digit(char c) noexcept {
    return c >= '0' && c <= '9';
}

[[nodiscard]] inline unsigned char lower_ascii_char(char c) noexcept {
    if (c >= 'A' && c <= 'Z') {
        return static_cast<unsigned char>(c - 'A' + 'a');
    }
    return static_cast<unsigned char>(c);
}

}  // namespace

std::string to_lower_ascii(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (char c : input) {
        out.push_back(static_cast<char>(lower_ascii_char(c)));
    }
    return out;
}

std::string extension_lower(const std::filesystem::path& path) {
    return to_lower_ascii(path.extension().string());
}

bool natural_less(std::string_view lhs, std::string_view rhs) noexcept {
    std::size_t i = 0;
    std::size_t j = 0;

    while (i < lhs.size() && j < rhs.size()) {
        if (is_ascii_digit(lhs[i]) && is_ascii_digit(rhs[j])) {
            const std::size_t lhs_start = i;
            const std::size_t rhs_start = j;

            while (i < lhs.size() && is_ascii_digit(lhs[i])) ++i;
            while (j < rhs.size() && is_ascii_digit(rhs[j])) ++j;

            // Strip leading zeros for numeric magnitude comparison.
            std::size_t lhs_nz = lhs_start;
            while (lhs_nz < i && lhs[lhs_nz] == '0') ++lhs_nz;

            std::size_t rhs_nz = rhs_start;
            while (rhs_nz < j && rhs[rhs_nz] == '0') ++rhs_nz;

            const std::size_t lhs_sig_len = i - lhs_nz;
            const std::size_t rhs_sig_len = j - rhs_nz;

            if (lhs_sig_len != rhs_sig_len) {
                return lhs_sig_len < rhs_sig_len;
            }

            for (std::size_t k = 0; k < lhs_sig_len; ++k) {
                if (lhs[lhs_nz + k] != rhs[rhs_nz + k]) {
                    return lhs[lhs_nz + k] < rhs[rhs_nz + k];
                }
            }
            // Numerically equal digit runs; defer leading-zero tie-break to end
            // so "01b" vs "1a" still sorts by 'a' < 'b' first.
        } else {
            const unsigned char cl = lower_ascii_char(lhs[i]);
            const unsigned char cr = lower_ascii_char(rhs[j]);
            if (cl != cr) {
                return cl < cr;
            }
            ++i;
            ++j;
        }
    }

    if (i != lhs.size() || j != rhs.size()) {
        return i == lhs.size();
    }

    // Deterministic tie-breaker to preserve strict weak ordering for strings
    // differing only in case or leading zeros (e.g., "page01" vs "page1").
    return lhs < rhs;
}

}  // namespace wakaru
