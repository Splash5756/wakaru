#include "wakaru/source/tracker_interface.hpp"

#include "wakaru/net/url_utils.hpp"

#include <nlohmann/json.hpp>

#include <cstdlib>

namespace wakaru::source {

namespace {

std::string strip_trailing_slash(std::string url) {
    while (!url.empty() && url.back() == '/') {
        url.pop_back();
    }
    return url;
}

ChapterUpdateStatus build_update_status(const TrackerMediaInfo& info, int local_latest_chapter) {
    ChapterUpdateStatus st;
    st.tracker_id = info.tracker_id;
    st.media_id = info.media_id;
    st.title = info.title;
    st.local_chapter = local_latest_chapter;
    st.latest_chapter = info.chapters;
    if (info.chapters.has_value() && *info.chapters > local_latest_chapter) {
        st.has_new_chapters = true;
        st.new_chapter_count = *info.chapters - local_latest_chapter;
    }
    return st;
}

TrackerMediaInfo parse_anilist_media(const nlohmann::json& m) {
    TrackerMediaInfo info;
    info.tracker_id = "anilist";
    if (m.contains("id") && m["id"].is_number_integer()) {
        info.media_id = std::to_string(m["id"].get<int>());
    }
    if (m.contains("title") && m["title"].is_object()) {
        const auto& t = m["title"];
        if (t.contains("english") && t["english"].is_string() && !t["english"].get<std::string>().empty()) {
            info.title = t["english"].get<std::string>();
        } else if (t.contains("romaji") && t["romaji"].is_string()) {
            info.title = t["romaji"].get<std::string>();
        }
        if (t.contains("native") && t["native"].is_string()) {
            info.native_title = t["native"].get<std::string>();
        }
    }
    if (m.contains("status") && m["status"].is_string()) {
        info.status = m["status"].get<std::string>();
    }
    if (m.contains("chapters") && m["chapters"].is_number_integer()) {
        info.chapters = m["chapters"].get<int>();
    }
    if (m.contains("volumes") && m["volumes"].is_number_integer()) {
        info.volumes = m["volumes"].get<int>();
    }
    if (m.contains("averageScore") && m["averageScore"].is_number()) {
        info.score = m["averageScore"].get<double>() / 10.0;
    }
    if (m.contains("coverImage") && m["coverImage"].is_object()) {
        const auto& cov = m["coverImage"];
        if (cov.contains("large") && cov["large"].is_string()) {
            info.cover_url = cov["large"].get<std::string>();
        }
    }
    return info;
}

TrackerMediaInfo parse_mal_v2_node(const nlohmann::json& n) {
    TrackerMediaInfo info;
    info.tracker_id = "mal";
    if (n.contains("id") && n["id"].is_number_integer()) {
        info.media_id = std::to_string(n["id"].get<int>());
    }
    info.title = n.value("title", std::string{});
    if (n.contains("alternative_titles") && n["alternative_titles"].is_object()) {
        info.native_title = n["alternative_titles"].value("ja", std::string{});
    }
    if (n.contains("status") && n["status"].is_string()) {
        info.status = n["status"].get<std::string>();
    }
    if (n.contains("num_chapters") && n["num_chapters"].is_number_integer()) {
        const int ch = n["num_chapters"].get<int>();
        if (ch > 0) info.chapters = ch;
    }
    if (n.contains("num_volumes") && n["num_volumes"].is_number_integer()) {
        const int vol = n["num_volumes"].get<int>();
        if (vol > 0) info.volumes = vol;
    }
    if (n.contains("mean") && n["mean"].is_number()) {
        info.score = n["mean"].get<double>();
    }
    if (n.contains("main_picture") && n["main_picture"].is_object()) {
        if (n["main_picture"].contains("large") && n["main_picture"]["large"].is_string()) {
            info.cover_url = n["main_picture"]["large"].get<std::string>();
        } else if (n["main_picture"].contains("medium") && n["main_picture"]["medium"].is_string()) {
            info.cover_url = n["main_picture"]["medium"].get<std::string>();
        }
    }
    return info;
}

TrackerMediaInfo parse_jikan_node(const nlohmann::json& n) {
    TrackerMediaInfo info;
    info.tracker_id = "mal";
    if (n.contains("mal_id") && n["mal_id"].is_number_integer()) {
        info.media_id = std::to_string(n["mal_id"].get<int>());
    }
    info.title = n.value("title", std::string{});
    if (n.contains("title_japanese") && n["title_japanese"].is_string()) {
        info.native_title = n["title_japanese"].get<std::string>();
    }
    if (n.contains("status") && n["status"].is_string()) {
        info.status = n["status"].get<std::string>();
    }
    if (n.contains("chapters") && n["chapters"].is_number_integer()) {
        const int ch = n["chapters"].get<int>();
        if (ch > 0) info.chapters = ch;
    }
    if (n.contains("volumes") && n["volumes"].is_number_integer()) {
        const int vol = n["volumes"].get<int>();
        if (vol > 0) info.volumes = vol;
    }
    if (n.contains("score") && n["score"].is_number()) {
        info.score = n["score"].get<double>();
    }
    if (n.contains("images") && n["images"].is_object() && n["images"].contains("jpg") &&
        n["images"]["jpg"].is_object()) {
        const auto& jpg = n["images"]["jpg"];
        if (jpg.contains("large_image_url") && jpg["large_image_url"].is_string()) {
            info.cover_url = jpg["large_image_url"].get<std::string>();
        } else if (jpg.contains("image_url") && jpg["image_url"].is_string()) {
            info.cover_url = jpg["image_url"].get<std::string>();
        }
    }
    return info;
}

}  // namespace

// -------------------- AniListTracker --------------------

AniListTracker::AniListTracker(const net::IHttpClient& http_client,
                               std::string endpoint_url,
                               long timeout_ms,
                               std::string access_token)
    : http_client_(http_client),
      endpoint_url_(std::move(endpoint_url)),
      timeout_ms_(timeout_ms),
      access_token_(std::move(access_token)) {}

Result<std::vector<TrackerMediaInfo>> AniListTracker::search_manga(std::string_view query,
                                                                   int limit) const {
    const nlohmann::json body = {
        {"query",
         "query ($search: String, $perPage: Int) { Page(page: 1, perPage: $perPage) { "
         "media(search: $search, type: MANGA) { id title { romaji english native } "
         "status chapters volumes averageScore coverImage { large } } } }"},
        {"variables", {{"search", std::string(query)}, {"perPage", limit}}},
    };

    std::map<std::string, std::string> headers = {{"Accept", "application/json"}};
    if (!access_token_.empty()) {
        headers["Authorization"] = "Bearer " + access_token_;
    }
    auto resp = http_client_.post_json(endpoint_url_, body.dump(), std::move(headers), timeout_ms_);
    if (!resp) return Result<std::vector<TrackerMediaInfo>>::err(resp.error());
    if (!resp.value().is_success()) {
        return Result<std::vector<TrackerMediaInfo>>::err(
            ErrorCode::IoError,
            "AniList search failed (HTTP " + std::to_string(resp.value().status_code) + ")");
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(resp.value().body_string());
    } catch (const std::exception& ex) {
        return Result<std::vector<TrackerMediaInfo>>::err(ErrorCode::CorruptedData, ex.what());
    }

    std::vector<TrackerMediaInfo> out;
    if (j.contains("data") && j["data"].contains("Page") && j["data"]["Page"].contains("media") &&
        j["data"]["Page"]["media"].is_array()) {
        for (const auto& m : j["data"]["Page"]["media"]) {
            if (m.is_object()) {
                out.push_back(parse_anilist_media(m));
            }
        }
    }
    return Result<std::vector<TrackerMediaInfo>>::ok(std::move(out));
}

Result<TrackerMediaInfo> AniListTracker::get_manga_by_id(std::string_view media_id) const {
    const int numeric_id = std::atoi(std::string(media_id).c_str());
    if (numeric_id <= 0) {
        return Result<TrackerMediaInfo>::err(ErrorCode::InvalidArgument,
                                             "AniList media_id must be a positive integer");
    }

    const nlohmann::json body = {
        {"query",
         "query ($id: Int) { Media(id: $id, type: MANGA) { id title { romaji english native } "
         "status chapters volumes averageScore coverImage { large } } }"},
        {"variables", {{"id", numeric_id}}},
    };

    std::map<std::string, std::string> headers = {{"Accept", "application/json"}};
    if (!access_token_.empty()) {
        headers["Authorization"] = "Bearer " + access_token_;
    }
    auto resp = http_client_.post_json(endpoint_url_, body.dump(), std::move(headers), timeout_ms_);
    if (!resp) return Result<TrackerMediaInfo>::err(resp.error());
    if (!resp.value().is_success()) {
        return Result<TrackerMediaInfo>::err(
            ErrorCode::IoError,
            "AniList get_manga failed (HTTP " + std::to_string(resp.value().status_code) + ")");
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(resp.value().body_string());
    } catch (const std::exception& ex) {
        return Result<TrackerMediaInfo>::err(ErrorCode::CorruptedData, ex.what());
    }

    if (!j.contains("data") || !j["data"].contains("Media") || !j["data"]["Media"].is_object()) {
        return Result<TrackerMediaInfo>::err(ErrorCode::NotFound, "AniList manga not found");
    }
    return Result<TrackerMediaInfo>::ok(parse_anilist_media(j["data"]["Media"]));
}

Result<ChapterUpdateStatus> AniListTracker::check_new_chapters(std::string_view media_id,
                                                               int local_latest_chapter) const {
    auto info = get_manga_by_id(media_id);
    if (!info) return Result<ChapterUpdateStatus>::err(info.error());
    return Result<ChapterUpdateStatus>::ok(build_update_status(info.value(), local_latest_chapter));
}

// -------------------- MalTracker --------------------

MalTracker::MalTracker(const net::IHttpClient& http_client, MalTrackerConfig config)
    : http_client_(http_client), config_(std::move(config)) {
    config_.mal_api_base = strip_trailing_slash(std::move(config_.mal_api_base));
    config_.jikan_api_base = strip_trailing_slash(std::move(config_.jikan_api_base));
}

Result<std::vector<TrackerMediaInfo>> MalTracker::search_manga(std::string_view query,
                                                               int limit) const {
    if (!config_.client_id.empty() || !config_.access_token.empty()) {
        const std::string url =
            config_.mal_api_base + "/manga?q=" + net::url_encode(query) +
            "&limit=" + std::to_string(limit) +
            "&fields=alternative_titles,status,num_chapters,num_volumes,mean,main_picture";
        std::map<std::string, std::string> headers = {{"Accept", "application/json"}};
        if (!config_.client_id.empty()) {
            headers["X-MAL-CLIENT-ID"] = config_.client_id;
        }
        if (!config_.access_token.empty()) {
            headers["Authorization"] = "Bearer " + config_.access_token;
        }
        auto resp = http_client_.get(url, std::move(headers), config_.timeout_ms);
        if (!resp) return Result<std::vector<TrackerMediaInfo>>::err(resp.error());
        if (!resp.value().is_success()) {
            return Result<std::vector<TrackerMediaInfo>>::err(
                ErrorCode::IoError,
                "MAL v2 search failed (HTTP " + std::to_string(resp.value().status_code) + ")");
        }

        nlohmann::json j;
        try {
            j = nlohmann::json::parse(resp.value().body_string());
        } catch (const std::exception& ex) {
            return Result<std::vector<TrackerMediaInfo>>::err(ErrorCode::CorruptedData, ex.what());
        }

        std::vector<TrackerMediaInfo> out;
        if (j.contains("data") && j["data"].is_array()) {
            for (const auto& entry : j["data"]) {
                if (entry.is_object() && entry.contains("node") && entry["node"].is_object()) {
                    out.push_back(parse_mal_v2_node(entry["node"]));
                }
            }
        }
        return Result<std::vector<TrackerMediaInfo>>::ok(std::move(out));
    }

    // Zero-key Jikan v4 fallback (prefer HTTP/1.1 & clean app User-Agent).
    net::HttpRequest req;
    req.method = net::HttpMethod::Get;
    req.url = config_.jikan_api_base + "/manga?q=" + net::url_encode(query) +
              "&limit=" + std::to_string(limit);
    req.user_agent = "Wakaru/0.4 (Desktop Reader)";
    req.headers["Accept"] = "application/json";
    req.timeout_ms = config_.timeout_ms;
    req.prefer_http1 = true;
    auto resp = http_client_.send(req);
    if (!resp) {
        return Result<std::vector<TrackerMediaInfo>>::err(
            ErrorCode::IoError,
            "MyAnimeList / Jikan did not respond (" + resp.error().message +
                "). Add a MAL Client ID or OAuth token in Settings.");
    }
    if (!resp.value().is_success()) {
        return Result<std::vector<TrackerMediaInfo>>::err(
            ErrorCode::IoError,
            "Jikan MAL search failed (HTTP " + std::to_string(resp.value().status_code) + ")");
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(resp.value().body_string());
    } catch (const std::exception& ex) {
        return Result<std::vector<TrackerMediaInfo>>::err(ErrorCode::CorruptedData, ex.what());
    }

    std::vector<TrackerMediaInfo> out;
    if (j.contains("data") && j["data"].is_array()) {
        for (const auto& entry : j["data"]) {
            if (entry.is_object()) {
                out.push_back(parse_jikan_node(entry));
            }
        }
    }
    return Result<std::vector<TrackerMediaInfo>>::ok(std::move(out));
}

Result<TrackerMediaInfo> MalTracker::get_manga_by_id(std::string_view media_id) const {
    if (media_id.empty()) {
        return Result<TrackerMediaInfo>::err(ErrorCode::InvalidArgument,
                                             "MAL media_id cannot be empty");
    }

    if (!config_.client_id.empty() || !config_.access_token.empty()) {
        const std::string url =
            config_.mal_api_base + "/manga/" + net::url_encode(media_id) +
            "?fields=alternative_titles,status,num_chapters,num_volumes,mean,main_picture";
        std::map<std::string, std::string> headers = {{"Accept", "application/json"}};
        if (!config_.client_id.empty()) {
            headers["X-MAL-CLIENT-ID"] = config_.client_id;
        }
        if (!config_.access_token.empty()) {
            headers["Authorization"] = "Bearer " + config_.access_token;
        }
        auto resp = http_client_.get(url, std::move(headers), config_.timeout_ms);
        if (!resp) return Result<TrackerMediaInfo>::err(resp.error());
        if (!resp.value().is_success()) {
            return Result<TrackerMediaInfo>::err(
                ErrorCode::IoError,
                "MAL v2 get_manga failed (HTTP " + std::to_string(resp.value().status_code) + ")");
        }

        nlohmann::json j;
        try {
            j = nlohmann::json::parse(resp.value().body_string());
        } catch (const std::exception& ex) {
            return Result<TrackerMediaInfo>::err(ErrorCode::CorruptedData, ex.what());
        }
        return Result<TrackerMediaInfo>::ok(parse_mal_v2_node(j));
    }

    net::HttpRequest req;
    req.method = net::HttpMethod::Get;
    req.url = config_.jikan_api_base + "/manga/" + net::url_encode(media_id);
    req.headers["Accept"] = "application/json";
    req.timeout_ms = config_.timeout_ms;
    req.prefer_http1 = true;
    auto resp = http_client_.send(req);
    if (!resp) return Result<TrackerMediaInfo>::err(resp.error());
    if (!resp.value().is_success()) {
        return Result<TrackerMediaInfo>::err(
            ErrorCode::IoError,
            "Jikan MAL get_manga failed (HTTP " + std::to_string(resp.value().status_code) + ")");
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(resp.value().body_string());
    } catch (const std::exception& ex) {
        return Result<TrackerMediaInfo>::err(ErrorCode::CorruptedData, ex.what());
    }
    if (!j.contains("data") || !j["data"].is_object()) {
        return Result<TrackerMediaInfo>::err(ErrorCode::NotFound, "MAL manga not found");
    }
    return Result<TrackerMediaInfo>::ok(parse_jikan_node(j["data"]));
}

Result<ChapterUpdateStatus> MalTracker::check_new_chapters(std::string_view media_id,
                                                           int local_latest_chapter) const {
    auto info = get_manga_by_id(media_id);
    if (!info) return Result<ChapterUpdateStatus>::err(info.error());
    return Result<ChapterUpdateStatus>::ok(build_update_status(info.value(), local_latest_chapter));
}

}  // namespace wakaru::source
