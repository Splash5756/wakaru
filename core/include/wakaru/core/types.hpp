#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace wakaru {

enum class MediaType {
    Unknown = 0,
    Manga,
    Book,
    Document,
    Audiobook,
};

enum class StorageMode {
    Watched = 0,
    Managed,
};

[[nodiscard]] inline std::string_view to_string(MediaType type) noexcept {
    switch (type) {
        case MediaType::Manga:
            return "manga";
        case MediaType::Book:
            return "book";
        case MediaType::Document:
            return "document";
        case MediaType::Audiobook:
            return "audiobook";
        case MediaType::Unknown:
        default:
            return "unknown";
    }
}

[[nodiscard]] inline MediaType media_type_from_string(std::string_view s) noexcept {
    if (s == "manga") return MediaType::Manga;
    if (s == "book") return MediaType::Book;
    if (s == "document") return MediaType::Document;
    if (s == "audiobook") return MediaType::Audiobook;
    return MediaType::Unknown;
}

[[nodiscard]] inline std::string_view to_string(StorageMode mode) noexcept {
    switch (mode) {
        case StorageMode::Watched:
            return "watched";
        case StorageMode::Managed:
            return "managed";
        default:
            return "watched";
    }
}

[[nodiscard]] inline StorageMode storage_mode_from_string(std::string_view s) noexcept {
    if (s == "managed") return StorageMode::Managed;
    return StorageMode::Watched;
}

[[nodiscard]] inline std::int64_t current_unix_timestamp() noexcept {
    const auto now = std::chrono::system_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
}

struct LibraryItem {
    std::int64_t id = 0;
    std::string title;
    std::string source_path;
    std::string managed_path;
    StorageMode storage_mode = StorageMode::Watched;
    MediaType media_type = MediaType::Unknown;
    std::string cover_path;
    std::string series_key;
    std::int32_t chapter_count = 0;
    std::int32_t page_count = 0;
    std::int64_t file_size = 0;
    std::int64_t source_mtime = 0;
    std::string content_hash;
    std::string metadata_json = "{}";
    std::int64_t added_at = 0;
    std::int64_t updated_at = 0;
};

struct ReadingProgress {
    std::int64_t item_id = 0;
    std::int32_t chapter_index = 0;
    std::int32_t page_index = 0;
    double position_seconds = 0.0;
    std::int32_t total_pages = 0;
    double total_seconds = 0.0;
    double percent_complete = 0.0;
    std::int64_t last_read_at = 0;
};

struct Bookmark {
    std::int64_t id = 0;
    std::int64_t item_id = 0;
    std::int32_t chapter_index = 0;
    std::int32_t page_index = 0;
    double position_seconds = 0.0;
    std::string label;
    std::string note;
    std::int64_t created_at = 0;
};

struct TranslationCacheEntry {
    std::int64_t id = 0;
    std::string source_hash;
    std::string source_text;
    std::string translated_text;
    std::string explanation;
    std::string source_lang;
    std::string target_lang;
    std::string provider;
    std::string model;
    std::string context_hash;
    std::int64_t created_at = 0;
};

struct ReadingSessionStat {
    std::int64_t id = 0;
    std::optional<std::int64_t> item_id;
    MediaType media_type = MediaType::Unknown;
    std::int64_t started_at = 0;
    std::int64_t ended_at = 0;
    std::int64_t duration_seconds = 0;
    std::int32_t pages_read = 0;
    std::int32_t words_translated = 0;
};

struct StatsSummary {
    std::int64_t total_sessions = 0;
    std::int64_t total_duration_seconds = 0;
    std::int64_t total_pages_read = 0;
    std::int64_t total_words_translated = 0;
};

struct SeriesContext {
    std::string series_key;
    std::string title;
    std::string synopsis;
    std::string characters;
    std::string tone;
    std::string glossary_json = "{}";
    std::int64_t updated_at = 0;
};

struct WatchedFolder {
    std::int64_t id = 0;
    std::string path;
    bool recursive = true;
    bool enabled = true;
    std::int64_t last_scanned_at = 0;
};

}  // namespace wakaru
