#include "wakaru/source/mangadex_source.hpp"

#include "wakaru/net/url_utils.hpp"

#include <nlohmann/json.hpp>

namespace wakaru::source {

namespace {

std::string strip_trailing_slash(std::string url) {
    while (!url.empty() && url.back() == '/') {
        url.pop_back();
    }
    return url;
}

std::string pick_localized_string(const nlohmann::json& obj) {
    if (!obj.is_object() || obj.empty()) {
        return {};
    }
    for (const char* pref : {"en", "ja-ro", "ja"}) {
        if (obj.contains(pref) && obj[pref].is_string() && !obj[pref].get<std::string>().empty()) {
            return obj[pref].get<std::string>();
        }
    }
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it.value().is_string() && !it.value().get<std::string>().empty()) {
            return it.value().get<std::string>();
        }
    }
    return {};
}

SourceManga parse_mangadex_manga(const nlohmann::json& item, const std::string& uploads_base) {
    SourceManga manga;
    manga.source_id = "mangadex";
    manga.id = item.value("id", std::string{});

    if (item.contains("attributes") && item["attributes"].is_object()) {
        const auto& attr = item["attributes"];
        if (attr.contains("title")) {
            manga.title = pick_localized_string(attr["title"]);
        }
        if (attr.contains("description")) {
            manga.description = pick_localized_string(attr["description"]);
        }
        if (attr.contains("status") && attr["status"].is_string()) {
            manga.status = attr["status"].get<std::string>();
        }
        if (attr.contains("links") && attr["links"].is_object()) {
            const auto& links = attr["links"];
            if (links.contains("mal") && links["mal"].is_string()) {
                manga.mal_id = links["mal"].get<std::string>();
            }
            if (links.contains("al") && links["al"].is_string()) {
                manga.anilist_id = links["al"].get<std::string>();
            }
        }
        if (attr.contains("tags") && attr["tags"].is_array()) {
            for (const auto& tag : attr["tags"]) {
                if (tag.is_object() && tag.contains("attributes") &&
                    tag["attributes"].is_object() && tag["attributes"].contains("name")) {
                    std::string tname = pick_localized_string(tag["attributes"]["name"]);
                    if (!tname.empty()) {
                        manga.tags.push_back(std::move(tname));
                    }
                }
            }
        }
    }

    if (item.contains("relationships") && item["relationships"].is_array()) {
        for (const auto& rel : item["relationships"]) {
            if (rel.is_object() && rel.value("type", std::string{}) == "cover_art" &&
                rel.contains("attributes") && rel["attributes"].is_object()) {
                const std::string fname = rel["attributes"].value("fileName", std::string{});
                if (!fname.empty() && !manga.id.empty()) {
                    manga.cover_url = uploads_base + "/covers/" + manga.id + "/" + fname;
                    break;
                }
            }
        }
    }

    return manga;
}

Result<nlohmann::json> send_mangadex_json(const net::IHttpClient& client,
                                          const std::string& url,
                                          long timeout_ms,
                                          std::string_view op_name) {
    net::HttpRequest req;
    req.method = net::HttpMethod::Get;
    req.url = url;
    req.user_agent = "Wakaru/0.4 (Desktop Reader; +https://wakaru.local)";
    req.headers["Accept"] = "application/json";
    req.timeout_ms = timeout_ms;
    req.prefer_http1 = true;

    auto resp = client.send(req);
    if (!resp) {
        return Result<nlohmann::json>::err(resp.error());
    }
    if (!resp.value().is_success()) {
        return Result<nlohmann::json>::err(
            ErrorCode::IoError,
            std::string(op_name) + " failed (HTTP " + std::to_string(resp.value().status_code) + ")");
    }

    const std::string body = resp.value().body_string();
    std::size_t first_non_ws = body.find_first_not_of(" \t\r\n");
    if (first_non_ws == std::string::npos ||
        (body[first_non_ws] != '{' && body[first_non_ws] != '[')) {
        return Result<nlohmann::json>::err(
            ErrorCode::CorruptedData,
            std::string(op_name) + " returned non-JSON response (possible network/ISP block or Cloudflare challenge)");
    }

    try {
        return Result<nlohmann::json>::ok(nlohmann::json::parse(body));
    } catch (const std::exception& ex) {
        return Result<nlohmann::json>::err(ErrorCode::CorruptedData, ex.what());
    }
}

}  // namespace

MangaDexSource::MangaDexSource(const net::IHttpClient& http_client, MangaDexConfig config)
    : http_client_(http_client), config_(std::move(config)) {
    config_.api_base_url = strip_trailing_slash(std::move(config_.api_base_url));
    config_.uploads_base_url = strip_trailing_slash(std::move(config_.uploads_base_url));
}

Result<std::vector<SourceManga>> MangaDexSource::search(std::string_view query,
                                                        int limit,
                                                        int offset) const {
    const std::string url = config_.api_base_url + "/manga?title=" + net::url_encode(query) +
                            "&limit=" + std::to_string(limit) +
                            "&offset=" + std::to_string(offset) + "&includes%5B%5D=cover_art";

    auto j_res = send_mangadex_json(http_client_, url, config_.timeout_ms, "MangaDex search");
    if (!j_res) {
        return Result<std::vector<SourceManga>>::err(j_res.error());
    }
    const auto& j = j_res.value();

    std::vector<SourceManga> out;
    if (j.contains("data") && j["data"].is_array()) {
        for (const auto& item : j["data"]) {
            if (item.is_object()) {
                out.push_back(parse_mangadex_manga(item, config_.uploads_base_url));
            }
        }
    }
    return Result<std::vector<SourceManga>>::ok(std::move(out));
}

Result<SourceManga> MangaDexSource::get_manga(std::string_view manga_id) const {
    if (manga_id.empty()) {
        return Result<SourceManga>::err(ErrorCode::InvalidArgument, "manga_id cannot be empty");
    }

    const std::string url = config_.api_base_url + "/manga/" + net::url_encode(manga_id) +
                            "?includes%5B%5D=cover_art";
    auto j_res = send_mangadex_json(http_client_, url, config_.timeout_ms, "MangaDex get_manga");
    if (!j_res) {
        return Result<SourceManga>::err(j_res.error());
    }
    const auto& j = j_res.value();

    if (!j.contains("data") || !j["data"].is_object()) {
        return Result<SourceManga>::err(ErrorCode::NotFound, "MangaDex response missing data");
    }
    return Result<SourceManga>::ok(parse_mangadex_manga(j["data"], config_.uploads_base_url));
}

Result<std::vector<SourceChapter>> MangaDexSource::list_chapters(std::string_view manga_id,
                                                                 std::string_view language,
                                                                 int limit,
                                                                 int offset) const {
    if (manga_id.empty()) {
        return Result<std::vector<SourceChapter>>::err(ErrorCode::InvalidArgument,
                                                       "manga_id cannot be empty");
    }

    std::string url = config_.api_base_url + "/manga/" + net::url_encode(manga_id) +
                      "/feed?limit=" + std::to_string(limit) +
                      "&offset=" + std::to_string(offset) +
                      "&order%5Bchapter%5D=asc&includes%5B%5D=scanlation_group";
    if (!language.empty()) {
        url += "&translatedLanguage%5B%5D=" + net::url_encode(language);
    }

    auto j_res = send_mangadex_json(http_client_, url, config_.timeout_ms, "MangaDex feed");
    if (!j_res) {
        return Result<std::vector<SourceChapter>>::err(j_res.error());
    }
    const auto& j = j_res.value();

    std::vector<SourceChapter> chapters;
    if (j.contains("data") && j["data"].is_array()) {
        for (const auto& item : j["data"]) {
            if (!item.is_object()) continue;
            SourceChapter ch;
            ch.id = item.value("id", std::string{});
            ch.manga_id = std::string(manga_id);

            if (item.contains("attributes") && item["attributes"].is_object()) {
                const auto& a = item["attributes"];
                if (a.contains("volume") && a["volume"].is_string()) {
                    ch.volume = a["volume"].get<std::string>();
                }
                if (a.contains("chapter") && a["chapter"].is_string()) {
                    ch.chapter_number = a["chapter"].get<std::string>();
                }
                if (a.contains("title") && a["title"].is_string()) {
                    ch.title = a["title"].get<std::string>();
                }
                if (a.contains("translatedLanguage") && a["translatedLanguage"].is_string()) {
                    ch.language = a["translatedLanguage"].get<std::string>();
                }
                if (a.contains("publishAt") && a["publishAt"].is_string()) {
                    ch.published_at = a["publishAt"].get<std::string>();
                }
                if (a.contains("pages") && a["pages"].is_number_integer()) {
                    ch.page_count = a["pages"].get<int>();
                }
            }

            if (item.contains("relationships") && item["relationships"].is_array()) {
                for (const auto& rel : item["relationships"]) {
                    if (rel.is_object() && rel.value("type", std::string{}) == "scanlation_group" &&
                        rel.contains("attributes") && rel["attributes"].is_object()) {
                        ch.scanlation_group = rel["attributes"].value("name", std::string{});
                        break;
                    }
                }
            }
            chapters.push_back(std::move(ch));
        }
    }

    return Result<std::vector<SourceChapter>>::ok(std::move(chapters));
}

Result<std::vector<SourcePage>> MangaDexSource::get_chapter_pages(std::string_view chapter_id,
                                                                  bool data_saver) const {
    if (chapter_id.empty()) {
        return Result<std::vector<SourcePage>>::err(ErrorCode::InvalidArgument,
                                                    "chapter_id cannot be empty");
    }

    const std::string url =
        config_.api_base_url + "/at-home/server/" + net::url_encode(chapter_id);
    auto j_res = send_mangadex_json(http_client_, url, config_.timeout_ms, "MangaDex at-home");
    if (!j_res) {
        return Result<std::vector<SourcePage>>::err(j_res.error());
    }
    const auto& j = j_res.value();

    const std::string base_url = strip_trailing_slash(j.value("baseUrl", std::string{}));
    if (base_url.empty() || !j.contains("chapter") || !j["chapter"].is_object()) {
        return Result<std::vector<SourcePage>>::err(ErrorCode::CorruptedData,
                                                    "MangaDex at-home response missing chapter");
    }

    const auto& ch = j["chapter"];
    const std::string hash = ch.value("hash", std::string{});
    const std::string quality_key = data_saver ? "dataSaver" : "data";
    const std::string quality_path = data_saver ? "data-saver" : "data";

    if (hash.empty() || !ch.contains(quality_key) || !ch[quality_key].is_array()) {
        return Result<std::vector<SourcePage>>::err(ErrorCode::CorruptedData,
                                                    "MangaDex at-home response missing page list");
    }

    std::vector<SourcePage> pages;
    const auto& files = ch[quality_key];
    pages.reserve(files.size());
    for (std::size_t i = 0; i < files.size(); ++i) {
        if (!files[i].is_string()) continue;
        SourcePage page;
        page.index = i;
        page.image_url = base_url + "/" + quality_path + "/" + hash + "/" + files[i].get<std::string>();
        page.headers["Referer"] = "https://mangadex.org/";
        pages.push_back(std::move(page));
    }

    return Result<std::vector<SourcePage>>::ok(std::move(pages));
}

}  // namespace wakaru::source
