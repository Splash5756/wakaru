#include <catch2/catch_test_macros.hpp>

#include "wakaru/core/hash_utils.hpp"
#include "wakaru/db/migration.hpp"
#include "wakaru/db/sqlite_database.hpp"
#include "wakaru/db/sqlite_repositories.hpp"

#include <filesystem>

using namespace wakaru;
using namespace wakaru::db;

namespace {

SqliteDatabase open_migrated_memory_db() {
    SqliteDatabase db;
    auto open_res = db.open(":memory:");
    REQUIRE(open_res.is_ok());

    MigrationRunner runner(db);
    CoreMigrationProvider provider;
    auto mig_res = runner.migrate(provider);
    REQUIRE(mig_res.is_ok());
    REQUIRE(mig_res.value() == 1);
    return db;
}

class CustomMigrationProvider final : public IMigrationProvider {
public:
    explicit CustomMigrationProvider(std::vector<Migration> list) : list_(std::move(list)) {}
    [[nodiscard]] std::vector<Migration> migrations() const override { return list_; }

private:
    std::vector<Migration> list_;
};

}  // namespace

TEST_CASE("MigrationRunner applies migrations idempotently and rolls back on failure", "[db][migration]") {
    SqliteDatabase db;
    REQUIRE(db.open(":memory:").is_ok());
    REQUIRE(db.schema_version().value() == 0);

    MigrationRunner runner(db);
    CoreMigrationProvider core_provider;

    auto first = runner.migrate(core_provider);
    REQUIRE(first.is_ok());
    REQUIRE(first.value() == 1);
    REQUIRE(runner.current_version().value() == 1);

    // Second run must be a no-op.
    auto second = runner.migrate(core_provider);
    REQUIRE(second.is_ok());
    REQUIRE(second.value() == 0);
    REQUIRE(runner.current_version().value() == 1);

    // Faulty v2 migration must roll back completely without bumping schema version.
    CustomMigrationProvider faulty({
        Migration{2, "002_broken", "CREATE TABLE tmp_ok(id INT); INVALID SQL SYNTAX HERE;"},
    });
    auto broken_res = runner.migrate(faulty);
    REQUIRE(broken_res.is_err());
    REQUIRE(runner.current_version().value() == 1);

    // Ensure tmp_ok was rolled back.
    auto check = db.prepare(
        "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='tmp_ok';");
    REQUIRE(check.is_ok());
    REQUIRE(check.value().step().value() == StepStatus::Row);
    REQUIRE(check.value().column_int(0) == 0);
}

TEST_CASE("Library, Progress, Bookmark repositories enforce FK cascades and CRUD", "[db][repo]") {
    auto db = open_migrated_memory_db();
    SqliteLibraryRepository lib_repo(db);
    SqliteProgressRepository prog_repo(db);
    SqliteBookmarkRepository bm_repo(db);

    LibraryItem manga;
    manga.title = "Frieren Vol. 1";
    manga.source_path = "/manga/frieren_v1.cbz";
    manga.media_type = MediaType::Manga;
    manga.storage_mode = StorageMode::Watched;
    manga.series_key = "frieren";
    manga.page_count = 192;
    manga.file_size = 50'000'000;

    auto inserted = lib_repo.upsert(manga);
    REQUIRE(inserted.is_ok());
    REQUIRE(inserted.value().id > 0);
    const std::int64_t item_id = inserted.value().id;

    // Update via upsert on same source_path preserves id and updates fields.
    manga.page_count = 200;
    manga.cover_path = "/cache/covers/frieren.jpg";
    auto updated = lib_repo.upsert(manga);
    REQUIRE(updated.is_ok());
    REQUIRE(updated.value().id == item_id);
    REQUIRE(updated.value().page_count == 200);
    REQUIRE(updated.value().cover_path == "/cache/covers/frieren.jpg");

    REQUIRE(lib_repo.list_by_media_type(MediaType::Manga).value().size() == 1);
    REQUIRE(lib_repo.list_by_series("frieren").value().size() == 1);

    // Reading progress save & query.
    ReadingProgress progress;
    progress.item_id = item_id;
    progress.chapter_index = 1;
    progress.page_index = 42;
    progress.total_pages = 200;
    progress.percent_complete = 21.0;
    progress.last_read_at = 1'700'000'100;
    REQUIRE(prog_repo.save(progress).is_ok());

    auto loaded_prog = prog_repo.find_by_item_id(item_id);
    REQUIRE(loaded_prog.is_ok());
    REQUIRE(loaded_prog.value().has_value());
    REQUIRE(loaded_prog.value()->page_index == 42);
    REQUIRE(prog_repo.list_recently_read(10).value().size() == 1);

    // Bookmarks.
    Bookmark bm;
    bm.item_id = item_id;
    bm.page_index = 42;
    bm.label = "Favorite panel";
    bm.note = "Nice dialogue";
    auto added_bm = bm_repo.add(bm);
    REQUIRE(added_bm.is_ok());
    REQUIRE(added_bm.value().id > 0);
    REQUIRE(bm_repo.list_by_item(item_id).value().size() == 1);

    // Removing library item cascades to reading_progress and bookmarks.
    REQUIRE(lib_repo.remove(item_id).value() == true);
    REQUIRE_FALSE(prog_repo.find_by_item_id(item_id).value().has_value());
    REQUIRE(bm_repo.list_by_item(item_id).value().empty());
}

TEST_CASE("Translation cache, stats, series context, and watched folders persist cleanly", "[db][repo]") {
    auto db = open_migrated_memory_db();
    SqliteTranslationCacheRepository cache_repo(db);
    SqliteStatsRepository stats_repo(db);
    SqliteSeriesContextRepository ctx_repo(db);
    SqliteWatchedFolderRepository wf_repo(db);

    // Translation cache deduplication by (source_hash, source_lang, target_lang, context_hash).
    TranslationCacheEntry entry;
    entry.source_text = "おはよう";
    entry.source_hash = sha256_hex(entry.source_text);
    entry.translated_text = "Günaydın";
    entry.explanation = "Informal morning greeting";
    entry.source_lang = "ja";
    entry.target_lang = "tr";
    entry.provider = "gemini";
    entry.model = "gemini-2.5-flash";
    entry.context_hash = sha256_hex("slice-of-life");

    auto cached = cache_repo.put(entry);
    REQUIRE(cached.is_ok());
    REQUIRE(cache_repo.count().value() == 1);

    auto hit = cache_repo.find(entry.source_hash, "ja", "tr", entry.context_hash);
    REQUIRE(hit.is_ok());
    REQUIRE(hit.value().has_value());
    REQUIRE(hit.value()->translated_text == "Günaydın");

    // Different context produces cache miss.
    auto miss = cache_repo.find(entry.source_hash, "ja", "tr", "different_ctx");
    REQUIRE(miss.is_ok());
    REQUIRE_FALSE(miss.value().has_value());

    // Stats recording & summary.
    ReadingSessionStat s1;
    s1.media_type = MediaType::Manga;
    s1.started_at = 1000;
    s1.ended_at = 1600;
    s1.duration_seconds = 600;
    s1.pages_read = 25;
    s1.words_translated = 14;
    REQUIRE(stats_repo.record_session(s1).is_ok());

    ReadingSessionStat s2;
    s2.media_type = MediaType::Audiobook;
    s2.started_at = 2000;
    s2.ended_at = 3200;
    s2.duration_seconds = 1200;
    s2.pages_read = 0;
    s2.words_translated = 3;
    REQUIRE(stats_repo.record_session(s2).is_ok());

    auto summary_all = stats_repo.summarize();
    REQUIRE(summary_all.is_ok());
    REQUIRE(summary_all.value().total_sessions == 2);
    REQUIRE(summary_all.value().total_duration_seconds == 1800);
    REQUIRE(summary_all.value().total_pages_read == 25);
    REQUIRE(summary_all.value().total_words_translated == 17);

    auto summary_recent = stats_repo.summarize(1500);
    REQUIRE(summary_recent.value().total_sessions == 1);
    REQUIRE(summary_recent.value().total_duration_seconds == 1200);

    // Series context upsert & load.
    SeriesContext ctx;
    ctx.series_key = "berserk";
    ctx.title = "Berserk";
    ctx.synopsis = "Dark fantasy epic following Guts.";
    ctx.characters = "Guts, Griffith, Casca";
    ctx.tone = "Grim, archaic";
    ctx.glossary_json = R"({"Brand of Sacrifice":"Kurban Mührü"})";
    REQUIRE(ctx_repo.upsert(ctx).is_ok());
    auto loaded_ctx = ctx_repo.find("berserk");
    REQUIRE(loaded_ctx.is_ok());
    REQUIRE(loaded_ctx.value().has_value());
    REQUIRE(loaded_ctx.value()->tone == "Grim, archaic");

    // Watched folders.
    WatchedFolder wf;
    wf.path = "/home/user/Manga";
    wf.recursive = true;
    wf.enabled = true;
    auto saved_wf = wf_repo.upsert(wf);
    REQUIRE(saved_wf.is_ok());
    REQUIRE(wf_repo.list_enabled().value().size() == 1);
    REQUIRE(wf_repo.mark_scanned("/home/user/Manga", 123456).is_ok());
    REQUIRE(wf_repo.list_all().value()[0].last_scanned_at == 123456);
}

TEST_CASE("File-backed SQLite database persists data across reopen in WAL mode", "[db][wal]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_db_file";
    std::filesystem::remove_all(temp_dir);
    const auto db_path = temp_dir / "wakaru.db";

    {
        SqliteDatabase db;
        REQUIRE(db.open(db_path).is_ok());
        MigrationRunner runner(db);
        CoreMigrationProvider provider;
        REQUIRE(runner.migrate(provider).is_ok());

        SqliteLibraryRepository repo(db);
        LibraryItem item;
        item.title = "Dune";
        item.source_path = "/books/dune.epub";
        item.media_type = MediaType::Book;
        REQUIRE(repo.upsert(item).is_ok());
    }

    {
        SqliteDatabase db;
        REQUIRE(db.open(db_path).is_ok());
        REQUIRE(db.schema_version().value() == 1);
        SqliteLibraryRepository repo(db);
        auto found = repo.find_by_source_path("/books/dune.epub");
        REQUIRE(found.is_ok());
        REQUIRE(found.value().has_value());
        REQUIRE(found.value()->title == "Dune");
        REQUIRE(found.value()->media_type == MediaType::Book);
    }

    std::filesystem::remove_all(temp_dir);
}
