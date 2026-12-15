#include <catch2/catch_test_macros.hpp>

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/archive/directory_archive_reader.hpp"
#include "wakaru/archive/libarchive_reader.hpp"

#include <archive.h>
#include <archive_entry.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

using namespace wakaru;
using namespace wakaru::archive;

namespace {

enum class TestArchiveFormat {
    Zip,
    Tar,
    SevenZip,
};

void create_test_archive(const std::filesystem::path& output_path,
                         TestArchiveFormat format,
                         const std::vector<std::pair<std::string, std::string>>& files) {
    struct archive* a = archive_write_new();
    REQUIRE(a != nullptr);

    switch (format) {
        case TestArchiveFormat::Zip:
            REQUIRE(archive_write_set_format_zip(a) == ARCHIVE_OK);
            break;
        case TestArchiveFormat::Tar:
            REQUIRE(archive_write_set_format_pax_restricted(a) == ARCHIVE_OK);
            break;
        case TestArchiveFormat::SevenZip:
            REQUIRE(archive_write_set_format_7zip(a) == ARCHIVE_OK);
            break;
    }

    REQUIRE(archive_write_open_filename(a, output_path.string().c_str()) == ARCHIVE_OK);

    for (const auto& [name, content] : files) {
        struct archive_entry* entry = archive_entry_new();
        REQUIRE(entry != nullptr);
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

std::string bytes_to_string(const std::vector<std::uint8_t>& bytes) {
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

}  // namespace

TEST_CASE("Path normalization prevents directory traversal and ignores junk", "[archive][path]") {
    auto ok = normalize_archive_entry_path(R"(.\Chapter 1\page_01.jpg)");
    REQUIRE(ok.is_ok());
    REQUIRE(ok.value() == "Chapter 1/page_01.jpg");

    auto traversal = normalize_archive_entry_path("../../etc/passwd");
    REQUIRE(traversal.is_err());
    REQUIRE(traversal.error().code == ErrorCode::InvalidArgument);

    REQUIRE(is_ignored_archive_path("__MACOSX/page1.jpg"));
    REQUIRE(is_ignored_archive_path("ch1/.DS_Store"));
    REQUIRE(is_ignored_archive_path("Thumbs.db"));
    REQUIRE_FALSE(is_ignored_archive_path("ch1/page1.jpg"));
}

TEST_CASE("LibArchiveReader reads CBZ (zip), CBT (tar), and CB7 (7z) with natural sort",
          "[archive][libarchive]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_archives";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const std::vector<std::pair<std::string, std::string>> sample_files = {
        {"page_10.jpg", "IMG_10"},
        {"page_2.jpg", "IMG_2"},
        {"page_1.png", "IMG_1"},
        {"notes.txt", "README"},
        {"__MACOSX/._page_1.png", "JUNK"},
    };

    const auto factory = ArchiveFactory::create_default();

    const std::vector<std::pair<std::string, TestArchiveFormat>> cases = {
        {"manga.cbz", TestArchiveFormat::Zip},
        {"manga.cbt", TestArchiveFormat::Tar},
        {"manga.cb7", TestArchiveFormat::SevenZip},
    };

    for (const auto& [filename, fmt] : cases) {
        const auto archive_path = temp_dir / filename;
        create_test_archive(archive_path, fmt, sample_files);
        REQUIRE(factory->supports(archive_path));

        auto opened = factory->open(archive_path);
        REQUIRE(opened.is_ok());
        auto& reader = *opened.value();
        REQUIRE(reader.is_open());

        auto all_entries = reader.list_entries();
        REQUIRE(all_entries.is_ok());
        REQUIRE(all_entries.value().size() == 4);  // __MACOSX ignored

        auto images = reader.list_image_entries();
        REQUIRE(images.is_ok());
        REQUIRE(images.value().size() == 3);
        REQUIRE(images.value()[0].path == "page_1.png");
        REQUIRE(images.value()[1].path == "page_2.jpg");
        REQUIRE(images.value()[2].path == "page_10.jpg");

        auto img2 = reader.read_entry("page_2.jpg");
        REQUIRE(img2.is_ok());
        REQUIRE(bytes_to_string(img2.value()) == "IMG_2");

        auto img1 = reader.read_entry_by_index(images.value()[0].index);
        REQUIRE(img1.is_ok());
        REQUIRE(bytes_to_string(img1.value()) == "IMG_1");

        REQUIRE(reader.read_entry("../escape.jpg").is_err());
        REQUIRE(reader.read_entry("nonexistent.jpg").error().code == ErrorCode::NotFound);
    }

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("DirectoryArchiveReader reads nested image folders in natural order",
          "[archive][directory]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_dir_archive";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir / "ch2");
    std::filesystem::create_directories(temp_dir / "ch10");

    auto write_file = [](const std::filesystem::path& p, const std::string& content) {
        std::ofstream out(p, std::ios::binary);
        out << content;
    };

    write_file(temp_dir / "ch10" / "1.webp", "CH10_P1");
    write_file(temp_dir / "ch2" / "10.jpg", "CH2_P10");
    write_file(temp_dir / "ch2" / "2.avif", "CH2_P2");
    write_file(temp_dir / "ch2" / ".hidden.jpg", "HIDDEN");

    const auto factory = ArchiveFactory::create_default();
    REQUIRE(factory->supports(temp_dir));

    auto opened = factory->open(temp_dir);
    REQUIRE(opened.is_ok());
    auto images = opened.value()->list_image_entries();
    REQUIRE(images.is_ok());
    REQUIRE(images.value().size() == 3);
    REQUIRE(images.value()[0].path == "ch2/2.avif");
    REQUIRE(images.value()[1].path == "ch2/10.jpg");
    REQUIRE(images.value()[2].path == "ch10/1.webp");

    auto payload = opened.value()->read_entry("ch2/2.avif");
    REQUIRE(payload.is_ok());
    REQUIRE(bytes_to_string(payload.value()) == "CH2_P2");

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("ArchiveFactory handles missing, unsupported, and corrupted files cleanly",
          "[archive][factory]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_bad_archives";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const auto factory = ArchiveFactory::create_default();

    REQUIRE(factory->open(temp_dir / "missing.cbz").error().code == ErrorCode::NotFound);

    const auto txt_path = temp_dir / "book.txt";
    {
        std::ofstream out(txt_path);
        out << "plain text";
    }
    REQUIRE_FALSE(factory->supports(txt_path));
    REQUIRE(factory->open(txt_path).error().code == ErrorCode::UnsupportedFormat);

    const auto corrupt_cbz = temp_dir / "corrupt.cbz";
    {
        std::ofstream out(corrupt_cbz, std::ios::binary);
        out << "NOT A VALID ZIP ARCHIVE AT ALL 1234567890";
    }
    auto res = factory->open(corrupt_cbz);
    REQUIRE(res.is_err());

    std::filesystem::remove_all(temp_dir);
}
