#include "wakaru/document/docx_document.hpp"

#include "wakaru/archive/libarchive_reader.hpp"
#include "wakaru/core/natural_sort.hpp"

#include <pugixml.hpp>

#include <cctype>
#include <string>

namespace wakaru::document {

namespace {

std::string_view local_name(std::string_view qname) noexcept {
    const std::size_t colon = qname.find(':');
    return colon == std::string_view::npos ? qname : qname.substr(colon + 1);
}

std::string trim_copy(std::string_view s) {
    std::size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    std::size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return std::string(s.substr(start, end - start));
}

int parse_heading_level(const pugi::xml_node& p_node) {
    for (const auto& child : p_node.children()) {
        if (local_name(child.name()) == "pPr") {
            for (const auto& prop : child.children()) {
                if (local_name(prop.name()) == "pStyle") {
                    const std::string val = to_lower_ascii(prop.attribute("w:val").as_string());
                    if (val.rfind("heading", 0) == 0 && val.size() > 7 &&
                        std::isdigit(static_cast<unsigned char>(val[7]))) {
                        return val[7] - '1';
                    }
                }
            }
        }
    }
    return -1;
}

void extract_paragraph(const pugi::xml_node& p_node,
                       std::string& para_text,
                       bool& has_page_break) {
    for (const auto& child : p_node.children()) {
        const std::string_view name = local_name(child.name());
        if (name == "r" || name == "hyperlink" || name == "ins") {
            for (const auto& rchild : child.children()) {
                const std::string_view rname = local_name(rchild.name());
                if (rname == "t") {
                    para_text += rchild.child_value();
                } else if (rname == "tab") {
                    para_text.push_back('\t');
                } else if (rname == "br") {
                    const std::string type = to_lower_ascii(rchild.attribute("w:type").as_string());
                    if (type == "page") {
                        has_page_break = true;
                    } else {
                        para_text.push_back('\n');
                    }
                } else if (rname == "r") {
                    // Nested run inside hyperlink
                    extract_paragraph(child, para_text, has_page_break);
                    break;
                }
            }
        }
    }
}

void extract_table(const pugi::xml_node& tbl_node, std::string& out) {
    for (const auto& row : tbl_node.children()) {
        if (local_name(row.name()) != "tr") continue;
        bool first_cell = true;
        for (const auto& cell : row.children()) {
            if (local_name(cell.name()) != "tc") continue;
            if (!first_cell) out += " | ";
            first_cell = false;
            std::string cell_text;
            bool dummy_break = false;
            for (const auto& p : cell.children()) {
                if (local_name(p.name()) == "p") {
                    if (!cell_text.empty()) cell_text += ' ';
                    extract_paragraph(p, cell_text, dummy_break);
                }
            }
            out += trim_copy(cell_text);
        }
        out.push_back('\n');
    }
}

}  // namespace

DocxDocument::DocxDocument(const archive::IArchiveFactory& archive_factory)
    : archive_factory_(archive_factory) {}

Result<void> DocxDocument::open(const std::filesystem::path& path) {
    close();

    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        return Result<void>::err(ErrorCode::NotFound, "DOCX file not found: " + path.string());
    }

    std::unique_ptr<archive::IArchive> arch;
    if (archive_factory_.supports(path)) {
        auto opened = archive_factory_.open(path);
        if (!opened) {
            return Result<void>::err(opened.error());
        }
        arch = std::move(opened.value());
    } else {
        auto zip_reader = std::make_unique<archive::LibArchiveReader>();
        auto opened = zip_reader->open(path);
        if (!opened) {
            return Result<void>::err(opened.error());
        }
        arch = std::move(zip_reader);
    }

    DocumentMetadata meta;
    meta.format = "docx";

    // Optional metadata from docProps/core.xml.
    if (auto core_bytes = arch->read_entry("docProps/core.xml"); core_bytes.is_ok()) {
        pugi::xml_document core_doc;
        if (core_doc.load_buffer(core_bytes.value().data(), core_bytes.value().size())) {
            for (const auto& child : core_doc.first_child().children()) {
                const std::string tag = to_lower_ascii(local_name(child.name()));
                if (tag == "title") {
                    meta.title = trim_copy(child.child_value());
                } else if (tag == "creator") {
                    meta.author = trim_copy(child.child_value());
                }
            }
        }
    }
    if (meta.title.empty()) {
        meta.title = path.stem().string();
    }

    // Required main body: word/document.xml.
    auto doc_bytes = arch->read_entry("word/document.xml");
    if (!doc_bytes) {
        return Result<void>::err(ErrorCode::CorruptedData, "DOCX missing word/document.xml");
    }

    pugi::xml_document xml_doc;
    if (!xml_doc.load_buffer(doc_bytes.value().data(), doc_bytes.value().size())) {
        return Result<void>::err(ErrorCode::CorruptedData, "Failed to parse word/document.xml");
    }

    pugi::xml_node body;
    for (const auto& child : xml_doc.first_child().children()) {
        if (local_name(child.name()) == "body") {
            body = child;
            break;
        }
    }
    if (!body) {
        return Result<void>::err(ErrorCode::CorruptedData, "DOCX word/document.xml has no body");
    }

    std::vector<std::string> pages;
    std::vector<DocumentTocEntry> toc;
    std::string current_page;

    for (const auto& node : body.children()) {
        const std::string_view name = local_name(node.name());
        if (name == "p") {
            std::string para_text;
            bool page_break = false;
            extract_paragraph(node, para_text, page_break);

            const int heading_lvl = parse_heading_level(node);
            const std::string trimmed = trim_copy(para_text);
            if (heading_lvl >= 0 && !trimmed.empty()) {
                toc.push_back(DocumentTocEntry{trimmed, pages.size(), heading_lvl});
            }

            if (!para_text.empty()) {
                if (!current_page.empty()) {
                    current_page.push_back('\n');
                }
                current_page += para_text;
            }

            if (page_break) {
                pages.push_back(trim_copy(current_page));
                current_page.clear();
            }
        } else if (name == "tbl") {
            if (!current_page.empty()) {
                current_page.push_back('\n');
            }
            extract_table(node, current_page);
        }
    }

    if (!current_page.empty() || pages.empty()) {
        pages.push_back(trim_copy(current_page));
    }

    meta.page_count = pages.size();
    meta_ = std::move(meta);
    pages_ = std::move(pages);
    toc_ = std::move(toc);
    path_ = path;
    open_ = true;
    return Result<void>::ok();
}

void DocxDocument::close() {
    open_ = false;
    path_.clear();
    meta_ = {};
    pages_.clear();
    toc_.clear();
}

bool DocxDocument::is_open() const noexcept {
    return open_;
}

const std::filesystem::path& DocxDocument::source_path() const noexcept {
    return path_;
}

Result<DocumentMetadata> DocxDocument::metadata() const {
    if (!open_) {
        return Result<DocumentMetadata>::err(ErrorCode::InvalidArgument, "DOCX is not open");
    }
    return Result<DocumentMetadata>::ok(meta_);
}

std::size_t DocxDocument::page_count() const noexcept {
    return pages_.size();
}

Result<std::vector<DocumentTocEntry>> DocxDocument::table_of_contents() const {
    if (!open_) {
        return Result<std::vector<DocumentTocEntry>>::err(ErrorCode::InvalidArgument,
                                                          "DOCX is not open");
    }
    return Result<std::vector<DocumentTocEntry>>::ok(toc_);
}

Result<std::string> DocxDocument::page_text(std::size_t page_index) const {
    if (!open_) {
        return Result<std::string>::err(ErrorCode::InvalidArgument, "DOCX is not open");
    }
    if (page_index >= pages_.size()) {
        return Result<std::string>::err(ErrorCode::NotFound, "DOCX page index out of range");
    }
    return Result<std::string>::ok(pages_[page_index]);
}

Result<std::string> DocxDocument::select_text(std::size_t page_index,
                                              std::size_t start_offset,
                                              std::size_t end_offset) const {
    auto txt = page_text(page_index);
    if (!txt) {
        return txt;
    }
    return utf8_slice(txt.value(), start_offset, end_offset);
}

Result<std::string> DocxDocument::select_text_in_rect(std::size_t, const TextRect&) const {
    return Result<std::string>::err(ErrorCode::UnsupportedFormat,
                                    "Spatial rectangle selection is only supported for PDF");
}

Result<std::vector<TextBox>> DocxDocument::page_text_boxes(std::size_t page_index) const {
    if (!open_) {
        return Result<std::vector<TextBox>>::err(ErrorCode::InvalidArgument, "DOCX is not open");
    }
    if (page_index >= pages_.size()) {
        return Result<std::vector<TextBox>>::err(ErrorCode::NotFound,
                                                 "DOCX page index out of range");
    }
    return Result<std::vector<TextBox>>::ok({});
}

Result<media::DecodedImage> DocxDocument::render_page(std::size_t, double) const {
    return Result<media::DecodedImage>::err(ErrorCode::UnsupportedFormat,
                                            "DOCX is a reflowable text format");
}

Result<std::vector<SearchMatch>> DocxDocument::search(std::string_view query,
                                                      bool case_sensitive) const {
    if (!open_) {
        return Result<std::vector<SearchMatch>>::err(ErrorCode::InvalidArgument,
                                                     "DOCX is not open");
    }
    std::vector<SearchMatch> results;
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        auto matches = find_text_matches(i, pages_[i], query, case_sensitive);
        results.insert(results.end(), std::make_move_iterator(matches.begin()),
                       std::make_move_iterator(matches.end()));
    }
    return Result<std::vector<SearchMatch>>::ok(std::move(results));
}

}  // namespace wakaru::document
