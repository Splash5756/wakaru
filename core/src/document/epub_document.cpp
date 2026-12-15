#include "wakaru/document/epub_document.hpp"

#include "wakaru/archive/archive_interface.hpp"
#include "wakaru/archive/libarchive_reader.hpp"
#include "wakaru/core/natural_sort.hpp"

#include <pugixml.hpp>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_map>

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

bool is_block_tag(std::string_view tag_lower) noexcept {
    return tag_lower == "p" || tag_lower == "div" || tag_lower == "br" || tag_lower == "li" ||
           tag_lower == "h1" || tag_lower == "h2" || tag_lower == "h3" || tag_lower == "h4" ||
           tag_lower == "h5" || tag_lower == "h6" || tag_lower == "blockquote" ||
           tag_lower == "tr" || tag_lower == "section" || tag_lower == "article";
}

void extract_xhtml_text_node(const pugi::xml_node& node, std::string& out) {
    if (node.type() == pugi::node_pcdata || node.type() == pugi::node_cdata) {
        const std::string_view text = node.value();
        bool prev_space = !out.empty() && (out.back() == ' ' || out.back() == '\n');
        for (char c : text) {
            if (std::isspace(static_cast<unsigned char>(c))) {
                if (!prev_space && !out.empty()) {
                    out.push_back(' ');
                    prev_space = true;
                }
            } else {
                out.push_back(c);
                prev_space = false;
            }
        }
        return;
    }

    if (node.type() != pugi::node_element) {
        for (const auto& child : node.children()) {
            extract_xhtml_text_node(child, out);
        }
        return;
    }

    const std::string tag = to_lower_ascii(local_name(node.name()));
    if (tag == "script" || tag == "style" || tag == "head" || tag == "title") {
        return;
    }

    if (tag == "br") {
        if (!out.empty() && out.back() != '\n') {
            out.push_back('\n');
        }
        return;
    }

    const bool block = is_block_tag(tag);
    if (block && !out.empty() && out.back() != '\n') {
        out.push_back('\n');
    }

    for (const auto& child : node.children()) {
        extract_xhtml_text_node(child, out);
    }

    if (block && !out.empty() && out.back() != '\n') {
        out.push_back('\n');
    }
}

std::string extract_xhtml_title(const pugi::xml_document& xdoc) {
    for (const auto& node : xdoc.children()) {
        if (to_lower_ascii(local_name(node.name())) == "html") {
            for (const auto& sec : node.children()) {
                const std::string name = to_lower_ascii(local_name(sec.name()));
                if (name == "head") {
                    for (const auto& h : sec.children()) {
                        if (to_lower_ascii(local_name(h.name())) == "title") {
                            std::string t = trim_copy(h.child_value());
                            if (!t.empty()) return t;
                        }
                    }
                } else if (name == "body") {
                    for (const auto& b : sec.children()) {
                        const std::string bn = to_lower_ascii(local_name(b.name()));
                        if (bn == "h1" || bn == "h2") {
                            std::string t = trim_copy(b.text().as_string());
                            if (!t.empty()) return t;
                        }
                    }
                }
            }
        }
    }
    return {};
}

std::string resolve_relative_zip_path(std::string_view base_dir, std::string_view href) {
    // Strip fragment (#id).
    const std::size_t hash = href.find('#');
    const std::string_view clean_href =
        (hash == std::string_view::npos) ? href : href.substr(0, hash);

    std::string combined;
    if (base_dir.empty()) {
        combined = std::string(clean_href);
    } else {
        combined = std::string(base_dir) + "/" + std::string(clean_href);
    }

    auto norm = archive::normalize_archive_entry_path(combined);
    return norm.is_ok() ? norm.value() : combined;
}

}  // namespace

EpubDocument::EpubDocument(const archive::IArchiveFactory& archive_factory)
    : archive_factory_(archive_factory) {}

Result<void> EpubDocument::open(const std::filesystem::path& path) {
    close();

    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        return Result<void>::err(ErrorCode::NotFound, "EPUB file not found: " + path.string());
    }

    // EPUB is a ZIP container; open via LibArchiveReader directly if factory doesn't register .epub.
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

    // 1. Parse META-INF/container.xml to locate OPF package path.
    auto container_bytes = arch->read_entry("META-INF/container.xml");
    if (!container_bytes) {
        return Result<void>::err(ErrorCode::CorruptedData,
                                 "EPUB missing META-INF/container.xml");
    }

    pugi::xml_document container_doc;
    if (!container_doc.load_buffer(container_bytes.value().data(),
                                   container_bytes.value().size())) {
        return Result<void>::err(ErrorCode::CorruptedData,
                                 "Failed to parse EPUB container.xml");
    }

    std::string opf_path;
    for (const auto& root : container_doc.children()) {
        for (const auto& child : root.children()) {
            if (to_lower_ascii(local_name(child.name())) == "rootfiles") {
                for (const auto& rf : child.children()) {
                    if (to_lower_ascii(local_name(rf.name())) == "rootfile") {
                        opf_path = rf.attribute("full-path").as_string();
                        if (!opf_path.empty()) break;
                    }
                }
            }
        }
    }
    if (opf_path.empty()) {
        return Result<void>::err(ErrorCode::CorruptedData,
                                 "EPUB container.xml has no rootfile full-path");
    }

    // 2. Parse OPF package (metadata, manifest, spine).
    auto opf_bytes = arch->read_entry(opf_path);
    if (!opf_bytes) {
        return Result<void>::err(ErrorCode::CorruptedData,
                                 "EPUB OPF package not found: " + opf_path);
    }

    pugi::xml_document opf_doc;
    if (!opf_doc.load_buffer(opf_bytes.value().data(), opf_bytes.value().size())) {
        return Result<void>::err(ErrorCode::CorruptedData, "Failed to parse EPUB OPF package");
    }

    const std::string opf_dir = std::filesystem::path(opf_path).parent_path().generic_string();

    DocumentMetadata meta;
    meta.format = "epub";
    std::unordered_map<std::string, std::string> manifest_href;
    std::vector<std::string> spine_ids;

    const pugi::xml_node pkg = opf_doc.first_child();
    for (const auto& section : pkg.children()) {
        const std::string sec_name = to_lower_ascii(local_name(section.name()));
        if (sec_name == "metadata") {
            for (const auto& item : section.children()) {
                const std::string tag = to_lower_ascii(local_name(item.name()));
                if (tag == "title" && meta.title.empty()) {
                    meta.title = trim_copy(item.child_value());
                } else if (tag == "creator" && meta.author.empty()) {
                    meta.author = trim_copy(item.child_value());
                } else if (tag == "language" && meta.language.empty()) {
                    meta.language = trim_copy(item.child_value());
                }
            }
        } else if (sec_name == "manifest") {
            for (const auto& item : section.children()) {
                if (to_lower_ascii(local_name(item.name())) == "item") {
                    const std::string id = item.attribute("id").as_string();
                    const std::string href = item.attribute("href").as_string();
                    if (!id.empty() && !href.empty()) {
                        manifest_href[id] = resolve_relative_zip_path(opf_dir, href);
                    }
                }
            }
        } else if (sec_name == "spine") {
            for (const auto& itemref : section.children()) {
                if (to_lower_ascii(local_name(itemref.name())) == "itemref") {
                    const std::string idref = itemref.attribute("idref").as_string();
                    if (!idref.empty()) {
                        spine_ids.push_back(idref);
                    }
                }
            }
        }
    }

    if (meta.title.empty()) {
        meta.title = path.stem().string();
    }

    // 3. Extract text from each spine chapter in reading order.
    std::vector<std::string> sections;
    std::vector<DocumentTocEntry> toc;
    for (const auto& idref : spine_ids) {
        const auto it = manifest_href.find(idref);
        if (it == manifest_href.end()) {
            continue;
        }
        auto xhtml_bytes = arch->read_entry(it->second);
        if (!xhtml_bytes) {
            continue;
        }

        pugi::xml_document xdoc;
        if (!xdoc.load_buffer(xhtml_bytes.value().data(), xhtml_bytes.value().size())) {
            continue;
        }

        std::string extracted;
        extract_xhtml_text_node(xdoc, extracted);
        extracted = trim_copy(extracted);

        std::string title = extract_xhtml_title(xdoc);
        if (title.empty()) {
            title = "Chapter " + std::to_string(sections.size() + 1);
        }

        toc.push_back(DocumentTocEntry{std::move(title), sections.size(), 0});
        sections.push_back(std::move(extracted));
    }

    if (sections.empty()) {
        return Result<void>::err(ErrorCode::CorruptedData,
                                 "EPUB contains no readable spine chapters");
    }

    meta.page_count = sections.size();
    meta_ = std::move(meta);
    sections_ = std::move(sections);
    toc_ = std::move(toc);
    path_ = path;
    open_ = true;
    return Result<void>::ok();
}

void EpubDocument::close() {
    open_ = false;
    path_.clear();
    meta_ = {};
    sections_.clear();
    toc_.clear();
}

bool EpubDocument::is_open() const noexcept {
    return open_;
}

const std::filesystem::path& EpubDocument::source_path() const noexcept {
    return path_;
}

Result<DocumentMetadata> EpubDocument::metadata() const {
    if (!open_) {
        return Result<DocumentMetadata>::err(ErrorCode::InvalidArgument, "EPUB is not open");
    }
    return Result<DocumentMetadata>::ok(meta_);
}

std::size_t EpubDocument::page_count() const noexcept {
    return sections_.size();
}

Result<std::vector<DocumentTocEntry>> EpubDocument::table_of_contents() const {
    if (!open_) {
        return Result<std::vector<DocumentTocEntry>>::err(ErrorCode::InvalidArgument,
                                                          "EPUB is not open");
    }
    return Result<std::vector<DocumentTocEntry>>::ok(toc_);
}

Result<std::string> EpubDocument::page_text(std::size_t page_index) const {
    if (!open_) {
        return Result<std::string>::err(ErrorCode::InvalidArgument, "EPUB is not open");
    }
    if (page_index >= sections_.size()) {
        return Result<std::string>::err(ErrorCode::NotFound, "EPUB section index out of range");
    }
    return Result<std::string>::ok(sections_[page_index]);
}

Result<std::string> EpubDocument::select_text(std::size_t page_index,
                                              std::size_t start_offset,
                                              std::size_t end_offset) const {
    auto txt = page_text(page_index);
    if (!txt) {
        return txt;
    }
    return utf8_slice(txt.value(), start_offset, end_offset);
}

Result<std::string> EpubDocument::select_text_in_rect(std::size_t, const TextRect&) const {
    return Result<std::string>::err(ErrorCode::UnsupportedFormat,
                                    "Spatial rectangle selection is only supported for PDF");
}

Result<std::vector<TextBox>> EpubDocument::page_text_boxes(std::size_t page_index) const {
    if (!open_) {
        return Result<std::vector<TextBox>>::err(ErrorCode::InvalidArgument, "EPUB is not open");
    }
    if (page_index >= sections_.size()) {
        return Result<std::vector<TextBox>>::err(ErrorCode::NotFound,
                                                 "EPUB section index out of range");
    }
    return Result<std::vector<TextBox>>::ok({});
}

Result<media::DecodedImage> EpubDocument::render_page(std::size_t, double) const {
    return Result<media::DecodedImage>::err(ErrorCode::UnsupportedFormat,
                                            "EPUB is a reflowable text format");
}

Result<std::vector<SearchMatch>> EpubDocument::search(std::string_view query,
                                                      bool case_sensitive) const {
    if (!open_) {
        return Result<std::vector<SearchMatch>>::err(ErrorCode::InvalidArgument,
                                                     "EPUB is not open");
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
