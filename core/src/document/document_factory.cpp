#include "wakaru/document/document_factory.hpp"

#include "wakaru/core/natural_sort.hpp"
#include "wakaru/document/docx_document.hpp"
#include "wakaru/document/epub_document.hpp"
#include "wakaru/document/pdf_document.hpp"
#include "wakaru/document/text_document.hpp"

#include <algorithm>
#include <cstdint>

namespace wakaru::document {

namespace {

// Advances byte offset by one UTF-8 codepoint.
std::size_t next_utf8_byte(std::string_view text, std::size_t byte_pos) noexcept {
    if (byte_pos >= text.size()) {
        return text.size();
    }
    const unsigned char c = static_cast<unsigned char>(text[byte_pos]);
    std::size_t step = 1;
    if ((c & 0x80u) == 0x00u) {
        step = 1;
    } else if ((c & 0xE0u) == 0xC0u) {
        step = 2;
    } else if ((c & 0xF0u) == 0xE0u) {
        step = 3;
    } else if ((c & 0xF8u) == 0xF0u) {
        step = 4;
    }
    return std::min(text.size(), byte_pos + step);
}

std::vector<std::size_t> utf8_codepoint_offsets(std::string_view text) {
    std::vector<std::size_t> offsets;
    offsets.reserve(text.size() + 1);
    std::size_t pos = 0;
    while (pos < text.size()) {
        offsets.push_back(pos);
        pos = next_utf8_byte(text, pos);
    }
    offsets.push_back(text.size());
    return offsets;
}

std::string make_snippet(std::string_view text,
                         const std::vector<std::size_t>& cp_offsets,
                         std::size_t match_cp,
                         std::size_t match_len_cp) {
    const std::size_t total_cp = cp_offsets.size() - 1;
    const std::size_t context = 32;
    const std::size_t start_cp = (match_cp > context) ? (match_cp - context) : 0;
    const std::size_t end_cp = std::min(total_cp, match_cp + match_len_cp + context);

    std::string raw(text.substr(cp_offsets[start_cp], cp_offsets[end_cp] - cp_offsets[start_cp]));
    for (char& ch : raw) {
        if (ch == '\n' || ch == '\r' || ch == '\t') {
            ch = ' ';
        }
    }
    return raw;
}

}  // namespace

std::size_t utf8_codepoint_count(std::string_view text) noexcept {
    std::size_t count = 0;
    std::size_t pos = 0;
    while (pos < text.size()) {
        pos = next_utf8_byte(text, pos);
        ++count;
    }
    return count;
}

Result<std::string> utf8_slice(std::string_view text, std::size_t start_cp, std::size_t end_cp) {
    if (start_cp > end_cp) {
        return Result<std::string>::err(ErrorCode::InvalidArgument,
                                        "Selection start offset exceeds end offset");
    }
    const auto offsets = utf8_codepoint_offsets(text);
    const std::size_t total_cp = offsets.size() - 1;
    if (start_cp > total_cp) {
        return Result<std::string>::err(ErrorCode::InvalidArgument,
                                        "Selection start offset out of range");
    }
    const std::size_t clamped_end = std::min(end_cp, total_cp);
    const std::size_t byte_start = offsets[start_cp];
    const std::size_t byte_end = offsets[clamped_end];
    return Result<std::string>::ok(std::string(text.substr(byte_start, byte_end - byte_start)));
}

std::vector<SearchMatch> find_text_matches(std::size_t page_index,
                                           std::string_view page_text,
                                           std::string_view query,
                                           bool case_sensitive) {
    std::vector<SearchMatch> matches;
    if (query.empty() || page_text.empty()) {
        return matches;
    }

    const std::string haystack =
        case_sensitive ? std::string(page_text) : to_lower_ascii(page_text);
    const std::string needle = case_sensitive ? std::string(query) : to_lower_ascii(query);

    const auto cp_offsets = utf8_codepoint_offsets(page_text);
    const std::size_t query_cp_len = utf8_codepoint_count(query);

    std::size_t byte_pos = 0;
    while ((byte_pos = haystack.find(needle, byte_pos)) != std::string::npos) {
        const auto it = std::lower_bound(cp_offsets.begin(), cp_offsets.end(), byte_pos);
        const std::size_t cp_idx = static_cast<std::size_t>(it - cp_offsets.begin());

        SearchMatch m;
        m.page_index = page_index;
        m.char_offset = cp_idx;
        m.length = query_cp_len;
        m.snippet = make_snippet(page_text, cp_offsets, cp_idx, query_cp_len);
        matches.push_back(std::move(m));

        byte_pos += needle.size();
    }

    return matches;
}

std::unique_ptr<DocumentFactory> DocumentFactory::create_default(
    std::shared_ptr<const archive::IArchiveFactory> archive_factory) {
    auto factory = std::make_unique<DocumentFactory>();
    factory->archive_factory_ = std::move(archive_factory);

    factory->register_extension(".pdf", []() { return std::make_unique<PdfDocument>(); });
    factory->register_extension(".txt", []() { return std::make_unique<TextDocument>(); });
    factory->register_extension(".md", []() { return std::make_unique<TextDocument>(); });

    if (factory->archive_factory_) {
        auto arch = factory->archive_factory_;
        factory->register_extension(".epub",
                                    [arch]() { return std::make_unique<EpubDocument>(*arch); });
        factory->register_extension(".docx",
                                    [arch]() { return std::make_unique<DocxDocument>(*arch); });
    }

    return factory;
}

void DocumentFactory::register_extension(std::string ext, CreatorFn creator) {
    creators_[to_lower_ascii(ext)] = std::move(creator);
}

bool DocumentFactory::supports(const std::filesystem::path& path) const {
    const std::string ext = extension_lower(path);
    return creators_.find(ext) != creators_.end();
}

Result<std::unique_ptr<IDocument>> DocumentFactory::open(const std::filesystem::path& path) const {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return Result<std::unique_ptr<IDocument>>::err(
            ErrorCode::NotFound, "Document does not exist: " + path.string());
    }

    const std::string ext = extension_lower(path);
    const auto it = creators_.find(ext);
    if (it == creators_.end()) {
        return Result<std::unique_ptr<IDocument>>::err(ErrorCode::UnsupportedFormat,
                                                       "Unsupported document format: " + ext);
    }

    auto doc = it->second();
    auto res = doc->open(path);
    if (!res) {
        return Result<std::unique_ptr<IDocument>>::err(res.error());
    }
    return Result<std::unique_ptr<IDocument>>::ok(std::move(doc));
}

}  // namespace wakaru::document
