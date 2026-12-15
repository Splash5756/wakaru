#include "wakaru/db/sqlite_repositories.hpp"

namespace wakaru::db {

namespace {

LibraryItem read_library_item(const SqliteStatement& stmt) {
    LibraryItem item;
    item.id = stmt.column_int64(0);
    item.title = stmt.column_text(1);
    item.source_path = stmt.column_text(2);
    item.managed_path = stmt.column_text(3);
    item.storage_mode = storage_mode_from_string(stmt.column_text(4));
    item.media_type = media_type_from_string(stmt.column_text(5));
    item.cover_path = stmt.column_text(6);
    item.series_key = stmt.column_text(7);
    item.chapter_count = stmt.column_int(8);
    item.page_count = stmt.column_int(9);
    item.file_size = stmt.column_int64(10);
    item.source_mtime = stmt.column_int64(11);
    item.content_hash = stmt.column_text(12);
    item.metadata_json = stmt.column_text(13);
    item.added_at = stmt.column_int64(14);
    item.updated_at = stmt.column_int64(15);
    return item;
}

constexpr const char* kLibrarySelectCols =
    "id, title, source_path, managed_path, storage_mode, media_type, cover_path, "
    "series_key, chapter_count, page_count, file_size, source_mtime, content_hash, "
    "metadata_json, added_at, updated_at";

ReadingProgress read_progress(const SqliteStatement& stmt) {
    ReadingProgress p;
    p.item_id = stmt.column_int64(0);
    p.chapter_index = stmt.column_int(1);
    p.page_index = stmt.column_int(2);
    p.position_seconds = stmt.column_double(3);
    p.total_pages = stmt.column_int(4);
    p.total_seconds = stmt.column_double(5);
    p.percent_complete = stmt.column_double(6);
    p.last_read_at = stmt.column_int64(7);
    return p;
}

Bookmark read_bookmark(const SqliteStatement& stmt) {
    Bookmark b;
    b.id = stmt.column_int64(0);
    b.item_id = stmt.column_int64(1);
    b.chapter_index = stmt.column_int(2);
    b.page_index = stmt.column_int(3);
    b.position_seconds = stmt.column_double(4);
    b.label = stmt.column_text(5);
    b.note = stmt.column_text(6);
    b.created_at = stmt.column_int64(7);
    return b;
}

TranslationCacheEntry read_translation_entry(const SqliteStatement& stmt) {
    TranslationCacheEntry e;
    e.id = stmt.column_int64(0);
    e.source_hash = stmt.column_text(1);
    e.source_text = stmt.column_text(2);
    e.translated_text = stmt.column_text(3);
    e.explanation = stmt.column_text(4);
    e.source_lang = stmt.column_text(5);
    e.target_lang = stmt.column_text(6);
    e.provider = stmt.column_text(7);
    e.model = stmt.column_text(8);
    e.context_hash = stmt.column_text(9);
    e.created_at = stmt.column_int64(10);
    return e;
}

ReadingSessionStat read_session_stat(const SqliteStatement& stmt) {
    ReadingSessionStat s;
    s.id = stmt.column_int64(0);
    s.item_id = stmt.column_optional_int64(1);
    s.media_type = media_type_from_string(stmt.column_text(2));
    s.started_at = stmt.column_int64(3);
    s.ended_at = stmt.column_int64(4);
    s.duration_seconds = stmt.column_int64(5);
    s.pages_read = stmt.column_int(6);
    s.words_translated = stmt.column_int(7);
    return s;
}

SeriesContext read_series_context(const SqliteStatement& stmt) {
    SeriesContext c;
    c.series_key = stmt.column_text(0);
    c.title = stmt.column_text(1);
    c.synopsis = stmt.column_text(2);
    c.characters = stmt.column_text(3);
    c.tone = stmt.column_text(4);
    c.glossary_json = stmt.column_text(5);
    c.updated_at = stmt.column_int64(6);
    return c;
}

WatchedFolder read_watched_folder(const SqliteStatement& stmt) {
    WatchedFolder f;
    f.id = stmt.column_int64(0);
    f.path = stmt.column_text(1);
    f.recursive = stmt.column_int(2) != 0;
    f.enabled = stmt.column_int(3) != 0;
    f.last_scanned_at = stmt.column_int64(4);
    return f;
}

}  // namespace

// -------------------- SqliteLibraryRepository --------------------

Result<LibraryItem> SqliteLibraryRepository::upsert(LibraryItem item) {
    if (item.source_path.empty()) {
        return Result<LibraryItem>::err(ErrorCode::InvalidArgument,
                                        "LibraryItem.source_path cannot be empty");
    }
    const std::int64_t now = current_unix_timestamp();
    if (item.added_at == 0) {
        item.added_at = now;
    }
    item.updated_at = now;
    if (item.metadata_json.empty()) {
        item.metadata_json = "{}";
    }

    auto stmt = db_.prepare(R"SQL(
INSERT INTO library_items (
    title, source_path, managed_path, storage_mode, media_type, cover_path,
    series_key, chapter_count, page_count, file_size, source_mtime,
    content_hash, metadata_json, added_at, updated_at
) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14, ?15)
ON CONFLICT(source_path) DO UPDATE SET
    title = excluded.title,
    managed_path = excluded.managed_path,
    storage_mode = excluded.storage_mode,
    media_type = excluded.media_type,
    cover_path = CASE WHEN excluded.cover_path != '' THEN excluded.cover_path ELSE library_items.cover_path END,
    series_key = excluded.series_key,
    chapter_count = excluded.chapter_count,
    page_count = excluded.page_count,
    file_size = excluded.file_size,
    source_mtime = excluded.source_mtime,
    content_hash = excluded.content_hash,
    metadata_json = excluded.metadata_json,
    updated_at = excluded.updated_at;
)SQL");
    if (!stmt) {
        return Result<LibraryItem>::err(stmt.error());
    }

    auto& s = stmt.value();
    if (auto r = s.bind_text(1, item.title); !r) return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_text(2, item.source_path); !r) return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_text(3, item.managed_path); !r) return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_text(4, to_string(item.storage_mode)); !r)
        return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_text(5, to_string(item.media_type)); !r)
        return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_text(6, item.cover_path); !r) return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_text(7, item.series_key); !r) return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_int(8, item.chapter_count); !r) return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_int(9, item.page_count); !r) return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_int64(10, item.file_size); !r) return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_int64(11, item.source_mtime); !r)
        return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_text(12, item.content_hash); !r)
        return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_text(13, item.metadata_json); !r)
        return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_int64(14, item.added_at); !r) return Result<LibraryItem>::err(r.error());
    if (auto r = s.bind_int64(15, item.updated_at); !r) return Result<LibraryItem>::err(r.error());

    if (auto step = s.step(); !step) {
        return Result<LibraryItem>::err(step.error());
    }

    auto fetched = find_by_source_path(item.source_path);
    if (!fetched) {
        return Result<LibraryItem>::err(fetched.error());
    }
    if (!fetched.value().has_value()) {
        return Result<LibraryItem>::err(ErrorCode::InternalError,
                                        "Upserted library item could not be reloaded");
    }
    return Result<LibraryItem>::ok(std::move(*fetched.value()));
}

Result<std::optional<LibraryItem>> SqliteLibraryRepository::find_by_id(std::int64_t id) {
    auto stmt = db_.prepare(std::string("SELECT ") + kLibrarySelectCols +
                            " FROM library_items WHERE id = ?1;");
    if (!stmt) {
        return Result<std::optional<LibraryItem>>::err(stmt.error());
    }
    if (auto r = stmt.value().bind_int64(1, id); !r) {
        return Result<std::optional<LibraryItem>>::err(r.error());
    }
    auto step = stmt.value().step();
    if (!step) {
        return Result<std::optional<LibraryItem>>::err(step.error());
    }
    if (step.value() == StepStatus::Row) {
        return Result<std::optional<LibraryItem>>::ok(read_library_item(stmt.value()));
    }
    return Result<std::optional<LibraryItem>>::ok(std::nullopt);
}

Result<std::optional<LibraryItem>> SqliteLibraryRepository::find_by_source_path(
    std::string_view source_path) {
    auto stmt = db_.prepare(std::string("SELECT ") + kLibrarySelectCols +
                            " FROM library_items WHERE source_path = ?1;");
    if (!stmt) {
        return Result<std::optional<LibraryItem>>::err(stmt.error());
    }
    if (auto r = stmt.value().bind_text(1, source_path); !r) {
        return Result<std::optional<LibraryItem>>::err(r.error());
    }
    auto step = stmt.value().step();
    if (!step) {
        return Result<std::optional<LibraryItem>>::err(step.error());
    }
    if (step.value() == StepStatus::Row) {
        return Result<std::optional<LibraryItem>>::ok(read_library_item(stmt.value()));
    }
    return Result<std::optional<LibraryItem>>::ok(std::nullopt);
}

Result<std::vector<LibraryItem>> SqliteLibraryRepository::list_all() {
    auto stmt = db_.prepare(std::string("SELECT ") + kLibrarySelectCols +
                            " FROM library_items ORDER BY title COLLATE NOCASE ASC, id ASC;");
    if (!stmt) {
        return Result<std::vector<LibraryItem>>::err(stmt.error());
    }
    std::vector<LibraryItem> items;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<LibraryItem>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        items.push_back(read_library_item(stmt.value()));
    }
    return Result<std::vector<LibraryItem>>::ok(std::move(items));
}

Result<std::vector<LibraryItem>> SqliteLibraryRepository::list_by_media_type(MediaType type) {
    auto stmt = db_.prepare(std::string("SELECT ") + kLibrarySelectCols +
                            " FROM library_items WHERE media_type = ?1 ORDER BY title COLLATE "
                            "NOCASE ASC, id ASC;");
    if (!stmt) {
        return Result<std::vector<LibraryItem>>::err(stmt.error());
    }
    if (auto r = stmt.value().bind_text(1, to_string(type)); !r) {
        return Result<std::vector<LibraryItem>>::err(r.error());
    }
    std::vector<LibraryItem> items;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<LibraryItem>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        items.push_back(read_library_item(stmt.value()));
    }
    return Result<std::vector<LibraryItem>>::ok(std::move(items));
}

Result<std::vector<LibraryItem>> SqliteLibraryRepository::list_by_series(
    std::string_view series_key) {
    auto stmt = db_.prepare(std::string("SELECT ") + kLibrarySelectCols +
                            " FROM library_items WHERE series_key = ?1 ORDER BY title COLLATE "
                            "NOCASE ASC, id ASC;");
    if (!stmt) {
        return Result<std::vector<LibraryItem>>::err(stmt.error());
    }
    if (auto r = stmt.value().bind_text(1, series_key); !r) {
        return Result<std::vector<LibraryItem>>::err(r.error());
    }
    std::vector<LibraryItem> items;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<LibraryItem>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        items.push_back(read_library_item(stmt.value()));
    }
    return Result<std::vector<LibraryItem>>::ok(std::move(items));
}

Result<void> SqliteLibraryRepository::update_cover(std::int64_t id, std::string_view cover_path) {
    auto stmt = db_.prepare(
        "UPDATE library_items SET cover_path = ?1, updated_at = ?2 WHERE id = ?3;");
    if (!stmt) {
        return Result<void>::err(stmt.error());
    }
    if (auto r = stmt.value().bind_text(1, cover_path); !r) return r;
    if (auto r = stmt.value().bind_int64(2, current_unix_timestamp()); !r) return r;
    if (auto r = stmt.value().bind_int64(3, id); !r) return r;
    if (auto step = stmt.value().step(); !step) return Result<void>::err(step.error());
    if (db_.changes() == 0) {
        return Result<void>::err(ErrorCode::NotFound, "Library item not found");
    }
    return Result<void>::ok();
}

Result<bool> SqliteLibraryRepository::remove(std::int64_t id) {
    auto stmt = db_.prepare("DELETE FROM library_items WHERE id = ?1;");
    if (!stmt) return Result<bool>::err(stmt.error());
    if (auto r = stmt.value().bind_int64(1, id); !r) return Result<bool>::err(r.error());
    if (auto step = stmt.value().step(); !step) return Result<bool>::err(step.error());
    return Result<bool>::ok(db_.changes() > 0);
}

Result<bool> SqliteLibraryRepository::remove_by_source_path(std::string_view source_path) {
    auto stmt = db_.prepare("DELETE FROM library_items WHERE source_path = ?1;");
    if (!stmt) return Result<bool>::err(stmt.error());
    if (auto r = stmt.value().bind_text(1, source_path); !r) return Result<bool>::err(r.error());
    if (auto step = stmt.value().step(); !step) return Result<bool>::err(step.error());
    return Result<bool>::ok(db_.changes() > 0);
}

// -------------------- SqliteProgressRepository --------------------

Result<void> SqliteProgressRepository::save(const ReadingProgress& progress) {
    const std::int64_t ts =
        progress.last_read_at != 0 ? progress.last_read_at : current_unix_timestamp();

    auto stmt = db_.prepare(R"SQL(
INSERT INTO reading_progress (
    item_id, chapter_index, page_index, position_seconds,
    total_pages, total_seconds, percent_complete, last_read_at
) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)
ON CONFLICT(item_id) DO UPDATE SET
    chapter_index = excluded.chapter_index,
    page_index = excluded.page_index,
    position_seconds = excluded.position_seconds,
    total_pages = excluded.total_pages,
    total_seconds = excluded.total_seconds,
    percent_complete = excluded.percent_complete,
    last_read_at = excluded.last_read_at;
)SQL");
    if (!stmt) return Result<void>::err(stmt.error());

    auto& s = stmt.value();
    if (auto r = s.bind_int64(1, progress.item_id); !r) return r;
    if (auto r = s.bind_int(2, progress.chapter_index); !r) return r;
    if (auto r = s.bind_int(3, progress.page_index); !r) return r;
    if (auto r = s.bind_double(4, progress.position_seconds); !r) return r;
    if (auto r = s.bind_int(5, progress.total_pages); !r) return r;
    if (auto r = s.bind_double(6, progress.total_seconds); !r) return r;
    if (auto r = s.bind_double(7, progress.percent_complete); !r) return r;
    if (auto r = s.bind_int64(8, ts); !r) return r;

    if (auto step = s.step(); !step) return Result<void>::err(step.error());
    return Result<void>::ok();
}

Result<std::optional<ReadingProgress>> SqliteProgressRepository::find_by_item_id(
    std::int64_t item_id) {
    auto stmt = db_.prepare(
        "SELECT item_id, chapter_index, page_index, position_seconds, total_pages, "
        "total_seconds, percent_complete, last_read_at FROM reading_progress WHERE item_id = ?1;");
    if (!stmt) return Result<std::optional<ReadingProgress>>::err(stmt.error());
    if (auto r = stmt.value().bind_int64(1, item_id); !r) {
        return Result<std::optional<ReadingProgress>>::err(r.error());
    }
    auto step = stmt.value().step();
    if (!step) return Result<std::optional<ReadingProgress>>::err(step.error());
    if (step.value() == StepStatus::Row) {
        return Result<std::optional<ReadingProgress>>::ok(read_progress(stmt.value()));
    }
    return Result<std::optional<ReadingProgress>>::ok(std::nullopt);
}

Result<std::vector<ReadingProgress>> SqliteProgressRepository::list_recently_read(int limit) {
    auto stmt = db_.prepare(
        "SELECT item_id, chapter_index, page_index, position_seconds, total_pages, "
        "total_seconds, percent_complete, last_read_at FROM reading_progress "
        "ORDER BY last_read_at DESC LIMIT ?1;");
    if (!stmt) return Result<std::vector<ReadingProgress>>::err(stmt.error());
    if (auto r = stmt.value().bind_int(1, limit); !r) {
        return Result<std::vector<ReadingProgress>>::err(r.error());
    }
    std::vector<ReadingProgress> out;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<ReadingProgress>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        out.push_back(read_progress(stmt.value()));
    }
    return Result<std::vector<ReadingProgress>>::ok(std::move(out));
}

Result<bool> SqliteProgressRepository::remove(std::int64_t item_id) {
    auto stmt = db_.prepare("DELETE FROM reading_progress WHERE item_id = ?1;");
    if (!stmt) return Result<bool>::err(stmt.error());
    if (auto r = stmt.value().bind_int64(1, item_id); !r) return Result<bool>::err(r.error());
    if (auto step = stmt.value().step(); !step) return Result<bool>::err(step.error());
    return Result<bool>::ok(db_.changes() > 0);
}

// -------------------- SqliteBookmarkRepository --------------------

Result<Bookmark> SqliteBookmarkRepository::add(Bookmark bookmark) {
    if (bookmark.created_at == 0) {
        bookmark.created_at = current_unix_timestamp();
    }
    auto stmt = db_.prepare(R"SQL(
INSERT INTO bookmarks (
    item_id, chapter_index, page_index, position_seconds, label, note, created_at
) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7);
)SQL");
    if (!stmt) return Result<Bookmark>::err(stmt.error());

    auto& s = stmt.value();
    if (auto r = s.bind_int64(1, bookmark.item_id); !r) return Result<Bookmark>::err(r.error());
    if (auto r = s.bind_int(2, bookmark.chapter_index); !r) return Result<Bookmark>::err(r.error());
    if (auto r = s.bind_int(3, bookmark.page_index); !r) return Result<Bookmark>::err(r.error());
    if (auto r = s.bind_double(4, bookmark.position_seconds); !r)
        return Result<Bookmark>::err(r.error());
    if (auto r = s.bind_text(5, bookmark.label); !r) return Result<Bookmark>::err(r.error());
    if (auto r = s.bind_text(6, bookmark.note); !r) return Result<Bookmark>::err(r.error());
    if (auto r = s.bind_int64(7, bookmark.created_at); !r) return Result<Bookmark>::err(r.error());

    if (auto step = s.step(); !step) return Result<Bookmark>::err(step.error());
    bookmark.id = db_.last_insert_rowid();
    return Result<Bookmark>::ok(std::move(bookmark));
}

Result<std::vector<Bookmark>> SqliteBookmarkRepository::list_by_item(std::int64_t item_id) {
    auto stmt = db_.prepare(
        "SELECT id, item_id, chapter_index, page_index, position_seconds, label, note, created_at "
        "FROM bookmarks WHERE item_id = ?1 ORDER BY created_at DESC, id DESC;");
    if (!stmt) return Result<std::vector<Bookmark>>::err(stmt.error());
    if (auto r = stmt.value().bind_int64(1, item_id); !r) {
        return Result<std::vector<Bookmark>>::err(r.error());
    }
    std::vector<Bookmark> out;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<Bookmark>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        out.push_back(read_bookmark(stmt.value()));
    }
    return Result<std::vector<Bookmark>>::ok(std::move(out));
}

Result<std::vector<Bookmark>> SqliteBookmarkRepository::list_all() {
    auto stmt = db_.prepare(
        "SELECT id, item_id, chapter_index, page_index, position_seconds, label, note, created_at "
        "FROM bookmarks ORDER BY created_at DESC, id DESC;");
    if (!stmt) return Result<std::vector<Bookmark>>::err(stmt.error());
    std::vector<Bookmark> out;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<Bookmark>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        out.push_back(read_bookmark(stmt.value()));
    }
    return Result<std::vector<Bookmark>>::ok(std::move(out));
}

Result<bool> SqliteBookmarkRepository::remove(std::int64_t bookmark_id) {
    auto stmt = db_.prepare("DELETE FROM bookmarks WHERE id = ?1;");
    if (!stmt) return Result<bool>::err(stmt.error());
    if (auto r = stmt.value().bind_int64(1, bookmark_id); !r) return Result<bool>::err(r.error());
    if (auto step = stmt.value().step(); !step) return Result<bool>::err(step.error());
    return Result<bool>::ok(db_.changes() > 0);
}

// -------------------- SqliteTranslationCacheRepository --------------------

Result<TranslationCacheEntry> SqliteTranslationCacheRepository::put(TranslationCacheEntry entry) {
    if (entry.source_hash.empty() || entry.source_lang.empty() || entry.target_lang.empty()) {
        return Result<TranslationCacheEntry>::err(
            ErrorCode::InvalidArgument,
            "source_hash, source_lang, and target_lang must not be empty");
    }
    if (entry.created_at == 0) {
        entry.created_at = current_unix_timestamp();
    }

    auto stmt = db_.prepare(R"SQL(
INSERT INTO translation_cache (
    source_hash, source_text, translated_text, explanation,
    source_lang, target_lang, provider, model, context_hash, created_at
) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10)
ON CONFLICT(source_hash, source_lang, target_lang, context_hash) DO UPDATE SET
    source_text = excluded.source_text,
    translated_text = excluded.translated_text,
    explanation = excluded.explanation,
    provider = excluded.provider,
    model = excluded.model,
    created_at = excluded.created_at;
)SQL");
    if (!stmt) return Result<TranslationCacheEntry>::err(stmt.error());

    auto& s = stmt.value();
    if (auto r = s.bind_text(1, entry.source_hash); !r)
        return Result<TranslationCacheEntry>::err(r.error());
    if (auto r = s.bind_text(2, entry.source_text); !r)
        return Result<TranslationCacheEntry>::err(r.error());
    if (auto r = s.bind_text(3, entry.translated_text); !r)
        return Result<TranslationCacheEntry>::err(r.error());
    if (auto r = s.bind_text(4, entry.explanation); !r)
        return Result<TranslationCacheEntry>::err(r.error());
    if (auto r = s.bind_text(5, entry.source_lang); !r)
        return Result<TranslationCacheEntry>::err(r.error());
    if (auto r = s.bind_text(6, entry.target_lang); !r)
        return Result<TranslationCacheEntry>::err(r.error());
    if (auto r = s.bind_text(7, entry.provider); !r)
        return Result<TranslationCacheEntry>::err(r.error());
    if (auto r = s.bind_text(8, entry.model); !r)
        return Result<TranslationCacheEntry>::err(r.error());
    if (auto r = s.bind_text(9, entry.context_hash); !r)
        return Result<TranslationCacheEntry>::err(r.error());
    if (auto r = s.bind_int64(10, entry.created_at); !r)
        return Result<TranslationCacheEntry>::err(r.error());

    if (auto step = s.step(); !step) return Result<TranslationCacheEntry>::err(step.error());

    auto loaded = find(entry.source_hash, entry.source_lang, entry.target_lang, entry.context_hash);
    if (!loaded) return Result<TranslationCacheEntry>::err(loaded.error());
    if (!loaded.value().has_value()) {
        return Result<TranslationCacheEntry>::err(ErrorCode::InternalError,
                                                  "Cached translation could not be reloaded");
    }
    return Result<TranslationCacheEntry>::ok(std::move(*loaded.value()));
}

Result<std::optional<TranslationCacheEntry>> SqliteTranslationCacheRepository::find(
    std::string_view source_hash,
    std::string_view source_lang,
    std::string_view target_lang,
    std::string_view context_hash) {
    auto stmt = db_.prepare(
        "SELECT id, source_hash, source_text, translated_text, explanation, "
        "source_lang, target_lang, provider, model, context_hash, created_at "
        "FROM translation_cache "
        "WHERE source_hash = ?1 AND source_lang = ?2 AND target_lang = ?3 AND context_hash = ?4;");
    if (!stmt) return Result<std::optional<TranslationCacheEntry>>::err(stmt.error());

    auto& s = stmt.value();
    if (auto r = s.bind_text(1, source_hash); !r)
        return Result<std::optional<TranslationCacheEntry>>::err(r.error());
    if (auto r = s.bind_text(2, source_lang); !r)
        return Result<std::optional<TranslationCacheEntry>>::err(r.error());
    if (auto r = s.bind_text(3, target_lang); !r)
        return Result<std::optional<TranslationCacheEntry>>::err(r.error());
    if (auto r = s.bind_text(4, context_hash); !r)
        return Result<std::optional<TranslationCacheEntry>>::err(r.error());

    auto step = s.step();
    if (!step) return Result<std::optional<TranslationCacheEntry>>::err(step.error());
    if (step.value() == StepStatus::Row) {
        return Result<std::optional<TranslationCacheEntry>>::ok(read_translation_entry(s));
    }
    return Result<std::optional<TranslationCacheEntry>>::ok(std::nullopt);
}

Result<std::int64_t> SqliteTranslationCacheRepository::count() {
    auto stmt = db_.prepare("SELECT COUNT(*) FROM translation_cache;");
    if (!stmt) return Result<std::int64_t>::err(stmt.error());
    auto step = stmt.value().step();
    if (!step) return Result<std::int64_t>::err(step.error());
    return Result<std::int64_t>::ok(stmt.value().column_int64(0));
}

Result<void> SqliteTranslationCacheRepository::clear() {
    return db_.execute("DELETE FROM translation_cache;");
}

// -------------------- SqliteStatsRepository --------------------

Result<ReadingSessionStat> SqliteStatsRepository::record_session(ReadingSessionStat stat) {
    if (stat.started_at == 0) {
        stat.started_at = current_unix_timestamp();
    }
    if (stat.ended_at == 0) {
        stat.ended_at = stat.started_at + stat.duration_seconds;
    }
    auto stmt = db_.prepare(R"SQL(
INSERT INTO reading_stats (
    item_id, media_type, started_at, ended_at, duration_seconds, pages_read, words_translated
) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7);
)SQL");
    if (!stmt) return Result<ReadingSessionStat>::err(stmt.error());

    auto& s = stmt.value();
    if (auto r = s.bind_optional_int64(1, stat.item_id); !r)
        return Result<ReadingSessionStat>::err(r.error());
    if (auto r = s.bind_text(2, to_string(stat.media_type)); !r)
        return Result<ReadingSessionStat>::err(r.error());
    if (auto r = s.bind_int64(3, stat.started_at); !r)
        return Result<ReadingSessionStat>::err(r.error());
    if (auto r = s.bind_int64(4, stat.ended_at); !r)
        return Result<ReadingSessionStat>::err(r.error());
    if (auto r = s.bind_int64(5, stat.duration_seconds); !r)
        return Result<ReadingSessionStat>::err(r.error());
    if (auto r = s.bind_int(6, stat.pages_read); !r)
        return Result<ReadingSessionStat>::err(r.error());
    if (auto r = s.bind_int(7, stat.words_translated); !r)
        return Result<ReadingSessionStat>::err(r.error());

    if (auto step = s.step(); !step) return Result<ReadingSessionStat>::err(step.error());
    stat.id = db_.last_insert_rowid();
    return Result<ReadingSessionStat>::ok(std::move(stat));
}

Result<std::vector<ReadingSessionStat>> SqliteStatsRepository::list_sessions(
    std::optional<std::int64_t> item_id,
    int limit) {
    std::string sql =
        "SELECT id, item_id, media_type, started_at, ended_at, duration_seconds, "
        "pages_read, words_translated FROM reading_stats ";
    if (item_id.has_value()) {
        sql += "WHERE item_id = ?1 ORDER BY started_at DESC, id DESC LIMIT ?2;";
    } else {
        sql += "ORDER BY started_at DESC, id DESC LIMIT ?1;";
    }

    auto stmt = db_.prepare(sql);
    if (!stmt) return Result<std::vector<ReadingSessionStat>>::err(stmt.error());

    if (item_id.has_value()) {
        if (auto r = stmt.value().bind_int64(1, *item_id); !r)
            return Result<std::vector<ReadingSessionStat>>::err(r.error());
        if (auto r = stmt.value().bind_int(2, limit); !r)
            return Result<std::vector<ReadingSessionStat>>::err(r.error());
    } else {
        if (auto r = stmt.value().bind_int(1, limit); !r)
            return Result<std::vector<ReadingSessionStat>>::err(r.error());
    }

    std::vector<ReadingSessionStat> out;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<ReadingSessionStat>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        out.push_back(read_session_stat(stmt.value()));
    }
    return Result<std::vector<ReadingSessionStat>>::ok(std::move(out));
}

Result<StatsSummary> SqliteStatsRepository::summarize(std::optional<std::int64_t> since_unix) {
    std::string sql =
        "SELECT COUNT(*), COALESCE(SUM(duration_seconds), 0), "
        "COALESCE(SUM(pages_read), 0), COALESCE(SUM(words_translated), 0) "
        "FROM reading_stats";
    if (since_unix.has_value()) {
        sql += " WHERE started_at >= ?1";
    }
    sql += ";";

    auto stmt = db_.prepare(sql);
    if (!stmt) return Result<StatsSummary>::err(stmt.error());
    if (since_unix.has_value()) {
        if (auto r = stmt.value().bind_int64(1, *since_unix); !r)
            return Result<StatsSummary>::err(r.error());
    }
    auto step = stmt.value().step();
    if (!step) return Result<StatsSummary>::err(step.error());

    StatsSummary summary;
    if (step.value() == StepStatus::Row) {
        summary.total_sessions = stmt.value().column_int64(0);
        summary.total_duration_seconds = stmt.value().column_int64(1);
        summary.total_pages_read = stmt.value().column_int64(2);
        summary.total_words_translated = stmt.value().column_int64(3);
    }
    return Result<StatsSummary>::ok(summary);
}

// -------------------- SqliteSeriesContextRepository --------------------

Result<SeriesContext> SqliteSeriesContextRepository::upsert(SeriesContext context) {
    if (context.series_key.empty()) {
        return Result<SeriesContext>::err(ErrorCode::InvalidArgument,
                                          "series_key cannot be empty");
    }
    if (context.glossary_json.empty()) {
        context.glossary_json = "{}";
    }
    context.updated_at = current_unix_timestamp();

    auto stmt = db_.prepare(R"SQL(
INSERT INTO series_contexts (
    series_key, title, synopsis, characters, tone, glossary_json, updated_at
) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7)
ON CONFLICT(series_key) DO UPDATE SET
    title = excluded.title,
    synopsis = excluded.synopsis,
    characters = excluded.characters,
    tone = excluded.tone,
    glossary_json = excluded.glossary_json,
    updated_at = excluded.updated_at;
)SQL");
    if (!stmt) return Result<SeriesContext>::err(stmt.error());

    auto& s = stmt.value();
    if (auto r = s.bind_text(1, context.series_key); !r)
        return Result<SeriesContext>::err(r.error());
    if (auto r = s.bind_text(2, context.title); !r) return Result<SeriesContext>::err(r.error());
    if (auto r = s.bind_text(3, context.synopsis); !r)
        return Result<SeriesContext>::err(r.error());
    if (auto r = s.bind_text(4, context.characters); !r)
        return Result<SeriesContext>::err(r.error());
    if (auto r = s.bind_text(5, context.tone); !r) return Result<SeriesContext>::err(r.error());
    if (auto r = s.bind_text(6, context.glossary_json); !r)
        return Result<SeriesContext>::err(r.error());
    if (auto r = s.bind_int64(7, context.updated_at); !r)
        return Result<SeriesContext>::err(r.error());

    if (auto step = s.step(); !step) return Result<SeriesContext>::err(step.error());
    return Result<SeriesContext>::ok(std::move(context));
}

Result<std::optional<SeriesContext>> SqliteSeriesContextRepository::find(
    std::string_view series_key) {
    auto stmt = db_.prepare(
        "SELECT series_key, title, synopsis, characters, tone, glossary_json, updated_at "
        "FROM series_contexts WHERE series_key = ?1;");
    if (!stmt) return Result<std::optional<SeriesContext>>::err(stmt.error());
    if (auto r = stmt.value().bind_text(1, series_key); !r) {
        return Result<std::optional<SeriesContext>>::err(r.error());
    }
    auto step = stmt.value().step();
    if (!step) return Result<std::optional<SeriesContext>>::err(step.error());
    if (step.value() == StepStatus::Row) {
        return Result<std::optional<SeriesContext>>::ok(read_series_context(stmt.value()));
    }
    return Result<std::optional<SeriesContext>>::ok(std::nullopt);
}

Result<std::vector<SeriesContext>> SqliteSeriesContextRepository::list_all() {
    auto stmt = db_.prepare(
        "SELECT series_key, title, synopsis, characters, tone, glossary_json, updated_at "
        "FROM series_contexts ORDER BY title COLLATE NOCASE ASC;");
    if (!stmt) return Result<std::vector<SeriesContext>>::err(stmt.error());
    std::vector<SeriesContext> out;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<SeriesContext>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        out.push_back(read_series_context(stmt.value()));
    }
    return Result<std::vector<SeriesContext>>::ok(std::move(out));
}

Result<bool> SqliteSeriesContextRepository::remove(std::string_view series_key) {
    auto stmt = db_.prepare("DELETE FROM series_contexts WHERE series_key = ?1;");
    if (!stmt) return Result<bool>::err(stmt.error());
    if (auto r = stmt.value().bind_text(1, series_key); !r) return Result<bool>::err(r.error());
    if (auto step = stmt.value().step(); !step) return Result<bool>::err(step.error());
    return Result<bool>::ok(db_.changes() > 0);
}

// -------------------- SqliteWatchedFolderRepository --------------------

Result<WatchedFolder> SqliteWatchedFolderRepository::upsert(WatchedFolder folder) {
    if (folder.path.empty()) {
        return Result<WatchedFolder>::err(ErrorCode::InvalidArgument,
                                          "WatchedFolder.path cannot be empty");
    }
    auto stmt = db_.prepare(R"SQL(
INSERT INTO watched_folders (path, recursive, enabled, last_scanned_at)
VALUES (?1, ?2, ?3, ?4)
ON CONFLICT(path) DO UPDATE SET
    recursive = excluded.recursive,
    enabled = excluded.enabled,
    last_scanned_at = CASE WHEN excluded.last_scanned_at > 0 THEN excluded.last_scanned_at ELSE watched_folders.last_scanned_at END;
)SQL");
    if (!stmt) return Result<WatchedFolder>::err(stmt.error());

    auto& s = stmt.value();
    if (auto r = s.bind_text(1, folder.path); !r) return Result<WatchedFolder>::err(r.error());
    if (auto r = s.bind_int(2, folder.recursive ? 1 : 0); !r)
        return Result<WatchedFolder>::err(r.error());
    if (auto r = s.bind_int(3, folder.enabled ? 1 : 0); !r)
        return Result<WatchedFolder>::err(r.error());
    if (auto r = s.bind_int64(4, folder.last_scanned_at); !r)
        return Result<WatchedFolder>::err(r.error());

    if (auto step = s.step(); !step) return Result<WatchedFolder>::err(step.error());

    auto find_stmt = db_.prepare(
        "SELECT id, path, recursive, enabled, last_scanned_at FROM watched_folders WHERE path = ?1;");
    if (!find_stmt) return Result<WatchedFolder>::err(find_stmt.error());
    if (auto r = find_stmt.value().bind_text(1, folder.path); !r)
        return Result<WatchedFolder>::err(r.error());
    auto fstep = find_stmt.value().step();
    if (!fstep) return Result<WatchedFolder>::err(fstep.error());
    return Result<WatchedFolder>::ok(read_watched_folder(find_stmt.value()));
}

Result<std::vector<WatchedFolder>> SqliteWatchedFolderRepository::list_all() {
    auto stmt = db_.prepare(
        "SELECT id, path, recursive, enabled, last_scanned_at FROM watched_folders ORDER BY path ASC;");
    if (!stmt) return Result<std::vector<WatchedFolder>>::err(stmt.error());
    std::vector<WatchedFolder> out;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<WatchedFolder>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        out.push_back(read_watched_folder(stmt.value()));
    }
    return Result<std::vector<WatchedFolder>>::ok(std::move(out));
}

Result<std::vector<WatchedFolder>> SqliteWatchedFolderRepository::list_enabled() {
    auto stmt = db_.prepare(
        "SELECT id, path, recursive, enabled, last_scanned_at FROM watched_folders "
        "WHERE enabled = 1 ORDER BY path ASC;");
    if (!stmt) return Result<std::vector<WatchedFolder>>::err(stmt.error());
    std::vector<WatchedFolder> out;
    while (true) {
        auto step = stmt.value().step();
        if (!step) return Result<std::vector<WatchedFolder>>::err(step.error());
        if (step.value() == StepStatus::Done) break;
        out.push_back(read_watched_folder(stmt.value()));
    }
    return Result<std::vector<WatchedFolder>>::ok(std::move(out));
}

Result<void> SqliteWatchedFolderRepository::mark_scanned(std::string_view path,
                                                         std::int64_t timestamp) {
    auto stmt = db_.prepare("UPDATE watched_folders SET last_scanned_at = ?1 WHERE path = ?2;");
    if (!stmt) return Result<void>::err(stmt.error());
    if (auto r = stmt.value().bind_int64(1, timestamp); !r) return r;
    if (auto r = stmt.value().bind_text(2, path); !r) return r;
    if (auto step = stmt.value().step(); !step) return Result<void>::err(step.error());
    return Result<void>::ok();
}

Result<bool> SqliteWatchedFolderRepository::remove_by_path(std::string_view path) {
    auto stmt = db_.prepare("DELETE FROM watched_folders WHERE path = ?1;");
    if (!stmt) return Result<bool>::err(stmt.error());
    if (auto r = stmt.value().bind_text(1, path); !r) return Result<bool>::err(r.error());
    if (auto step = stmt.value().step(); !step) return Result<bool>::err(step.error());
    return Result<bool>::ok(db_.changes() > 0);
}

}  // namespace wakaru::db
