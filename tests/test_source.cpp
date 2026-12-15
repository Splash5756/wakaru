#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "wakaru/net/http_client.hpp"
#include "wakaru/source/mangadex_source.hpp"
#include "wakaru/source/source_interface.hpp"
#include "wakaru/source/tracker_interface.hpp"
#include "wakaru/source/web_image_extractor.hpp"

#include <nlohmann/json.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace wakaru;
using namespace wakaru::net;
using namespace wakaru::source;

namespace {

class MockHttpClient final : public IHttpClient {
public:
    using HandlerFn = std::function<Result<HttpResponse>(const HttpRequest&)>;

    explicit MockHttpClient(HandlerFn handler) : handler_(std::move(handler)) {}

    Result<HttpResponse> send(const HttpRequest& request) const override {
        requests_.push_back(request);
        return handler_(request);
    }

    const std::vector<HttpRequest>& requests() const noexcept { return requests_; }

private:
    HandlerFn handler_;
    mutable std::vector<HttpRequest> requests_;
};

HttpResponse text_response(int status, std::string_view body, std::string effective_url = {}) {
    HttpResponse r;
    r.status_code = status;
    r.body.assign(body.begin(), body.end());
    r.effective_url = std::move(effective_url);
    return r;
}

HttpResponse json_response(int status, const nlohmann::json& j) {
    HttpResponse r = text_response(status, j.dump());
    r.headers["content-type"] = "application/json";
    return r;
}

}  // namespace

TEST_CASE("WebImageExtractor parses img/srcset/data-src, resolves URLs, and downloads CORS-free",
          "[source][web]") {
    const std::string sample_html = R"HTML(
<!doctype html>
<html>
<head><title>Chapter 12 &amp; Reader</title></head>
<body>
  <!-- <img src="https://ignored.example/comment.jpg"> -->
  <img src="data:image/gif;base64,R0lGODlhAQABAAAAACw=" data-src="/pages/01.jpg" alt="Page 1" width="800" height="1200">
  <img srcset="img/02_small.webp 400w, img/02_hi.webp 1200w" src="img/02_fallback.webp" alt="Page 2">
  <picture>
    <source srcset="//cdn.site.org/p03.avif 1x, //cdn.site.org/p03_2x.avif 2x">
    <img src="../shared/04.png?token=a&amp;b=1">
  </picture>
  <img data-original="/pages/01.jpg"> <!-- Duplicate URL must be deduplicated -->
</body>
</html>
)HTML";

    MockHttpClient mock([&](const HttpRequest& req) -> Result<HttpResponse> {
        if (req.url == "https://reader.example.com/manga/ch12/view.html") {
            return Result<HttpResponse>::ok(
                text_response(200, sample_html, "https://reader.example.com/manga/ch12/view.html"));
        }
        if (req.url == "https://reader.example.com/pages/01.jpg") {
            REQUIRE(req.headers.at("Referer") == "https://reader.example.com/manga/ch12/view.html");
            return Result<HttpResponse>::ok(text_response(200, "FAKE_JPEG_PAYLOAD"));
        }
        return Result<HttpResponse>::ok(text_response(404, "not found"));
    });

    WebImageExtractor extractor(mock);

    auto page = extractor.fetch_page_images("https://reader.example.com/manga/ch12/view.html");
    REQUIRE(page.is_ok());
    REQUIRE(page.value().page_title == "Chapter 12 & Reader");
    REQUIRE(page.value().images.size() == 4);

    REQUIRE(page.value().images[0].url == "https://reader.example.com/pages/01.jpg");
    REQUIRE(page.value().images[0].alt == "Page 1");
    REQUIRE(page.value().images[0].width_hint == 800);
    REQUIRE(page.value().images[1].url == "https://reader.example.com/manga/ch12/img/02_hi.webp");
    REQUIRE(page.value().images[2].url == "https://cdn.site.org/p03_2x.avif");
    REQUIRE(page.value().images[3].url == "https://reader.example.com/manga/shared/04.png?token=a&b=1");

    auto bytes = extractor.download_image(page.value().images[0].url, page.value().page_url);
    REQUIRE(bytes.is_ok());
    REQUIRE(std::string(bytes.value().begin(), bytes.value().end()) == "FAKE_JPEG_PAYLOAD");

    // Direct image URL and JS-embedded SPA gallery fallback work cleanly.
    auto spa = extractor.extract_from_html(
        "https://spa.example.com/read/1",
        R"HTML(<html><script>const pages=["https:\/\/cdn.spa.example\/p1.jpg","https:\/\/cdn.spa.example\/p2.webp"];</script></html>)HTML");
    REQUIRE(spa.is_ok());
    REQUIRE(spa.value().images.size() == 2);
    REQUIRE(spa.value().images[0].url == "https://cdn.spa.example/p1.jpg");
}

TEST_CASE("MangaDexSource supports search, metadata/covers, chapters, pages, and SourceRegistry",
          "[source][mangadex]") {
    MockHttpClient mock([](const HttpRequest& req) -> Result<HttpResponse> {
        if (req.url.find("/manga?title=Frieren") != std::string::npos) {
            return Result<HttpResponse>::ok(json_response(
                200,
                {{"data",
                  nlohmann::json::array({{
                      {"id", "b0b721ff-c388-4486-aa0f-c2b146f02314"},
                      {"attributes",
                       {
                           {"title", {{"en", "Frieren: Beyond Journey's End"}}},
                           {"description", {{"en", "After the hero's party defeats the Demon King."}}},
                           {"status", "ongoing"},
                           {"links", {{"mal", "126287"}, {"al", "118586"}}},
                           {"tags", nlohmann::json::array({{{"attributes", {{"name", {{"en", "Fantasy"}}}}}}})},
                       }},
                      {"relationships",
                       nlohmann::json::array({{{"type", "cover_art"},
                                               {"attributes", {{"fileName", "cover01.jpg"}}}}})},
                  }})}}));
        }

        if (req.url.find("/manga/b0b721ff-c388-4486-aa0f-c2b146f02314/feed") != std::string::npos) {
            return Result<HttpResponse>::ok(json_response(
                200,
                {{"data",
                  nlohmann::json::array({{
                      {"id", "ch-uuid-1"},
                      {"attributes",
                       {
                           {"volume", "1"},
                           {"chapter", "1"},
                           {"title", "The Journey's End"},
                           {"translatedLanguage", "en"},
                           {"publishAt", "2020-04-28T00:00:00+00:00"},
                           {"pages", 32},
                       }},
                      {"relationships",
                       nlohmann::json::array({{{"type", "scanlation_group"},
                                               {"attributes", {{"name", "Kirei Cake"}}}}})},
                  }})}}));
        }

        if (req.url.find("/at-home/server/ch-uuid-1") != std::string::npos) {
            return Result<HttpResponse>::ok(json_response(
                200, {{"baseUrl", "https://uploads.mangadex.org"},
                      {"chapter",
                       {{"hash", "abc123hash"},
                        {"data", {"1-full.png", "2-full.png"}},
                        {"dataSaver", {"1-lite.jpg", "2-lite.jpg"}}}}}));
        }

        return Result<HttpResponse>::ok(json_response(404, {}));
    });

    auto md = std::make_shared<MangaDexSource>(mock);

    SourceRegistry registry;
    registry.register_source(md);
    REQUIRE(registry.get("mangadex") == md);
    REQUIRE(registry.list_all().size() == 1);

    auto found = md->search("Frieren", 10, 0);
    REQUIRE(found.is_ok());
    REQUIRE(found.value().size() == 1);
    const auto& m = found.value()[0];
    REQUIRE(m.title == "Frieren: Beyond Journey's End");
    REQUIRE(m.mal_id == "126287");
    REQUIRE(m.anilist_id == "118586");
    REQUIRE(m.cover_url ==
            "https://uploads.mangadex.org/covers/b0b721ff-c388-4486-aa0f-c2b146f02314/cover01.jpg");
    REQUIRE(m.tags == std::vector<std::string>{"Fantasy"});

    auto chapters = md->list_chapters(m.id, "en");
    REQUIRE(chapters.is_ok());
    REQUIRE(chapters.value().size() == 1);
    REQUIRE(chapters.value()[0].chapter_number == "1");
    REQUIRE(chapters.value()[0].scanlation_group == "Kirei Cake");
    REQUIRE(chapters.value()[0].page_count == 32);

    auto pages = md->get_chapter_pages("ch-uuid-1", false);
    REQUIRE(pages.is_ok());
    REQUIRE(pages.value().size() == 2);
    REQUIRE(pages.value()[0].image_url == "https://uploads.mangadex.org/data/abc123hash/1-full.png");

    auto lite_pages = md->get_chapter_pages("ch-uuid-1", true);
    REQUIRE(lite_pages.is_ok());
    REQUIRE(lite_pages.value()[1].image_url ==
            "https://uploads.mangadex.org/data-saver/abc123hash/2-lite.jpg");
}

TEST_CASE("AniListTracker and MalTracker fetch metadata and detect new chapters",
          "[source][tracker]") {
    MockHttpClient mock([](const HttpRequest& req) -> Result<HttpResponse> {
        // AniList GraphQL
        if (req.url == "https://graphql.anilist.co" && req.method == HttpMethod::Post) {
            const auto body = nlohmann::json::parse(
                std::string(reinterpret_cast<const char*>(req.body.data()), req.body.size()));
            if (body["variables"].contains("search")) {
                return Result<HttpResponse>::ok(json_response(
                    200,
                    {{"data",
                      {{"Page",
                        {{"media",
                          nlohmann::json::array({{
                              {"id", 118586},
                              {"title", {{"english", "Frieren"}, {"native", "葬送のフリーレン"}}},
                              {"status", "RELEASING"},
                              {"chapters", 140},
                              {"volumes", 14},
                              {"averageScore", 88},
                              {"coverImage", {{"large", "https://s4.anilist.co/frieren.jpg"}}},
                          }})}}}}}}));
            }
            return Result<HttpResponse>::ok(json_response(
                200, {{"data",
                       {{"Media",
                         {{"id", 118586},
                          {"title", {{"english", "Frieren"}, {"native", "葬送のフリーレン"}}},
                          {"status", "RELEASING"},
                          {"chapters", 140},
                          {"volumes", 14},
                          {"averageScore", 88},
                          {"coverImage", {{"large", "https://s4.anilist.co/frieren.jpg"}}}}}}}}));
        }

        // MAL official v2 API
        if (req.url.find("https://api.myanimelist.net/v2/manga/126287") == 0) {
            REQUIRE(req.headers.at("X-MAL-CLIENT-ID") == "mal-client-xyz");
            return Result<HttpResponse>::ok(json_response(
                200, {{"id", 126287},
                      {"title", "Sousou no Frieren"},
                      {"alternative_titles", {{"ja", "葬送のフリーレン"}}},
                      {"status", "currently_publishing"},
                      {"num_chapters", 142},
                      {"num_volumes", 14},
                      {"mean", 8.85},
                      {"main_picture", {{"large", "https://cdn.myanimelist.net/frieren.jpg"}}}}));
        }

        // Jikan v4 public MAL fallback
        if (req.url.find("https://api.jikan.moe/v4/manga/2") == 0) {
            return Result<HttpResponse>::ok(json_response(
                200, {{"data",
                       {{"mal_id", 2},
                        {"title", "Berserk"},
                        {"title_japanese", "ベルセルク"},
                        {"status", "Publishing"},
                        {"chapters", 376},
                        {"volumes", 42},
                        {"score", 9.47},
                        {"images",
                         {{"jpg", {{"large_image_url", "https://cdn.myanimelist.net/berserk.jpg"}}}}}}}}));
        }

        return Result<HttpResponse>::ok(json_response(404, {}));
    });

    // 1. AniList tracker.
    AniListTracker anilist(mock);
    auto al_search = anilist.search_manga("Frieren");
    REQUIRE(al_search.is_ok());
    REQUIRE(al_search.value().size() == 1);
    REQUIRE(al_search.value()[0].score == Catch::Approx(8.8));

    auto al_upd = anilist.check_new_chapters("118586", 135);
    REQUIRE(al_upd.is_ok());
    REQUIRE(al_upd.value().has_new_chapters == true);
    REQUIRE(al_upd.value().new_chapter_count == 5);

    auto al_caught_up = anilist.check_new_chapters("118586", 140);
    REQUIRE(al_caught_up.is_ok());
    REQUIRE_FALSE(al_caught_up.value().has_new_chapters);
    REQUIRE(al_caught_up.value().new_chapter_count == 0);

    // 2. MAL v2 tracker (with client_id).
    MalTrackerConfig v2_cfg;
    v2_cfg.client_id = "mal-client-xyz";
    MalTracker mal_v2(mock, std::move(v2_cfg));
    auto mal_upd = mal_v2.check_new_chapters("126287", 140);
    REQUIRE(mal_upd.is_ok());
    REQUIRE(mal_upd.value().has_new_chapters == true);
    REQUIRE(mal_upd.value().new_chapter_count == 2);

    // 3. MAL zero-key Jikan fallback tracker.
    MalTracker mal_jikan(mock, MalTrackerConfig{});
    auto berserk = mal_jikan.get_manga_by_id("2");
    REQUIRE(berserk.is_ok());
    REQUIRE(berserk.value().title == "Berserk");
    REQUIRE(berserk.value().chapters.value() == 376);
    REQUIRE(berserk.value().cover_url == "https://cdn.myanimelist.net/berserk.jpg");
}
