#pragma once

#include "wakaru/core/result.hpp"
#include "wakaru/media/image_decoder.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wakaru::document {

struct DocumentMetadata {
    std::string title;
    std::string author;
    std::string language;
    std::string format;
    std::size_t page_count = 0;
};

struct DocumentTocEntry {
    std::string title;
    std::size_t page_index = 0;
    int level = 0;
};

struct TextRect {
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
};

struct TextBox {
    TextRect bounds;
    std::string text;
};

struct SearchMatch {
    std::size_t page_index = 0;
    std::size_t char_offset = 0;  // UTF-8 codepoint offset on page
    std::size_t length = 0;       // UTF-8 codepoint length
    std::string snippet;
    std::optional<TextRect> bounds;
};

// Shared UTF-8 safe selection & search utilities used across IDocument implementations.
[[nodiscard]] std::size_t utf8_codepoint_count(std::string_view text) noexcept;
[[nodiscard]] Result<std::string> utf8_slice(std::string_view text,
                                             std::size_t start_cp,
                                             std::size_t end_cp);
[[nodiscard]] std::vector<SearchMatch> find_text_matches(std::size_t page_index,
                                                         std::string_view page_text,
                                                         std::string_view query,
                                                         bool case_sensitive = false);

class IDocument {
public:
    virtual ~IDocument() = default;

    [[nodiscard]] virtual Result<void> open(const std::filesystem::path& path) = 0;
    virtual void close() = 0;
    [[nodiscard]] virtual bool is_open() const noexcept = 0;
    [[nodiscard]] virtual const std::filesystem::path& source_path() const noexcept = 0;

    [[nodiscard]] virtual Result<DocumentMetadata> metadata() const = 0;
    [[nodiscard]] virtual std::size_t page_count() const noexcept = 0;
    [[nodiscard]] virtual Result<std::vector<DocumentTocEntry>> table_of_contents() const = 0;

    [[nodiscard]] virtual Result<std::string> page_text(std::size_t page_index) const = 0;

    // Extracts a UTF-8 codepoint range [start_offset, end_offset) from page_index.
    [[nodiscard]] virtual Result<std::string> select_text(std::size_t page_index,
                                                          std::size_t start_offset,
                                                          std::size_t end_offset) const = 0;

    // Extracts text inside a spatial rectangle (primarily for PDF pages).
    [[nodiscard]] virtual Result<std::string> select_text_in_rect(std::size_t page_index,
                                                                  const TextRect& rect) const = 0;

    [[nodiscard]] virtual Result<std::vector<TextBox>> page_text_boxes(
        std::size_t page_index) const = 0;

    // Renders a fixed-layout page (PDF) to RGBA8888 DecodedImage.
    [[nodiscard]] virtual Result<media::DecodedImage> render_page(std::size_t page_index,
                                                                  double dpi = 150.0) const = 0;

    [[nodiscard]] virtual Result<std::vector<SearchMatch>> search(
        std::string_view query,
        bool case_sensitive = false) const = 0;
};

}  // namespace wakaru::document
