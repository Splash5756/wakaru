#include <catch2/catch_test_macros.hpp>

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/db/migration.hpp"
#include "wakaru/db/sqlite_database.hpp"
#include "wakaru/db/sqlite_repositories.hpp"
#include "wakaru/library/cover_extractor.hpp"
#include "wakaru/library/folder_watcher.hpp"
#include "wakaru/library/library_scanner.hpp"
#include "wakaru/library/managed_storage.hpp"

#include <archive.h>
#include <archive_entry.h>
#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

using namespace wakaru;
using namespace wakaru::archive;
using namespace wakaru::db;
using namespace wakaru::library;

namespace {

void create_cbz(const std::filesystem::path& output_path,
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

std::string read_text_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

void write_file(const std::filesystem::path& p, const std::string& content) {
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path());
    }
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out << content;
}

}  // namespace

TEST_CASE("CoverExtractor extracts page 1 from archives, series folders, and supports custom covers",
          "[library][cover]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_covers";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const auto factory = ArchiveFactory::create_default();
    CoverExtractor extractor(*factory, temp_dir / "cover_cache");

    // 1. Archive cover extraction (picks natural first image: page_1.png).
    const auto cbz = temp_dir / "manga_vol1.cbz";
    create_cbz(cbz, {
                        {"page_10.jpg", "PAGE10"},
                        {"page_2.jpg", "PAGE2"},
                        {"page_1.png", "COVER_PAGE_1"},
                    });

    auto cov1 = extractor.extract_cover(cbz, "manga_vol1");
    REQUIRE(cov1.is_ok());
    REQUIRE(cov1.value().extension() == ".png");
    REQUIRE(read_text_file(cov1.value()) == "COVER_PAGE_1");

    // Cached hit returns same path.
    auto cached = extractor.find_cached_cover("manga_vol1");
    REQUIRE(cached.has_value());
    REQUIRE(*cached == cov1.value());

    // 2. Multi-chapter series directory (picks natural first chapter: ch1.cbz).
    const auto series_dir = temp_dir / "series_alpha";
    create_cbz(series_dir / "ch10.cbz", {{"1.jpg", "CH10_COVER"}});
    create_cbz(series_dir / "ch2.cbz", {{"1.jpg", "CH2_COVER"}});
    create_cbz(series_dir / "ch1.cbz", {{"001.webp", "CH1_COVER"}});

    auto cov_series = extractor.extract_cover(series_dir, "series_alpha");
    REQUIRE(cov_series.is_ok());
    REQUIRE(cov_series.value().extension() == ".webp");
    REQUIRE(read_text_file(cov_series.value()) == "CH1_COVER");

    // 3. Custom cover replaces previous cached extension cleanly.
    const auto custom_img = temp_dir / "custom.jpg";
    write_file(custom_img, "CUSTOM_COVER_BYTES");
    auto replaced = extractor.set_custom_cover("manga_vol1", custom_img);
    REQUIRE(replaced.is_ok());
    REQUIRE(replaced.value().extension() == ".jpg");
    REQUIRE(read_text_file(replaced.value()) == "CUSTOM_COVER_BYTES");
    REQUIRE_FALSE(std::filesystem::exists(cov1.value()));

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("ManagedStorage optimizes manual imports with fast index and zero-copy hardlink",
          "[library][managed]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_managed";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const auto src_cbz = temp_dir / "incoming" / "chapter_01.cbz";
    create_cbz(src_cbz, {
                            {"002.jpg", "P2"},
                            {"001.jpg", "P1"},
                            {"010.jpg", "P10"},
                        });

    const auto factory = ArchiveFactory::create_default();
    ManagedStorage storage(temp_dir / "managed_lib", *factory);

    auto imported = storage.import_item(src_cbz, MediaType::Manga, ImportMode::HardlinkOrIndex);
    REQUIRE(imported.is_ok());
    REQUIRE(imported.value().page_count == 3);
    REQUIRE(imported.value().chapter_count == 1);
    REQUIRE(std::filesystem::exists(imported.value().index_path));
    REQUIRE(std::filesystem::equivalent(src_cbz, imported.value().managed_path));

    auto loaded_idx = storage.load_index(imported.value().index_path);
    REQUIRE(loaded_idx.is_ok());
    REQUIRE(loaded_idx.value().entries == std::vector<std::string>{"001.jpg", "002.jpg", "010.jpg"});

    // Removing managed files leaves original source intact.
    REQUIRE(storage.remove_managed(imported.value().item_key).is_ok());
    REQUIRE_FALSE(std::filesystem::exists(imported.value().index_path));
    REQUIRE(std::filesystem::exists(src_cbz));

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("PollingFolderWatcher detects added, modified, and removed files", "[library][watcher]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_watcher";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    write_file(temp_dir / "existing.cbz", "INIT");

    PollingFolderWatcher watcher;
    REQUIRE(watcher.add_folder(temp_dir, true).is_ok());

    // Initial poll sees no changes.
    auto e0 = watcher.poll_once();
    REQUIRE(e0.is_ok());
    REQUIRE(e0.value().empty());

    // Add a new file.
    const auto added_file = temp_dir / "new_ch.cbz";
    write_file(added_file, "NEW_CONTENT");
    auto e1 = watcher.poll_once();
    REQUIRE(e1.is_ok());
    REQUIRE(e1.value().size() == 1);
    REQUIRE(e1.value()[0].kind == WatchEventKind::Added);
    REQUIRE(e1.value()[0].path.filename() == "new_ch.cbz");

    // Modify the file (change size so mtime resolution doesn't mask it).
    write_file(added_file, "NEW_CONTENT_LONGER_PAYLOAD");
    auto e2 = watcher.poll_once();
    REQUIRE(e2.is_ok());
    REQUIRE(e2.value().size() == 1);
    REQUIRE(e2.value()[0].kind == WatchEventKind::Modified);

    // Remove the file.
    std::filesystem::remove(added_file);
    auto e3 = watcher.poll_once();
    REQUIRE(e3.is_ok());
    REQUIRE(e3.value().size() == 1);
    REQUIRE(e3.value()[0].kind == WatchEventKind::Removed);

    // Background watch mode fires callback cleanly and shuts down.
    std::mutex cb_mutex;
    std::condition_variable cb_cv;
    bool got_event = false;

    REQUIRE(watcher
                .start(std::chrono::milliseconds(30),
                       [&](const std::vector<WatchEvent>& events) {
                           if (!events.empty()) {
                               std::scoped_lock lk(cb_mutex);
                               got_event = true;
                               cb_cv.notify_all();
                           }
                       })
                .is_ok());
    REQUIRE(watcher.is_running());

    write_file(temp_dir / "live_drop.epub", "BOOK");
    {
        std::unique_lock lk(cb_mutex);
        REQUIRE(cb_cv.wait_for(lk, std::chrono::seconds(2), [&]() { return got_event; }));
    }

    watcher.stop();
    REQUIRE_FALSE(watcher.is_running());

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("LibraryScanner scans watched folders incrementally and imports manual items",
          "[library][scanner]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_scanner";
    std::filesystem::remove_all(temp_dir);
    const auto watched_dir = temp_dir / "watched";
    const auto manual_dir = temp_dir / "manual_src";
    std::filesystem::create_directories(watched_dir);
    std::filesystem::create_directories(manual_dir);

    // Populate watched folder with diverse media types.
    create_cbz(watched_dir / "OnePiece" / "ch01.cbz", {{"1.jpg", "OP_C1_P1"}, {"2.jpg", "OP_C1_P2"}});
    write_file(watched_dir / "RawMangaDir" / "001.png", "RAW_P1");
    write_file(watched_dir / "RawMangaDir" / "002.png", "RAW_P2");
    write_file(watched_dir / "Books" / "novel.epub", "EPUB_BYTES");
    write_file(watched_dir / "Docs" / "spec.pdf", "PDF_BYTES");
    write_file(watched_dir / "Audio" / "chapter1.m4b", "AUDIO_BYTES");
    write_file(watched_dir / "ignored.tmp", "IGNORE_ME");

    // Set up DB + repos + services.
    SqliteDatabase db;
    REQUIRE(db.open(":memory:").is_ok());
    MigrationRunner runner(db);
    CoreMigrationProvider migs;
    REQUIRE(runner.migrate(migs).is_ok());

    SqliteLibraryRepository lib_repo(db);
    SqliteWatchedFolderRepository wf_repo(db);
    const auto factory = ArchiveFactory::create_default();
    CoverExtractor covers(*factory, temp_dir / "covers");
    ManagedStorage managed(temp_dir / "managed", *factory);

    LibraryScanner scanner(lib_repo, wf_repo, *factory, covers, managed);

    // First scan discovers all 5 supported items.
    auto r1 = scanner.scan_watched_folder(watched_dir, true);
    REQUIRE(r1.is_ok());
    REQUIRE(r1.value().added == 5);
    REQUIRE(r1.value().removed == 0);
    REQUIRE(r1.value().errors.empty());

    REQUIRE(lib_repo.list_by_media_type(MediaType::Manga).value().size() == 2);
    REQUIRE(lib_repo.list_by_media_type(MediaType::Book).value().size() == 1);
    REQUIRE(lib_repo.list_by_media_type(MediaType::Document).value().size() == 1);
    REQUIRE(lib_repo.list_by_media_type(MediaType::Audiobook).value().size() == 1);

    // Verify cover was extracted for the CBZ manga.
    const auto cbz_canon = std::filesystem::weakly_canonical(watched_dir / "OnePiece" / "ch01.cbz");
    auto cbz_item = lib_repo.find_by_source_path(cbz_canon.string());
    REQUIRE(cbz_item.is_ok());
    REQUIRE(cbz_item.value().has_value());
    REQUIRE(cbz_item.value()->page_count == 2);
    REQUIRE(cbz_item.value()->series_key == "onepiece");
    REQUIRE_FALSE(cbz_item.value()->cover_path.empty());
    REQUIRE(std::filesystem::exists(cbz_item.value()->cover_path));

    // Manual import outside watched folder.
    const auto manual_cbz = manual_dir / "solo.cbz";
    create_cbz(manual_cbz, {{"01.jpg", "SOLO_COVER"}});
    auto manual_res = scanner.import_manual_item(manual_cbz, ImportMode::HardlinkOrIndex);
    REQUIRE(manual_res.is_ok());
    REQUIRE(manual_res.value().storage_mode == StorageMode::Managed);
    REQUIRE(manual_res.value().page_count == 1);
    REQUIRE_FALSE(manual_res.value().cover_path.empty());

    auto meta = nlohmann::json::parse(manual_res.value().metadata_json);
    REQUIRE(std::filesystem::exists(meta["index_path"].get<std::string>()));

    // Incremental rescan after deleting one watched file prunes it without touching manual item.
    std::filesystem::remove(watched_dir / "Docs" / "spec.pdf");
    auto r2 = scanner.scan_all_watched_folders();
    REQUIRE(r2.is_ok());
    REQUIRE(r2.value().added == 0);
    REQUIRE(r2.value().removed == 1);
    REQUIRE(r2.value().skipped >= 3);

    REQUIRE(lib_repo.list_by_media_type(MediaType::Document).value().empty());
    // Manual item must remain intact.
    auto manual_check =
        lib_repo.find_by_source_path(std::filesystem::weakly_canonical(manual_cbz).string());
    REQUIRE(manual_check.is_ok());
    REQUIRE(manual_check.value().has_value());

    std::filesystem::remove_all(temp_dir);
}
