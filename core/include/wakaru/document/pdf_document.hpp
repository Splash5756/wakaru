#pragma once

#include "wakaru/document/document_interface.hpp"

#include <memory>
#include <mutex>

namespace poppler {
class document;
}

namespace wakaru::document {

class PdfDocument final : public IDocument {
public:
    PdfDocument();
    ~PdfDocument() override;

    [[nodiscard]] Result<void> open(const std::filesystem::path& path) override;
    void close() override;
    [[nodiscard]] bool is_open() const noexcept override;
    [[nodiscard]] const std::filesystem::path& source_path() const noexcept override;

    [[nodiscard]] Result<DocumentMetadata> metadata() const override;
    [[nodiscard]] std::size_t page_count() const noexcept override;
    [[nodiscard]] Result<std::vector<DocumentTocEntry>> table_of_contents() const override;

    [[nodiscard]] Result<std::string> page_text(std::size_t page_index) const override;
    [[nodiscard]] Result<std::string> select_text(std::size_t page_index,
                                                  std::size_t start_offset,
                                                  std::size_t end_offset) const override;
    [[nodiscard]] Result<std::string> select_text_in_rect(std::size_t page_index,
                                                          const TextRect& rect) const override;
    [[nodiscard]] Result<std::vector<TextBox>> page_text_boxes(
        std::size_t page_index) const override;
    [[nodiscard]] Result<media::DecodedImage> render_page(std::size_t page_index,
                                                          double dpi = 150.0) const override;
    [[nodiscard]] Result<std::vector<SearchMatch>> search(
        std::string_view query,
        bool case_sensitive = false) const override;

private:
    mutable std::mutex mutex_;
    std::filesystem::path path_;
    std::unique_ptr<poppler::document> doc_;
    std::size_t page_count_ = 0;
};

}  // namespace wakaru::document
