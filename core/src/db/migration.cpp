#include "wakaru/db/migration.hpp"

#include "wakaru/core/types.hpp"

#include <algorithm>

namespace wakaru::db {

std::vector<Migration> CoreMigrationProvider::migrations() const {
    return {
        Migration{
            .version = 1,
            .name = "001_initial_schema",
            .up_sql = R"SQL(
CREATE TABLE IF NOT EXISTS library_items (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    title TEXT NOT NULL,
    source_path TEXT NOT NULL UNIQUE,
    managed_path TEXT NOT NULL DEFAULT '',
    storage_mode TEXT NOT NULL DEFAULT 'watched',
    media_type TEXT NOT NULL DEFAULT 'unknown',
    cover_path TEXT NOT NULL DEFAULT '',
    series_key TEXT NOT NULL DEFAULT '',
    chapter_count INTEGER NOT NULL DEFAULT 0,
    page_count INTEGER NOT NULL DEFAULT 0,
    file_size INTEGER NOT NULL DEFAULT 0,
    source_mtime INTEGER NOT NULL DEFAULT 0,
    content_hash TEXT NOT NULL DEFAULT '',
    metadata_json TEXT NOT NULL DEFAULT '{}',
    added_at INTEGER NOT NULL,
    updated_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_library_items_media_type ON library_items(media_type);
CREATE INDEX IF NOT EXISTS idx_library_items_series_key ON library_items(series_key);
CREATE INDEX IF NOT EXISTS idx_library_items_content_hash ON library_items(content_hash);

CREATE TABLE IF NOT EXISTS reading_progress (
    item_id INTEGER PRIMARY KEY REFERENCES library_items(id) ON DELETE CASCADE,
    chapter_index INTEGER NOT NULL DEFAULT 0,
    page_index INTEGER NOT NULL DEFAULT 0,
    position_seconds REAL NOT NULL DEFAULT 0.0,
    total_pages INTEGER NOT NULL DEFAULT 0,
    total_seconds REAL NOT NULL DEFAULT 0.0,
    percent_complete REAL NOT NULL DEFAULT 0.0,
    last_read_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_reading_progress_last_read ON reading_progress(last_read_at DESC);

CREATE TABLE IF NOT EXISTS bookmarks (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    item_id INTEGER NOT NULL REFERENCES library_items(id) ON DELETE CASCADE,
    chapter_index INTEGER NOT NULL DEFAULT 0,
    page_index INTEGER NOT NULL DEFAULT 0,
    position_seconds REAL NOT NULL DEFAULT 0.0,
    label TEXT NOT NULL DEFAULT '',
    note TEXT NOT NULL DEFAULT '',
    created_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_bookmarks_item_id ON bookmarks(item_id);

CREATE TABLE IF NOT EXISTS translation_cache (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    source_hash TEXT NOT NULL,
    source_text TEXT NOT NULL,
    translated_text TEXT NOT NULL,
    explanation TEXT NOT NULL DEFAULT '',
    source_lang TEXT NOT NULL,
    target_lang TEXT NOT NULL,
    provider TEXT NOT NULL DEFAULT '',
    model TEXT NOT NULL DEFAULT '',
    context_hash TEXT NOT NULL DEFAULT '',
    created_at INTEGER NOT NULL,
    UNIQUE(source_hash, source_lang, target_lang, context_hash)
);

CREATE INDEX IF NOT EXISTS idx_translation_cache_lookup
    ON translation_cache(source_hash, source_lang, target_lang, context_hash);

CREATE TABLE IF NOT EXISTS reading_stats (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    item_id INTEGER REFERENCES library_items(id) ON DELETE SET NULL,
    media_type TEXT NOT NULL DEFAULT 'unknown',
    started_at INTEGER NOT NULL,
    ended_at INTEGER NOT NULL,
    duration_seconds INTEGER NOT NULL DEFAULT 0,
    pages_read INTEGER NOT NULL DEFAULT 0,
    words_translated INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_reading_stats_started_at ON reading_stats(started_at DESC);
CREATE INDEX IF NOT EXISTS idx_reading_stats_item_id ON reading_stats(item_id);

CREATE TABLE IF NOT EXISTS series_contexts (
    series_key TEXT PRIMARY KEY,
    title TEXT NOT NULL DEFAULT '',
    synopsis TEXT NOT NULL DEFAULT '',
    characters TEXT NOT NULL DEFAULT '',
    tone TEXT NOT NULL DEFAULT '',
    glossary_json TEXT NOT NULL DEFAULT '{}',
    updated_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS watched_folders (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    path TEXT NOT NULL UNIQUE,
    recursive INTEGER NOT NULL DEFAULT 1,
    enabled INTEGER NOT NULL DEFAULT 1,
    last_scanned_at INTEGER NOT NULL DEFAULT 0
);
)SQL",
        },
    };
}

MigrationRunner::MigrationRunner(SqliteDatabase& db) : db_(db) {}

Result<void> MigrationRunner::ensure_migrations_table() {
    return db_.execute(R"SQL(
CREATE TABLE IF NOT EXISTS schema_migrations (
    version INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    applied_at INTEGER NOT NULL
);
)SQL");
}

Result<bool> MigrationRunner::is_applied(int version) {
    auto stmt = db_.prepare("SELECT 1 FROM schema_migrations WHERE version = ?1 LIMIT 1;");
    if (!stmt) {
        return Result<bool>::err(stmt.error());
    }
    if (auto res = stmt.value().bind_int(1, version); !res) {
        return Result<bool>::err(res.error());
    }
    auto step = stmt.value().step();
    if (!step) {
        return Result<bool>::err(step.error());
    }
    return Result<bool>::ok(step.value() == StepStatus::Row);
}

Result<int> MigrationRunner::current_version() {
    return db_.schema_version();
}

Result<int> MigrationRunner::migrate(const IMigrationProvider& provider) {
    if (!db_.is_open()) {
        return Result<int>::err(ErrorCode::DatabaseError, "Database is not open");
    }

    if (auto res = ensure_migrations_table(); !res) {
        return Result<int>::err(res.error());
    }

    auto all_migrations = provider.migrations();
    std::sort(all_migrations.begin(), all_migrations.end(),
              [](const Migration& a, const Migration& b) { return a.version < b.version; });

    int applied_count = 0;
    for (const auto& migration : all_migrations) {
        if (migration.version <= 0) {
            return Result<int>::err(ErrorCode::InvalidArgument,
                                    "Migration version must be positive");
        }

        auto already = is_applied(migration.version);
        if (!already) {
            return Result<int>::err(already.error());
        }
        if (already.value()) {
            continue;
        }

        TransactionGuard tx(db_);
        if (auto res = tx.begin(); !res) {
            return Result<int>::err(res.error());
        }

        if (auto res = db_.execute(migration.up_sql); !res) {
            return Result<int>::err(ErrorCode::DatabaseError,
                                    "Migration v" + std::to_string(migration.version) + " (" +
                                        migration.name + ") failed: " + res.error().message);
        }

        auto insert_stmt = db_.prepare(
            "INSERT INTO schema_migrations(version, name, applied_at) VALUES (?1, ?2, ?3);");
        if (!insert_stmt) {
            return Result<int>::err(insert_stmt.error());
        }
        if (auto res = insert_stmt.value().bind_int(1, migration.version); !res) {
            return Result<int>::err(res.error());
        }
        if (auto res = insert_stmt.value().bind_text(2, migration.name); !res) {
            return Result<int>::err(res.error());
        }
        if (auto res = insert_stmt.value().bind_int64(3, current_unix_timestamp()); !res) {
            return Result<int>::err(res.error());
        }
        if (auto step = insert_stmt.value().step(); !step) {
            return Result<int>::err(step.error());
        }

        if (auto res = tx.commit(); !res) {
            return Result<int>::err(res.error());
        }
        ++applied_count;
    }

    return Result<int>::ok(applied_count);
}

}  // namespace wakaru::db
