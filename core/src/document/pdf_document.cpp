#include "wakaru/document/pdf_document.hpp"

#if defined(WAKARU_ENABLE_POPPLER) && !WAKARU_ENABLE_POPPLER
namespace poppler {
class document {};
}  // namespace poppler

namespace wakaru::document {

PdfDocument::PdfDocument() = default;
PdfDocument::~PdfDocument() = default;

Result<void> PdfDocument::open(const std::filesystem::path&) {
    return Result<void>::err(ErrorCode::UnsupportedFormat,
                             "PDF support is not enabled in this platform build");
}
void PdfDocument::close() {
    std::scoped_lock lock(mutex_);
    path_.clear();
    page_count_ = 0;
}
bool PdfDocument::is_open() const noexcept { return false; }
const std::filesystem::path& PdfDocument::source_path() const noexcept { return path_; }
Result<DocumentMetadata> PdfDocument::metadata() const {
    return Result<DocumentMetadata>::err(ErrorCode::UnsupportedFormat,
                                         "PDF support is not enabled in this platform build");
}
std::size_t PdfDocument::page_count() const noexcept { return 0; }
Result<std::vector<DocumentTocEntry>> PdfDocument::table_of_contents() const {
    return Result<std::vector<DocumentTocEntry>>::ok({});
}
Result<std::string> PdfDocument::page_text(std::size_t) const {
    return Result<std::string>::err(ErrorCode::UnsupportedFormat,
                                    "PDF support is not enabled in this platform build");
}
Result<std::string> PdfDocument::select_text(std::size_t, std::size_t, std::size_t) const {
    return Result<std::string>::err(ErrorCode::UnsupportedFormat,
                                    "PDF support is not enabled in this platform build");
}
Result<std::string> PdfDocument::select_text_in_rect(std::size_t, const TextRect&) const {
    return Result<std::string>::err(ErrorCode::UnsupportedFormat,
                                    "PDF support is not enabled in this platform build");
}
Result<std::vector<TextBox>> PdfDocument::page_text_boxes(std::size_t) const {
    return Result<std::vector<TextBox>>::ok({});
}
Result<media::DecodedImage> PdfDocument::render_page(std::size_t, double) const {
    return Result<media::DecodedImage>::err(ErrorCode::UnsupportedFormat,
                                            "PDF support is not enabled in this platform build");
}
Result<std::vector<SearchMatch>> PdfDocument::search(std::string_view, bool) const {
    return Result<std::vector<SearchMatch>>::ok({});
}

}  // namespace wakaru::document
#else

#include <poppler/cpp/poppler-document.h>
#include <poppler/cpp/poppler-image.h>
#include <poppler/cpp/poppler-page-renderer.h>
#include <poppler/cpp/poppler-page.h>
#include <poppler/cpp/poppler-toc.h>

#include <cstring>

namespace wakaru::document {

namespace {

std::string ustring_to_utf8(const poppler::ustring& ustr) {
    const auto bytes = ustr.to_utf8();
    return std::string(bytes.begin(), bytes.end());
}

void collect_toc_items(const poppler::toc_item* item,
                       int level,
                       std::vector<DocumentTocEntry>& out) {
    if (item == nullptr) {
        return;
    }
    const std::string title = ustring_to_utf8(item->title());
    if (!title.empty()) {
        out.push_back(DocumentTocEntry{title, 0, level});
    }
    for (const auto* child : item->children()) {
        collect_toc_items(child, level + 1, out);
    }
}

}  // namespace

PdfDocument::PdfDocument() = default;
PdfDocument::~PdfDocument() = default;

Result<void> PdfDocument::open(const std::filesystem::path& path) {
    std::scoped_lock lock(mutex_);
    doc_.reset();
    path_.clear();
    page_count_ = 0;

    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        return Result<void>::err(ErrorCode::NotFound, "PDF file not found: " + path.string());
    }

    std::unique_ptr<poppler::document> loaded(poppler::document::load_from_file(path.string()));
    if (!loaded) {
        return Result<void>::err(ErrorCode::CorruptedData,
                                 "Failed to open PDF document: " + path.string());
    }
    if (loaded->is_locked()) {
        return Result<void>::err(ErrorCode::PermissionDenied,
                                 "PDF document is password-protected: " + path.string());
    }

    const int pages = loaded->pages();
    if (pages < 0) {
        return Result<void>::err(ErrorCode::CorruptedData, "Invalid PDF page count");
    }

    doc_ = std::move(loaded);
    path_ = path;
    page_count_ = static_cast<std::size_t>(pages);
    return Result<void>::ok();
}

void PdfDocument::close() {
    std::scoped_lock lock(mutex_);
    doc_.reset();
    path_.clear();
    page_count_ = 0;
}

bool PdfDocument::is_open() const noexcept {
    std::scoped_lock lock(mutex_);
    return doc_ != nullptr;
}

const std::filesystem::path& PdfDocument::source_path() const noexcept {
    return path_;
}

Result<DocumentMetadata> PdfDocument::metadata() const {
    std::scoped_lock lock(mutex_);
    if (!doc_) {
        return Result<DocumentMetadata>::err(ErrorCode::InvalidArgument, "PDF is not open");
    }

    DocumentMetadata meta;
    meta.title = ustring_to_utf8(doc_->get_title());
    if (meta.title.empty()) {
        meta.title = path_.stem().string();
    }
    meta.author = ustring_to_utf8(doc_->get_author());
    meta.format = "pdf";
    meta.page_count = page_count_;
    return Result<DocumentMetadata>::ok(std::move(meta));
}

std::size_t PdfDocument::page_count() const noexcept {
    std::scoped_lock lock(mutex_);
    return page_count_;
}

Result<std::vector<DocumentTocEntry>> PdfDocument::table_of_contents() const {
    std::scoped_lock lock(mutex_);
    if (!doc_) {
        return Result<std::vector<DocumentTocEntry>>::err(ErrorCode::InvalidArgument,
                                                          "PDF is not open");
    }

    std::vector<DocumentTocEntry> entries;
    std::unique_ptr<poppler::toc> toc(doc_->create_toc());
    if (toc && toc->root() != nullptr) {
        for (const auto* child : toc->root()->children()) {
            collect_toc_items(child, 0, entries);
        }
    }
    return Result<std::vector<DocumentTocEntry>>::ok(std::move(entries));
}

Result<std::string> PdfDocument::page_text(std::size_t page_index) const {
    std::scoped_lock lock(mutex_);
    if (!doc_) {
        return Result<std::string>::err(ErrorCode::InvalidArgument, "PDF is not open");
    }
    if (page_index >= page_count_) {
        return Result<std::string>::err(ErrorCode::NotFound, "PDF page index out of range");
    }

    std::unique_ptr<poppler::page> page(doc_->create_page(static_cast<int>(page_index)));
    if (!page) {
        return Result<std::string>::err(ErrorCode::CorruptedData, "Failed to load PDF page");
    }

    return Result<std::string>::ok(ustring_to_utf8(page->text()));
}

Result<std::string> PdfDocument::select_text(std::size_t page_index,
                                             std::size_t start_offset,
                                             std::size_t end_offset) const {
    auto text_res = page_text(page_index);
    if (!text_res) {
        return text_res;
    }
    return utf8_slice(text_res.value(), start_offset, end_offset);
}

Result<std::string> PdfDocument::select_text_in_rect(std::size_t page_index,
                                                     const TextRect& rect) const {
    std::scoped_lock lock(mutex_);
    if (!doc_) {
        return Result<std::string>::err(ErrorCode::InvalidArgument, "PDF is not open");
    }
    if (page_index >= page_count_) {
        return Result<std::string>::err(ErrorCode::NotFound, "PDF page index out of range");
    }

    std::unique_ptr<poppler::page> page(doc_->create_page(static_cast<int>(page_index)));
    if (!page) {
        return Result<std::string>::err(ErrorCode::CorruptedData, "Failed to load PDF page");
    }

    const poppler::rectf area(rect.x, rect.y, rect.width, rect.height);
    return Result<std::string>::ok(ustring_to_utf8(page->text(area)));
}

Result<std::vector<TextBox>> PdfDocument::page_text_boxes(std::size_t page_index) const {
    std::scoped_lock lock(mutex_);
    if (!doc_) {
        return Result<std::vector<TextBox>>::err(ErrorCode::InvalidArgument, "PDF is not open");
    }
    if (page_index >= page_count_) {
        return Result<std::vector<TextBox>>::err(ErrorCode::NotFound,
                                                 "PDF page index out of range");
    }

    std::unique_ptr<poppler::page> page(doc_->create_page(static_cast<int>(page_index)));
    if (!page) {
        return Result<std::vector<TextBox>>::err(ErrorCode::CorruptedData,
                                                 "Failed to load PDF page");
    }

    std::vector<TextBox> boxes;
    const auto poppler_boxes = page->text_list();
    boxes.reserve(poppler_boxes.size());
    for (const auto& tb : poppler_boxes) {
        const auto bbox = tb.bbox();
        TextBox out;
        out.bounds = TextRect{bbox.x(), bbox.y(), bbox.width(), bbox.height()};
        out.text = ustring_to_utf8(tb.text());
        boxes.push_back(std::move(out));
    }
    return Result<std::vector<TextBox>>::ok(std::move(boxes));
}

Result<media::DecodedImage> PdfDocument::render_page(std::size_t page_index, double dpi) const {
    std::scoped_lock lock(mutex_);
    if (!doc_) {
        return Result<media::DecodedImage>::err(ErrorCode::InvalidArgument, "PDF is not open");
    }
    if (page_index >= page_count_) {
        return Result<media::DecodedImage>::err(ErrorCode::NotFound, "PDF page index out of range");
    }
    if (dpi <= 0.0 || dpi > 600.0) {
        return Result<media::DecodedImage>::err(ErrorCode::InvalidArgument,
                                                "DPI must be within (0, 600]");
    }
    if (!poppler::page_renderer::can_render()) {
        return Result<media::DecodedImage>::err(ErrorCode::InternalError,
                                                "Poppler renderer backend unavailable");
    }

    std::unique_ptr<poppler::page> page(doc_->create_page(static_cast<int>(page_index)));
    if (!page) {
        return Result<media::DecodedImage>::err(ErrorCode::CorruptedData,
                                                "Failed to load PDF page");
    }

    poppler::page_renderer renderer;
    renderer.set_render_hint(poppler::page_renderer::antialiasing, true);
    renderer.set_render_hint(poppler::page_renderer::text_antialiasing, true);
    renderer.set_image_format(poppler::image::format_argb32);

    const poppler::image rendered = renderer.render_page(page.get(), dpi, dpi);
    if (!rendered.is_valid() || rendered.width() <= 0 || rendered.height() <= 0) {
        return Result<media::DecodedImage>::err(ErrorCode::InternalError,
                                                "Failed to render PDF page");
    }

    media::DecodedImage out;
    out.width = static_cast<std::uint32_t>(rendered.width());
    out.height = static_cast<std::uint32_t>(rendered.height());
    out.stride = out.width * 4u;
    out.rgba_pixels.resize(static_cast<std::size_t>(out.stride) * out.height);

    const auto* src_base = reinterpret_cast<const std::uint8_t*>(rendered.const_data());
    const int src_stride = rendered.bytes_per_row();
    const auto fmt = rendered.format();

    for (std::uint32_t y = 0; y < out.height; ++y) {
        const std::uint8_t* src_row = src_base + static_cast<std::size_t>(y) * src_stride;
        std::uint8_t* dst_row = out.rgba_pixels.data() + static_cast<std::size_t>(y) * out.stride;

        if (fmt == poppler::image::format_argb32) {
            for (std::uint32_t x = 0; x < out.width; ++x) {
                std::uint32_t argb = 0;
                std::memcpy(&argb, src_row + x * 4u, 4);
                dst_row[x * 4u + 0u] = static_cast<std::uint8_t>((argb >> 16) & 0xFFu);
                dst_row[x * 4u + 1u] = static_cast<std::uint8_t>((argb >> 8) & 0xFFu);
                dst_row[x * 4u + 2u] = static_cast<std::uint8_t>(argb & 0xFFu);
                dst_row[x * 4u + 3u] = static_cast<std::uint8_t>((argb >> 24) & 0xFFu);
            }
        } else if (fmt == poppler::image::format_rgb24) {
            for (std::uint32_t x = 0; x < out.width; ++x) {
                dst_row[x * 4u + 0u] = src_row[x * 3u + 0u];
                dst_row[x * 4u + 1u] = src_row[x * 3u + 1u];
                dst_row[x * 4u + 2u] = src_row[x * 3u + 2u];
                dst_row[x * 4u + 3u] = 0xFFu;
            }
        } else if (fmt == poppler::image::format_bgr24) {
            for (std::uint32_t x = 0; x < out.width; ++x) {
                dst_row[x * 4u + 0u] = src_row[x * 3u + 2u];
                dst_row[x * 4u + 1u] = src_row[x * 3u + 1u];
                dst_row[x * 4u + 2u] = src_row[x * 3u + 0u];
                dst_row[x * 4u + 3u] = 0xFFu;
            }
        } else {
            return Result<media::DecodedImage>::err(ErrorCode::UnsupportedFormat,
                                                    "Unsupported Poppler image pixel format");
        }
    }

    return Result<media::DecodedImage>::ok(std::move(out));
}

Result<std::vector<SearchMatch>> PdfDocument::search(std::string_view query,
                                                     bool case_sensitive) const {
    std::scoped_lock lock(mutex_);
    if (!doc_) {
        return Result<std::vector<SearchMatch>>::err(ErrorCode::InvalidArgument, "PDF is not open");
    }
    if (query.empty()) {
        return Result<std::vector<SearchMatch>>::ok({});
    }

    std::vector<SearchMatch> all_matches;
    const poppler::ustring uquery =
        poppler::ustring::from_utf8(query.data(), static_cast<int>(query.size()));
    const auto cs = case_sensitive ? poppler::case_sensitive : poppler::case_insensitive;

    for (std::size_t idx = 0; idx < page_count_; ++idx) {
        std::unique_ptr<poppler::page> page(doc_->create_page(static_cast<int>(idx)));
        if (!page) {
            continue;
        }
        const std::string text = ustring_to_utf8(page->text());
        auto page_matches = find_text_matches(idx, text, query, case_sensitive);

        // Attach spatial bounding rectangles via Poppler's native page->search().
        std::vector<TextRect> rects;
        poppler::rectf rect;
        auto dir = poppler::page::search_from_top;
        while (page->search(uquery, rect, dir, cs)) {
            rects.push_back(TextRect{rect.x(), rect.y(), rect.width(), rect.height()});
            dir = poppler::page::search_next_result;
        }

        for (std::size_t i = 0; i < page_matches.size(); ++i) {
            if (i < rects.size()) {
                page_matches[i].bounds = rects[i];
            }
            all_matches.push_back(std::move(page_matches[i]));
        }
    }

    return Result<std::vector<SearchMatch>>::ok(std::move(all_matches));
}

}  // namespace wakaru::document
#endif
