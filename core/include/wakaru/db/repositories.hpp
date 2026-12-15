#pragma once

#include "wakaru/core/result.hpp"
#include "wakaru/core/types.hpp"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace wakaru::db {

class ILibraryRepository {
public:
    virtual ~ILibraryRepository() = default;

    [[nodiscard]] virtual Result<LibraryItem> upsert(LibraryItem item) = 0;
    [[nodiscard]] virtual Result<std::optional<LibraryItem>> find_by_id(std::int64_t id) = 0;
    [[nodiscard]] virtual Result<std::optional<LibraryItem>> find_by_source_path(
        std::string_view source_path) = 0;
    [[nodiscard]] virtual Result<std::vector<LibraryItem>> list_all() = 0;
    [[nodiscard]] virtual Result<std::vector<LibraryItem>> list_by_media_type(MediaType type) = 0;
    [[nodiscard]] virtual Result<std::vector<LibraryItem>> list_by_series(
        std::string_view series_key) = 0;
    [[nodiscard]] virtual Result<void> update_cover(std::int64_t id,
                                                    std::string_view cover_path) = 0;
    [[nodiscard]] virtual Result<bool> remove(std::int64_t id) = 0;
    [[nodiscard]] virtual Result<bool> remove_by_source_path(std::string_view source_path) = 0;
};

class IProgressRepository {
public:
    virtual ~IProgressRepository() = default;

    [[nodiscard]] virtual Result<void> save(const ReadingProgress& progress) = 0;
    [[nodiscard]] virtual Result<std::optional<ReadingProgress>> find_by_item_id(
        std::int64_t item_id) = 0;
    [[nodiscard]] virtual Result<std::vector<ReadingProgress>> list_recently_read(
        int limit = 20) = 0;
    [[nodiscard]] virtual Result<bool> remove(std::int64_t item_id) = 0;
};

class IBookmarkRepository {
public:
    virtual ~IBookmarkRepository() = default;

    [[nodiscard]] virtual Result<Bookmark> add(Bookmark bookmark) = 0;
    [[nodiscard]] virtual Result<std::vector<Bookmark>> list_by_item(std::int64_t item_id) = 0;
    [[nodiscard]] virtual Result<std::vector<Bookmark>> list_all() = 0;
    [[nodiscard]] virtual Result<bool> remove(std::int64_t bookmark_id) = 0;
};

class ITranslationCacheRepository {
public:
    virtual ~ITranslationCacheRepository() = default;

    [[nodiscard]] virtual Result<TranslationCacheEntry> put(TranslationCacheEntry entry) = 0;
    [[nodiscard]] virtual Result<std::optional<TranslationCacheEntry>> find(
        std::string_view source_hash,
        std::string_view source_lang,
        std::string_view target_lang,
        std::string_view context_hash) = 0;
    [[nodiscard]] virtual Result<std::int64_t> count() = 0;
    [[nodiscard]] virtual Result<void> clear() = 0;
};

class IStatsRepository {
public:
    virtual ~IStatsRepository() = default;

    [[nodiscard]] virtual Result<ReadingSessionStat> record_session(ReadingSessionStat stat) = 0;
    [[nodiscard]] virtual Result<std::vector<ReadingSessionStat>> list_sessions(
        std::optional<std::int64_t> item_id = std::nullopt,
        int limit = 100) = 0;
    [[nodiscard]] virtual Result<StatsSummary> summarize(
        std::optional<std::int64_t> since_unix = std::nullopt) = 0;
};

class ISeriesContextRepository {
public:
    virtual ~ISeriesContextRepository() = default;

    [[nodiscard]] virtual Result<SeriesContext> upsert(SeriesContext context) = 0;
    [[nodiscard]] virtual Result<std::optional<SeriesContext>> find(
        std::string_view series_key) = 0;
    [[nodiscard]] virtual Result<std::vector<SeriesContext>> list_all() = 0;
    [[nodiscard]] virtual Result<bool> remove(std::string_view series_key) = 0;
};

class IWatchedFolderRepository {
public:
    virtual ~IWatchedFolderRepository() = default;

    [[nodiscard]] virtual Result<WatchedFolder> upsert(WatchedFolder folder) = 0;
    [[nodiscard]] virtual Result<std::vector<WatchedFolder>> list_all() = 0;
    [[nodiscard]] virtual Result<std::vector<WatchedFolder>> list_enabled() = 0;
    [[nodiscard]] virtual Result<void> mark_scanned(std::string_view path,
                                                    std::int64_t timestamp) = 0;
    [[nodiscard]] virtual Result<bool> remove_by_path(std::string_view path) = 0;
};

}  // namespace wakaru::db
