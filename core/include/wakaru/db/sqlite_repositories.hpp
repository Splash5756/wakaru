#pragma once

#include "wakaru/db/repositories.hpp"
#include "wakaru/db/sqlite_database.hpp"

namespace wakaru::db {

class SqliteLibraryRepository final : public ILibraryRepository {
public:
    explicit SqliteLibraryRepository(SqliteDatabase& db) noexcept : db_(db) {}

    [[nodiscard]] Result<LibraryItem> upsert(LibraryItem item) override;
    [[nodiscard]] Result<std::optional<LibraryItem>> find_by_id(std::int64_t id) override;
    [[nodiscard]] Result<std::optional<LibraryItem>> find_by_source_path(
        std::string_view source_path) override;
    [[nodiscard]] Result<std::vector<LibraryItem>> list_all() override;
    [[nodiscard]] Result<std::vector<LibraryItem>> list_by_media_type(MediaType type) override;
    [[nodiscard]] Result<std::vector<LibraryItem>> list_by_series(
        std::string_view series_key) override;
    [[nodiscard]] Result<void> update_cover(std::int64_t id,
                                            std::string_view cover_path) override;
    [[nodiscard]] Result<bool> remove(std::int64_t id) override;
    [[nodiscard]] Result<bool> remove_by_source_path(std::string_view source_path) override;

private:
    SqliteDatabase& db_;
};

class SqliteProgressRepository final : public IProgressRepository {
public:
    explicit SqliteProgressRepository(SqliteDatabase& db) noexcept : db_(db) {}

    [[nodiscard]] Result<void> save(const ReadingProgress& progress) override;
    [[nodiscard]] Result<std::optional<ReadingProgress>> find_by_item_id(
        std::int64_t item_id) override;
    [[nodiscard]] Result<std::vector<ReadingProgress>> list_recently_read(int limit = 20) override;
    [[nodiscard]] Result<bool> remove(std::int64_t item_id) override;

private:
    SqliteDatabase& db_;
};

class SqliteBookmarkRepository final : public IBookmarkRepository {
public:
    explicit SqliteBookmarkRepository(SqliteDatabase& db) noexcept : db_(db) {}

    [[nodiscard]] Result<Bookmark> add(Bookmark bookmark) override;
    [[nodiscard]] Result<std::vector<Bookmark>> list_by_item(std::int64_t item_id) override;
    [[nodiscard]] Result<std::vector<Bookmark>> list_all() override;
    [[nodiscard]] Result<bool> remove(std::int64_t bookmark_id) override;

private:
    SqliteDatabase& db_;
};

class SqliteTranslationCacheRepository final : public ITranslationCacheRepository {
public:
    explicit SqliteTranslationCacheRepository(SqliteDatabase& db) noexcept : db_(db) {}

    [[nodiscard]] Result<TranslationCacheEntry> put(TranslationCacheEntry entry) override;
    [[nodiscard]] Result<std::optional<TranslationCacheEntry>> find(
        std::string_view source_hash,
        std::string_view source_lang,
        std::string_view target_lang,
        std::string_view context_hash) override;
    [[nodiscard]] Result<std::int64_t> count() override;
    [[nodiscard]] Result<void> clear() override;

private:
    SqliteDatabase& db_;
};

class SqliteStatsRepository final : public IStatsRepository {
public:
    explicit SqliteStatsRepository(SqliteDatabase& db) noexcept : db_(db) {}

    [[nodiscard]] Result<ReadingSessionStat> record_session(ReadingSessionStat stat) override;
    [[nodiscard]] Result<std::vector<ReadingSessionStat>> list_sessions(
        std::optional<std::int64_t> item_id = std::nullopt,
        int limit = 100) override;
    [[nodiscard]] Result<StatsSummary> summarize(
        std::optional<std::int64_t> since_unix = std::nullopt) override;

private:
    SqliteDatabase& db_;
};

class SqliteSeriesContextRepository final : public ISeriesContextRepository {
public:
    explicit SqliteSeriesContextRepository(SqliteDatabase& db) noexcept : db_(db) {}

    [[nodiscard]] Result<SeriesContext> upsert(SeriesContext context) override;
    [[nodiscard]] Result<std::optional<SeriesContext>> find(std::string_view series_key) override;
    [[nodiscard]] Result<std::vector<SeriesContext>> list_all() override;
    [[nodiscard]] Result<bool> remove(std::string_view series_key) override;

private:
    SqliteDatabase& db_;
};

class SqliteWatchedFolderRepository final : public IWatchedFolderRepository {
public:
    explicit SqliteWatchedFolderRepository(SqliteDatabase& db) noexcept : db_(db) {}

    [[nodiscard]] Result<WatchedFolder> upsert(WatchedFolder folder) override;
    [[nodiscard]] Result<std::vector<WatchedFolder>> list_all() override;
    [[nodiscard]] Result<std::vector<WatchedFolder>> list_enabled() override;
    [[nodiscard]] Result<void> mark_scanned(std::string_view path,
                                            std::int64_t timestamp) override;
    [[nodiscard]] Result<bool> remove_by_path(std::string_view path) override;

private:
    SqliteDatabase& db_;
};

}  // namespace wakaru::db
