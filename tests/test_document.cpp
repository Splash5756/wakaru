#include <catch2/catch_test_macros.hpp>

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/document/document_factory.hpp"

#include <archive.h>
#include <archive_entry.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace wakaru;
using namespace wakaru::archive;
using namespace wakaru::document;

namespace {

void create_zip(const std::filesystem::path& output_path,
                const std::vector<std::pair<std::string, std::string>>& files) {
    if (output_path.has_parent_path()) {
        std::filesystem::create_directories(output_path.parent_path());
    }
    struct archive* a = archive_write_new();
    REQUIRE(a != nullptr);
    REQUIRE(archive_write_set_format_zip(a) == ARCHIVE_OK);
    REQUIRE(archive_write_open_filename(a, output_path.string().c_str()) == ARCHIVE_OK);

    for (const auto& [name, content] : files) {
        struct archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, name.c_str());
        archive_entry_set_size(entry, static_cast<la_int64_t>(content.size()));
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        REQUIRE(archive_write_header(a, entry) == ARCHIVE_OK);
        if (!content.empty()) {
            REQUIRE(archive_write_data(a, content.data(), content.size()) ==
                    static_cast<la_ssize_t>(content.size()));
        }
        archive_entry_free(entry);
    }

    REQUIRE(archive_write_close(a) == ARCHIVE_OK);
    REQUIRE(archive_write_free(a) == ARCHIVE_OK);
}

// Writes a valid minimal 2-page PDF 1.4 file with exact xref offsets.
void create_synthetic_pdf(const std::filesystem::path& output_path) {
    if (output_path.has_parent_path()) {
        std::filesystem::create_directories(output_path.parent_path());
    }

    const std::string stream1 = "BT /F1 18 Tf 72 720 Td (Hello Wakaru Reader) Tj ET";
    const std::string stream2 = "BT /F1 18 Tf 72 720 Td (Second Page Searchable Wakaru) Tj ET";

    std::vector<std::string> objects;
    objects.push_back("1 0 obj\n<< /Type /Catalog /Pages 2 0 R >>\nendobj\n");
    objects.push_back("2 0 obj\n<< /Type /Pages /Kids [3 0 R 4 0 R] /Count 2 >>\nendobj\n");
    objects.push_back(
        "3 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] "
        "/Resources << /Font << /F1 7 0 R >> >> /Contents 5 0 R >>\nendobj\n");
    objects.push_back(
        "4 0 obj\n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] "
        "/Resources << /Font << /F1 7 0 R >> >> /Contents 6 0 R >>\nendobj\n");
    objects.push_back("5 0 obj\n<< /Length " + std::to_string(stream1.size()) +
                      " >>\nstream\n" + stream1 + "\nendstream\nendobj\n");
    objects.push_back("6 0 obj\n<< /Length " + std::to_string(stream2.size()) +
                      " >>\nstream\n" + stream2 + "\nendstream\nendobj\n");
    objects.push_back(
        "7 0 obj\n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>\nendobj\n");
    objects.push_back(
        "8 0 obj\n<< /Title (Wakaru Guide) /Author (Wakaru Team) >>\nendobj\n");

    std::string pdf = "%PDF-1.4\n";
    std::vector<std::size_t> offsets;
    offsets.push_back(0);  // object 0
    for (const auto& obj : objects) {
        offsets.push_back(pdf.size());
        pdf += obj;
    }

    const std::size_t xref_offset = pdf.size();
    pdf += "xref\n0 " + std::to_string(offsets.size()) + "\n";
    pdf += "0000000000 65535 f \n";
    for (std::size_t i = 1; i < offsets.size(); ++i) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%010zu 00000 n \n", offsets[i]);
        pdf += buf;
    }

    pdf += "trailer\n<< /Size " + std::to_string(offsets.size()) +
           " /Root 1 0 R /Info 8 0 R >>\nstartxref\n" + std::to_string(xref_offset) +
           "\n%%EOF\n";

    std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
    out.write(pdf.data(), static_cast<std::streamsize>(pdf.size()));
}

}  // namespace

TEST_CASE("PdfDocument extracts text, bounding boxes, rect selection, renders RGBA, and searches",
          "[document][pdf]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_doc_pdf";
    std::filesystem::remove_all(temp_dir);
    const auto pdf_path = temp_dir / "guide.pdf";
    create_synthetic_pdf(pdf_path);

    std::shared_ptr<const IArchiveFactory> arch_factory = ArchiveFactory::create_default();
    const auto doc_factory = DocumentFactory::create_default(arch_factory);
    REQUIRE(doc_factory->supports(pdf_path));

    auto opened = doc_factory->open(pdf_path);
    REQUIRE(opened.is_ok());
    auto& doc = *opened.value();
    REQUIRE(doc.is_open());
    REQUIRE(doc.page_count() == 2);

    auto meta = doc.metadata();
    REQUIRE(meta.is_ok());
    REQUIRE(meta.value().title == "Wakaru Guide");
    REQUIRE(meta.value().author == "Wakaru Team");
    REQUIRE(meta.value().format == "pdf");

    auto p0_text = doc.page_text(0);
    REQUIRE(p0_text.is_ok());
    REQUIRE(p0_text.value().find("Hello Wakaru Reader") != std::string::npos);

    auto boxes = doc.page_text_boxes(0);
    REQUIRE(boxes.is_ok());
    REQUIRE_FALSE(boxes.value().empty());

    // Spatial rect selection around first text box.
    const auto& first_box = boxes.value().front();
    TextRect expanded{first_box.bounds.x - 2.0, first_box.bounds.y - 2.0,
                      first_box.bounds.width + 4.0, first_box.bounds.height + 4.0};
    auto rect_sel = doc.select_text_in_rect(0, expanded);
    REQUIRE(rect_sel.is_ok());
    REQUIRE(rect_sel.value().find(first_box.text) != std::string::npos);

    // Search across both pages finds 2 matches with bounding boxes.
    auto matches = doc.search("wakaru", false);
    REQUIRE(matches.is_ok());
    REQUIRE(matches.value().size() == 2);
    REQUIRE(matches.value()[0].page_index == 0);
    REQUIRE(matches.value()[0].bounds.has_value());
    REQUIRE(matches.value()[1].page_index == 1);
    REQUIRE(matches.value()[1].bounds.has_value());

    // Render page 0 to RGBA8888 image.
    auto rendered = doc.render_page(0, 72.0);
    REQUIRE(rendered.is_ok());
    REQUIRE(rendered.value().width > 0);
    REQUIRE(rendered.value().height > 0);
    REQUIRE(rendered.value().rgba_pixels.size() ==
            static_cast<std::size_t>(rendered.value().stride) * rendered.value().height);

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("EpubDocument parses spine chapters, metadata, UTF-8 selection, and search",
          "[document][epub]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_doc_epub";
    std::filesystem::remove_all(temp_dir);
    const auto epub_path = temp_dir / "novel.epub";

    create_zip(epub_path, {
        {"mimetype", "application/epub+zip"},
        {"META-INF/container.xml", R"XML(<?xml version="1.0"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
  <rootfiles>
    <rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>
  </rootfiles>
</container>)XML"},
        {"OEBPS/content.opf", R"XML(<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0">
  <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
    <dc:title>Kayıp Kütüphane</dc:title>
    <dc:creator>Selim Yazar</dc:creator>
    <dc:language>tr</dc:language>
  </metadata>
  <manifest>
    <item id="ch1" href="text/ch1.xhtml" media-type="application/xhtml+xml"/>
    <item id="ch2" href="text/ch2.xhtml" media-type="application/xhtml+xml"/>
  </manifest>
  <spine>
    <itemref idref="ch1"/>
    <itemref idref="ch2"/>
  </spine>
</package>)XML"},
        {"OEBPS/text/ch1.xhtml", R"XML(<html xmlns="http://www.w3.org/1999/xhtml">
<head><title>Bölüm 1: Başlangıç</title><style>body{color:black;}</style></head>
<body><h1>Bölüm 1: Başlangıç</h1><p>Günaydın dünya! Wakaru çeviri testi.</p></body>
</html>)XML"},
        {"OEBPS/text/ch2.xhtml", R"XML(<html xmlns="http://www.w3.org/1999/xhtml">
<head><title>Bölüm 2: Yolculuk</title></head>
<body><p>İkinci bölümde 日本語 metin ve WAKARU yer alır.</p></body>
</html>)XML"},
    });

    std::shared_ptr<const IArchiveFactory> arch_factory = ArchiveFactory::create_default();
    const auto doc_factory = DocumentFactory::create_default(arch_factory);
    auto opened = doc_factory->open(epub_path);
    REQUIRE(opened.is_ok());
    auto& doc = *opened.value();

    REQUIRE(doc.page_count() == 2);
    auto meta = doc.metadata();
    REQUIRE(meta.is_ok());
    REQUIRE(meta.value().title == "Kayıp Kütüphane");
    REQUIRE(meta.value().author == "Selim Yazar");
    REQUIRE(meta.value().language == "tr");

    auto toc = doc.table_of_contents();
    REQUIRE(toc.is_ok());
    REQUIRE(toc.value().size() == 2);
    REQUIRE(toc.value()[0].title == "Bölüm 1: Başlangıç");

    // Ensure <style> contents were stripped and Turkish UTF-8 characters preserved.
    auto p0 = doc.page_text(0);
    REQUIRE(p0.is_ok());
    REQUIRE(p0.value().find("color:black") == std::string::npos);
    REQUIRE(p0.value().find("Günaydın") != std::string::npos);

    // UTF-8 safe selection on page 1 containing Japanese characters.
    auto p1 = doc.page_text(1);
    REQUIRE(p1.is_ok());
    auto sel = doc.select_text(1, 0, 6);
    REQUIRE(sel.is_ok());
    REQUIRE(sel.value() == "İkinci");

    auto hits = doc.search("wakaru", false);
    REQUIRE(hits.is_ok());
    REQUIRE(hits.value().size() == 2);

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("DocxDocument parses headings, tables, page breaks, selection, and search",
          "[document][docx]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_doc_docx";
    std::filesystem::remove_all(temp_dir);
    const auto docx_path = temp_dir / "report.docx";

    create_zip(docx_path, {
        {"docProps/core.xml", R"XML(<?xml version="1.0" encoding="UTF-8"?>
<cp:coreProperties xmlns:cp="http://schemas.openxmlformats.org/package/2006/metadata/core-properties"
                   xmlns:dc="http://purl.org/dc/elements/1.1/">
  <dc:title>Architecture Notes</dc:title>
  <dc:creator>Alice</dc:creator>
</cp:coreProperties>)XML"},
        {"word/document.xml", R"XML(<?xml version="1.0" encoding="UTF-8"?>
<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main">
  <w:body>
    <w:p>
      <w:pPr><w:pStyle w:val="Heading1"/></w:pPr>
      <w:r><w:t>Overview</w:t></w:r>
    </w:p>
    <w:p>
      <w:r><w:t>Modular C++20 core design.</w:t></w:r>
      <w:r><w:br w:type="page"/></w:r>
    </w:p>
    <w:p>
      <w:pPr><w:pStyle w:val="Heading2"/></w:pPr>
      <w:r><w:t>Benchmarks</w:t></w:r>
    </w:p>
    <w:tbl>
      <w:tr>
        <w:tc><w:p><w:r><w:t>Module</w:t></w:r></w:p></w:tc>
        <w:tc><w:p><w:r><w:t>Status</w:t></w:r></w:p></w:tc>
      </w:tr>
    </w:tbl>
  </w:body>
</w:document>)XML"},
    });

    std::shared_ptr<const IArchiveFactory> arch_factory = ArchiveFactory::create_default();
    const auto doc_factory = DocumentFactory::create_default(arch_factory);
    auto opened = doc_factory->open(docx_path);
    REQUIRE(opened.is_ok());
    auto& doc = *opened.value();

    REQUIRE(doc.page_count() == 2);
    REQUIRE(doc.metadata().value().title == "Architecture Notes");
    REQUIRE(doc.metadata().value().author == "Alice");

    auto toc = doc.table_of_contents();
    REQUIRE(toc.is_ok());
    REQUIRE(toc.value().size() == 2);
    REQUIRE(toc.value()[0].title == "Overview");
    REQUIRE(toc.value()[0].page_index == 0);
    REQUIRE(toc.value()[1].title == "Benchmarks");
    REQUIRE(toc.value()[1].page_index == 1);

    REQUIRE(doc.page_text(1).value().find("Module | Status") != std::string::npos);

    auto sel = doc.select_text(0, 0, 8);
    REQUIRE(sel.is_ok());
    REQUIRE(sel.value() == "Overview");

    auto hits = doc.search("modular", false);
    REQUIRE(hits.is_ok());
    REQUIRE(hits.value().size() == 1);
    REQUIRE(hits.value()[0].page_index == 0);

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("TextDocument supports TXT and Markdown with heading TOC, UTF-8 selection, and search",
          "[document][text]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_doc_text";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    std::shared_ptr<const IArchiveFactory> arch_factory = ArchiveFactory::create_default();
    const auto doc_factory = DocumentFactory::create_default(arch_factory);

    // Markdown with headings and fenced code block.
    const auto md_path = temp_dir / "notes.md";
    {
        std::ofstream out(md_path, std::ios::binary);
        out << "# Wakaru Spec\r\n"
            << "Intro paragraph.\r\n"
            << "```bash\r\n"
            << "# Not a heading inside code\r\n"
            << "```\r\n"
            << "## Second Section\r\n"
            << "Search target: translation engine.\r\n";
    }

    auto md_res = doc_factory->open(md_path);
    REQUIRE(md_res.is_ok());
    auto& md = *md_res.value();
    REQUIRE(md.page_count() == 2);
    REQUIRE(md.metadata().value().title == "Wakaru Spec");

    auto toc = md.table_of_contents();
    REQUIRE(toc.is_ok());
    REQUIRE(toc.value().size() == 2);
    REQUIRE(toc.value()[0].title == "Wakaru Spec");
    REQUIRE(toc.value()[1].title == "Second Section");

    auto md_hits = md.search("TRANSLATION", false);
    REQUIRE(md_hits.is_ok());
    REQUIRE(md_hits.value().size() == 1);
    REQUIRE(md_hits.value()[0].page_index == 1);

    // Plain UTF-8 TXT with BOM.
    const auto txt_path = temp_dir / "plain.txt";
    {
        std::ofstream out(txt_path, std::ios::binary);
        out << "\xEF\xBB\xBF" << "日本語のテスト\nSecond line.";
    }
    auto txt_res = doc_factory->open(txt_path);
    REQUIRE(txt_res.is_ok());
    auto sel = txt_res.value()->select_text(0, 0, 3);
    REQUIRE(sel.is_ok());
    REQUIRE(sel.value() == "日本語");

    std::filesystem::remove_all(temp_dir);
}
