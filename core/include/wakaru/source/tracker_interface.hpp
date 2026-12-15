#pragma once

#include "wakaru/core/result.hpp"
#include "wakaru/net/http_client.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wakaru::source {

struct TrackerMediaInfo {
    std::string tracker_id;
    std::string media_id;
    std::string title;
    std::string native_title;
    std::string status;
    std::string cover_url;
    std::optional<int> chapters;
    std::optional<int> volumes;
    double score = 0.0;
};

struct ChapterUpdateStatus {
    std::string tracker_id;
    std::string media_id;
    std::string title;
    int local_chapter = 0;
    std::optional<int> latest_chapter;
    bool has_new_chapters = false;
    int new_chapter_count = 0;
};

class ITracker {
public:
    virtual ~ITracker() = default;

    [[nodiscard]] virtual std::string_view tracker_id() const noexcept = 0;

    [[nodiscard]] virtual Result<std::vector<TrackerMediaInfo>> search_manga(
        std::string_view query,
        int limit = 10) const = 0;

    [[nodiscard]] virtual Result<TrackerMediaInfo> get_manga_by_id(
        std::string_view media_id) const = 0;

    [[nodiscard]] virtual Result<ChapterUpdateStatus> check_new_chapters(
        std::string_view media_id,
        int local_latest_chapter) const = 0;
};

// AniList GraphQL public API tracker (no OAuth required for read-only metadata/tracking).
class AniListTracker final : public ITracker {
public:
    explicit AniListTracker(const net::IHttpClient& http_client,
                            std::string endpoint_url = "https://graphql.anilist.co",
                            long timeout_ms = 30000,
                            std::string access_token = {});

    [[nodiscard]] std::string_view tracker_id() const noexcept override { return "anilist"; }

    [[nodiscard]] Result<std::vector<TrackerMediaInfo>> search_manga(
        std::string_view query,
        int limit = 10) const override;

    [[nodiscard]] Result<TrackerMediaInfo> get_manga_by_id(
        std::string_view media_id) const override;

    [[nodiscard]] Result<ChapterUpdateStatus> check_new_chapters(
        std::string_view media_id,
        int local_latest_chapter) const override;

private:
    const net::IHttpClient& http_client_;
    std::string endpoint_url_;
    long timeout_ms_;
    std::string access_token_;
};

// MyAnimeList tracker supporting official MAL v2 (with client_id / OAuth token)
// and zero-key Jikan v4 public API fallback.
struct MalTrackerConfig {
    std::string client_id;     // Optional MAL v2 X-MAL-CLIENT-ID
    std::string access_token;  // Optional MAL v2 OAuth Bearer token
    std::string mal_api_base = "https://api.myanimelist.net/v2";
    std::string jikan_api_base = "https://api.jikan.moe/v4";
    long timeout_ms = 30000;
};

class MalTracker final : public ITracker {
public:
    MalTracker(const net::IHttpClient& http_client, MalTrackerConfig config = {});

    [[nodiscard]] std::string_view tracker_id() const noexcept override { return "mal"; }

    [[nodiscard]] Result<std::vector<TrackerMediaInfo>> search_manga(
        std::string_view query,
        int limit = 10) const override;

    [[nodiscard]] Result<TrackerMediaInfo> get_manga_by_id(
        std::string_view media_id) const override;

    [[nodiscard]] Result<ChapterUpdateStatus> check_new_chapters(
        std::string_view media_id,
        int local_latest_chapter) const override;

private:
    const net::IHttpClient& http_client_;
    MalTrackerConfig config_;
};

}  // namespace wakaru::source
