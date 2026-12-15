#include "wakaru/document/text_document.hpp"

#include "wakaru/core/natural_sort.hpp"

#include <cctype>
#include <fstream>
#include <sstream>

namespace wakaru::document {

namespace {

std::string trim_copy(std::string_view s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return std::string(s.substr(start, end - start));
}

bool parse_markdown_heading(std::string_view line, int& out_level, std::string& out_title) {
    std::size_t hashes = 0;
    while (hashes < line.size() && hashes < 6 && line[hashes] == '#') {
        ++hashes;
    }
    if (hashes == 0 || hashes >= line.size() || line[hashes] != ' ') {
        return false;
    }
    out_level = static_cast<int>(hashes - 1);
    out_title = trim_copy(line.substr(hashes + 1));
    return !out_title.empty();
}

}  // namespace

Result<void> TextDocument::open(const std::filesystem::path& path) {
    close();

    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        return Result<void>::err(ErrorCode::NotFound, "Text file not found: " + path.string());
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return Result<void>::err(ErrorCode::IoError, "Failed to open text file: " + path.string());
    }

    std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    // Strip UTF-8 BOM if present and normalize CRLF -> LF.
    if (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB && static_cast<unsigned char>(raw[2]) == 0xBF) {
        raw.erase(0, 3);
    }

    std::string content;
    content.reserve(raw.size());
    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\r') {
            if (i + 1 < raw.size() && raw[i + 1] == '\n') {
                continue;
            }
            content.push_back('\n');
        } else {
            content.push_back(raw[i]);
        }
    }

    const std::string ext = extension_lower(path);
    const bool is_markdown = (ext == ".md");

    DocumentMetadata meta;
    meta.title = path.stem().string();
    meta.format = is_markdown ? "md" : "txt";

    std::vector<std::string> sections;
    std::vector<DocumentTocEntry> toc;

    if (is_markdown) {
        std::istringstream iss(content);
        std::string line;
        std::string current_section;
        bool in_code_fence = false;

        while (std::getline(iss, line)) {
            if (line.rfind("```", 0) == 0) {
                in_code_fence = !in_code_fence;
            }

            int level = 0;
            std::string heading_title;
            if (!in_code_fence && parse_markdown_heading(line, level, heading_title)) {
                if (!current_section.empty()) {
                    sections.push_back(trim_copy(current_section));
                    current_section.clear();
                }
                if (meta.title == path.stem().string() && level == 0) {
                    meta.title = heading_title;
                }
                toc.push_back(DocumentTocEntry{heading_title, sections.size(), level});
            }

            if (!current_section.empty()) {
                current_section.push_back('\n');
            }
            current_section += line;
        }
        if (!current_section.empty() || sections.empty()) {
            sections.push_back(trim_copy(current_section));
        }
    } else {
        sections.push_back(std::move(content));
    }

    meta.page_count = sections.size();
    meta_ = std::move(meta);
    sections_ = std::move(sections);
    toc_ = std::move(toc);
    path_ = path;
    open_ = true;
    return Result<void>::ok();
}

void TextDocument::close() {
    open_ = false;
    path_.clear();
    meta_ = {};
    sections_.clear();
    toc_.clear();
}

bool TextDocument::is_open() const noexcept {
    return open_;
}

const std::filesystem::path& TextDocument::source_path() const noexcept {
    return path_;
}

Result<DocumentMetadata> TextDocument::metadata() const {
    if (!open_) {
        return Result<DocumentMetadata>::err(ErrorCode::InvalidArgument, "Document is not open");
    }
    return Result<DocumentMetadata>::ok(meta_);
}

std::size_t TextDocument::page_count() const noexcept {
    return sections_.size();
}

Result<std::vector<DocumentTocEntry>> TextDocument::table_of_contents() const {
    if (!open_) {
        return Result<std::vector<DocumentTocEntry>>::err(ErrorCode::InvalidArgument,
                                                          "Document is not open");
    }
    return Result<std::vector<DocumentTocEntry>>::ok(toc_);
}

Result<std::string> TextDocument::page_text(std::size_t page_index) const {
    if (!open_) {
        return Result<std::string>::err(ErrorCode::InvalidArgument, "Document is not open");
    }
    if (page_index >= sections_.size()) {
        return Result<std::string>::err(ErrorCode::NotFound, "Section index out of range");
    }
    return Result<std::string>::ok(sections_[page_index]);
}

Result<std::string> TextDocument::select_text(std::size_t page_index,
                                              std::size_t start_offset,
                                              std::size_t end_offset) const {
    auto txt = page_text(page_index);
    if (!txt) {
        return txt;
    }
    return utf8_slice(txt.value(), start_offset, end_offset);
}

Result<std::string> TextDocument::select_text_in_rect(std::size_t, const TextRect&) const {
    return Result<std::string>::err(ErrorCode::UnsupportedFormat,
                                    "Spatial rectangle selection is only supported for PDF");
}

Result<std::vector<TextBox>> TextDocument::page_text_boxes(std::size_t page_index) const {
    if (!open_) {
        return Result<std::vector<TextBox>>::err(ErrorCode::InvalidArgument,
                                                 "Document is not open");
    }
    if (page_index >= sections_.size()) {
        return Result<std::vector<TextBox>>::err(ErrorCode::NotFound, "Section index out of range");
    }
    return Result<std::vector<TextBox>>::ok({});
}

Result<media::DecodedImage> TextDocument::render_page(std::size_t, double) const {
    return Result<media::DecodedImage>::err(ErrorCode::UnsupportedFormat,
                                            "TXT/MD is a reflowable text format");
}

Result<std::vector<SearchMatch>> TextDocument::search(std::string_view query,
                                                      bool case_sensitive) const {
    if (!open_) {
        return Result<std::vector<SearchMatch>>::err(ErrorCode::InvalidArgument,
                                                     "Document is not open");
    }
    std::vector<SearchMatch> results;
    for (std::size_t i = 0; i < sections_.size(); ++i) {
        auto matches = find_text_matches(i, sections_[i], query, case_sensitive);
        results.insert(results.end(), std::make_move_iterator(matches.begin()),
                       std::make_move_iterator(matches.end()));
    }
    return Result<std::vector<SearchMatch>>::ok(std::move(results));
}

}  // namespace wakaru::document
