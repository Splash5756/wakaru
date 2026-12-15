#include <catch2/catch_test_macros.hpp>

#include "wakaru/core/hash_utils.hpp"
#include "wakaru/db/migration.hpp"
#include "wakaru/db/sqlite_database.hpp"
#include "wakaru/db/sqlite_repositories.hpp"
#include "wakaru/services/backup_service.hpp"
#include "wakaru/services/stats_tracker.hpp"

#include <filesystem>
#include <fstream>

using namespace wakaru;
using namespace wakaru::db;
using namespace wakaru::services;

TEST_CASE("SqliteBackupService exports, verifies, and restores WAL database atomically",
          "[services][backup]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_backup";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const auto live_db_path = temp_dir / "live.db";
    const auto backup_path = temp_dir / "backups" / "wakaru_snapshot.db";

    SqliteDatabase db;
    REQUIRE(db.open(live_db_path).is_ok());
    MigrationRunner runner(db);
    CoreMigrationProvider provider;
    REQUIRE(runner.migrate(provider).is_ok());

    SqliteLibraryRepository lib_repo(db);
    SqliteProgressRepository prog_repo(db);
    SqliteBookmarkRepository bm_repo(db);
    SqliteTranslationCacheRepository cache_repo(db);

    // Populate live database with library item, progress, bookmark, and cached translation.
    LibraryItem item;
    item.title = "Vagabond Vol. 1";
    item.source_path = "/manga/vagabond_01.cbz";
    item.media_type = MediaType::Manga;
    const std::int64_t item_id = lib_repo.upsert(item).value().id;

    ReadingProgress prog;
    prog.item_id = item_id;
    prog.page_index = 77;
    prog.total_pages = 210;
    prog.percent_complete = 36.6;
    REQUIRE(prog_repo.save(prog).is_ok());

    Bookmark bm;
    bm.item_id = item_id;
    bm.page_index = 77;
    bm.label = "Duel";
    REQUIRE(bm_repo.add(bm).is_ok());

    TranslationCacheEntry tr;
    tr.source_text = "剣";
    tr.source_hash = sha256_hex(tr.source_text);
    tr.translated_text = "Kılıç";
    tr.source_lang = "ja";
    tr.target_lang = "tr";
    REQUIRE(cache_repo.put(tr).is_ok());

    // 1. Export consistent snapshot while WAL database is open.
    SqliteBackupService backup_svc(db);
    auto exported = backup_svc.export_database(backup_path);
    REQUIRE(exported.is_ok());
    REQUIRE(std::filesystem::exists(backup_path));
    REQUIRE(exported.value().schema_version == 1);
    REQUIRE(exported.value().file_size_bytes > 0);
    REQUIRE(exported.value().sha256.size() == 64);

    // 2. Verify backup succeeds with matching SHA-256.
    auto verified = backup_svc.verify_backup(backup_path);
    REQUIRE(verified.is_ok());
    REQUIRE(verified.value().sha256 == exported.value().sha256);

    // 3. Mutate/wipe live database after backup.
    REQUIRE(lib_repo.remove(item_id).value() == true);
    REQUIRE(cache_repo.clear().is_ok());
    REQUIRE(lib_repo.list_all().value().empty());
    REQUIRE(cache_repo.count().value() == 0);

    // 4. Restore backup directly into the live database!
    REQUIRE(backup_svc.import_database(backup_path).is_ok());

    // 5. Verify all data (library, progress, bookmarks, translation cache) was restored.
    auto restored_item = lib_repo.find_by_source_path("/manga/vagabond_01.cbz");
    REQUIRE(restored_item.is_ok());
    REQUIRE(restored_item.value().has_value());
    REQUIRE(restored_item.value()->title == "Vagabond Vol. 1");

    auto restored_prog = prog_repo.find_by_item_id(restored_item.value()->id);
    REQUIRE(restored_prog.is_ok());
    REQUIRE(restored_prog.value().has_value());
    REQUIRE(restored_prog.value()->page_index == 77);

    REQUIRE(bm_repo.list_by_item(restored_item.value()->id).value().size() == 1);
    REQUIRE(cache_repo.count().value() == 1);

    // 6. Corrupted file and non-Wakaru SQLite DB are rejected cleanly on verify/import.
    const auto corrupt_path = temp_dir / "corrupt.db";
    {
        std::ofstream out(corrupt_path, std::ios::binary);
        out << "THIS IS NOT SQLITE";
    }
    REQUIRE(backup_svc.verify_backup(corrupt_path).is_err());
    REQUIRE(backup_svc.import_database(corrupt_path).is_err());

    const auto empty_sqlite = temp_dir / "other_app.db";
    {
        SqliteDatabase other;
        REQUIRE(other.open(empty_sqlite).is_ok());
        REQUIRE(other.execute("CREATE TABLE unrelated(x INT);").is_ok());
    }
    REQUIRE(backup_svc.verify_backup(empty_sqlite).error().code == ErrorCode::CorruptedData);

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("StatsTracker records sessions, per-media breakdown, and reading day streaks",
          "[services][stats]") {
    SqliteDatabase db;
    REQUIRE(db.open(":memory:").is_ok());
    MigrationRunner runner(db);
    CoreMigrationProvider provider;
    REQUIRE(runner.migrate(provider).is_ok());

    SqliteStatsRepository stats_repo(db);
    StatsTracker tracker(stats_repo);

    constexpr std::int64_t kDay = 86400;
    const std::int64_t day1 = 1000 * kDay + 3600;
    const std::int64_t day2 = 1001 * kDay + 3600;
    const std::int64_t day3 = 1002 * kDay + 3600;

    // Day 1: Manga session (20 pages, 5 translations, 15 minutes).
    REQUIRE(tracker.start_session(std::nullopt, MediaType::Manga, day1).is_ok());
    REQUIRE(tracker.has_active_session());
    REQUIRE(tracker.start_session(std::nullopt, MediaType::Book, day1).error().code ==
            ErrorCode::AlreadyExists);
    tracker.record_pages_read(12);
    tracker.record_pages_read(8);
    tracker.record_words_translated(5);
    auto s1 = tracker.end_session(day1 + 900);
    REQUIRE(s1.is_ok());
    REQUIRE(s1.value().duration_seconds == 900);
    REQUIRE(s1.value().pages_read == 20);
    REQUIRE(s1.value().words_translated == 5);
    REQUIRE_FALSE(tracker.has_active_session());

    // Day 2: Audiobook session (30 minutes, 0 pages, 2 translations).
    REQUIRE(tracker.start_session(std::nullopt, MediaType::Audiobook, day2).is_ok());
    tracker.record_words_translated(2);
    REQUIRE(tracker.end_session(day2 + 1800).is_ok());

    // Day 3: Book session (10 pages, 3 translations, 10 minutes).
    REQUIRE(tracker.start_session(std::nullopt, MediaType::Book, day3).is_ok());
    tracker.record_pages_read(10);
    tracker.record_words_translated(3);
    REQUIRE(tracker.end_session(day3 + 600).is_ok());

    // Overall report anchored on day 3 => 3-day consecutive streak!
    auto report_res = tracker.get_report(std::nullopt, day3 + 1200);
    REQUIRE(report_res.is_ok());
    const auto& report = report_res.value();
    REQUIRE(report.overall.total_sessions == 3);
    REQUIRE(report.overall.total_duration_seconds == 3300);
    REQUIRE(report.overall.total_pages_read == 30);
    REQUIRE(report.overall.total_words_translated == 10);
    REQUIRE(report.active_days == 3);
    REQUIRE(report.current_streak_days == 3);

    REQUIRE(report.by_media_type.at(MediaType::Manga).total_pages_read == 20);
    REQUIRE(report.by_media_type.at(MediaType::Audiobook).total_duration_seconds == 1800);
    REQUIRE(report.by_media_type.at(MediaType::Book).total_pages_read == 10);

    // If evaluated 3 days later with no activity, streak resets to 0.
    auto stale_report = tracker.get_report(std::nullopt, day3 + 3 * kDay);
    REQUIRE(stale_report.is_ok());
    REQUIRE(stale_report.value().current_streak_days == 0);
}
