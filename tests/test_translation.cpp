#include <catch2/catch_test_macros.hpp>

#include "wakaru/db/migration.hpp"
#include "wakaru/db/sqlite_database.hpp"
#include "wakaru/db/sqlite_repositories.hpp"
#include "wakaru/net/http_client.hpp"
#include "wakaru/net/url_utils.hpp"
#include "wakaru/translation/api_translators.hpp"
#include "wakaru/translation/plugin_hooks.hpp"
#include "wakaru/translation/translation_service.hpp"

#include <nlohmann/json.hpp>

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace wakaru;
using namespace wakaru::db;
using namespace wakaru::net;
using namespace wakaru::translation;

namespace {

class MockHttpClient final : public IHttpClient {
public:
    using HandlerFn = std::function<Result<HttpResponse>(const HttpRequest&)>;

    explicit MockHttpClient(HandlerFn handler) : handler_(std::move(handler)) {}

    Result<HttpResponse> send(const HttpRequest& request) const override {
        recorded_requests_.push_back(request);
        return handler_(request);
    }

    const std::vector<HttpRequest>& requests() const noexcept { return recorded_requests_; }

private:
    HandlerFn handler_;
    mutable std::vector<HttpRequest> recorded_requests_;
};

HttpResponse json_response(int status, const nlohmann::json& j) {
    HttpResponse r;
    r.status_code = status;
    r.headers["content-type"] = "application/json";
    const std::string s = j.dump();
    r.body.assign(s.begin(), s.end());
    return r;
}

class FakeBackendTranslator final : public ITranslator {
public:
    std::string_view provider_id() const noexcept override { return "fake_backend"; }
    TranslatorCapabilities capabilities() const noexcept override {
        return {true, true, true, false};
    }

    Result<std::vector<ModelInfo>> list_models() const override {
        return Result<std::vector<ModelInfo>>::ok({ModelInfo{"fake-1", "Fake 1", "fake_backend", true}});
    }

    Result<TranslationResponse> translate(const TranslationRequest& req) const override {
        ++call_count_;
        last_request_ = req;

        TranslationResponse resp;
        resp.original_text = req.text.empty() ? "OCR_DETECTED_TEXT" : req.text;
        resp.translated_text = "TR:" + resp.original_text;
        if (req.include_explanation) {
            resp.explanation = "Grammar note";
        }
        resp.provider = "fake_backend";
        resp.model = req.model.empty() ? "fake-1" : req.model;
        return Result<TranslationResponse>::ok(std::move(resp));
    }

    mutable int call_count_ = 0;
    mutable TranslationRequest last_request_;
};

class FakeLocalOcr final : public ILocalOcrEngine {
public:
    std::string_view engine_id() const noexcept override { return "fake_ocr"; }
    bool is_available() const noexcept override { return true; }
    Result<std::vector<OcrTextBlock>> recognize(const ImagePayload&, std::string_view) const override {
        return Result<std::vector<OcrTextBlock>>::ok({
            OcrTextBlock{"おはようございます", {0.1, 0.1, 0.4, 0.2}, 0.98},
        });
    }
};

class FakeLocalLlm final : public ILocalTranslator {
public:
    std::string_view engine_id() const noexcept override { return "fake_local_llm"; }
    bool is_available() const noexcept override { return true; }
    Result<std::vector<ModelInfo>> list_local_models() const override {
        return Result<std::vector<ModelInfo>>::ok({ModelInfo{"qwen-3b-q4", "Qwen 3B", "local", false}});
    }
    Result<TranslationResponse> translate_text(const TranslationRequest& req,
                                               std::string_view system_prompt) const override {
        last_system_prompt_ = std::string(system_prompt);
        TranslationResponse r;
        r.original_text = req.text;
        r.translated_text = "Günaydın (yerel)";
        r.provider = "local";
        r.model = "qwen-3b-q4";
        return Result<TranslationResponse>::ok(std::move(r));
    }

    mutable std::string last_system_prompt_;
};

}  // namespace

TEST_CASE("URL utils and CurlHttpClient validate inputs cleanly", "[net][url]") {
    REQUIRE(url_encode("One Piece: Vol 1!") == "One%20Piece%3A%20Vol%201%21");

    const std::string raw = "Man";
    REQUIRE(base64_encode(std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(raw.data()), raw.size())) == "TWFu");

    REQUIRE(resolve_relative_url("https://example.com/manga/ch1/index.html", "../img/01.jpg") ==
            "https://example.com/manga/img/01.jpg");
    REQUIRE(resolve_relative_url("https://example.com/a/b", "/static/02.png") ==
            "https://example.com/static/02.png");
    REQUIRE(resolve_relative_url("https://example.com/a/b", "//cdn.example.net/03.webp") ==
            "https://cdn.example.net/03.webp");

    CurlHttpClient curl_client;
    HttpRequest empty_req;
    REQUIRE(curl_client.send(empty_req).error().code == ErrorCode::InvalidArgument);
}

TEST_CASE("TranslationService caches text & image translations in SQLite and injects SeriesContext",
          "[translation][cache][context]") {
    SqliteDatabase db;
    REQUIRE(db.open(":memory:").is_ok());
    MigrationRunner runner(db);
    CoreMigrationProvider provider;
    REQUIRE(runner.migrate(provider).is_ok());

    SqliteTranslationCacheRepository cache_repo(db);
    SqliteSeriesContextRepository ctx_repo(db);

    SeriesContext ctx;
    ctx.series_key = "frieren";
    ctx.title = "Frieren: Beyond Journey's End";
    ctx.synopsis = "An elven mage journeys north after defeating the Demon King.";
    ctx.characters = "Frieren, Fern, Stark";
    ctx.tone = "Calm, melancholic";
    ctx.glossary_json = R"({"Himmel":"Himmel"})";
    REQUIRE(ctx_repo.upsert(ctx).is_ok());

    auto backend = std::make_shared<FakeBackendTranslator>();
    TranslationService svc(backend, cache_repo, ctx_repo);

    // 1. First text request hits backend and injects SeriesContext from DB.
    TranslationRequest req;
    req.text = "旅を続けよう";
    req.source_lang = "ja";
    req.target_lang = "tr";
    req.series_key = "frieren";
    req.include_explanation = true;

    auto r1 = svc.translate(req);
    REQUIRE(r1.is_ok());
    REQUIRE_FALSE(r1.value().from_cache);
    REQUIRE(r1.value().translated_text == "TR:旅を続けよう");
    REQUIRE(backend->call_count_ == 1);
    REQUIRE(backend->last_request_.series_context.has_value());
    REQUIRE(backend->last_request_.series_context->tone == "Calm, melancholic");

    // 2. Identical request hits SQLite cache — zero additional backend calls!
    auto r2 = svc.translate(req);
    REQUIRE(r2.is_ok());
    REQUIRE(r2.value().from_cache == true);
    REQUIRE(r2.value().translated_text == "TR:旅を続けよう");
    REQUIRE(r2.value().explanation == "Grammar note");
    REQUIRE(backend->call_count_ == 1);

    // 3. Updating SeriesContext changes context_hash -> fresh translation.
    ctx.tone = "Playful, comedic";
    REQUIRE(ctx_repo.upsert(ctx).is_ok());
    auto r3 = svc.translate(req);
    REQUIRE(r3.is_ok());
    REQUIRE_FALSE(r3.value().from_cache);
    REQUIRE(backend->call_count_ == 2);

    // 4. Multimodal image-only request is ALSO cached by content hash!
    TranslationRequest img_req;
    img_req.image = ImagePayload{{0x89, 0x50, 0x4E, 0x47, 0x01, 0x02}, "image/png",
                                 std::array<double, 4>{0.1, 0.2, 0.3, 0.2}};
    img_req.source_lang = "ja";
    img_req.target_lang = "tr";
    img_req.series_key = "frieren";

    auto ir1 = svc.translate(img_req);
    REQUIRE(ir1.is_ok());
    REQUIRE_FALSE(ir1.value().from_cache);
    REQUIRE(backend->call_count_ == 3);

    auto ir2 = svc.translate(img_req);
    REQUIRE(ir2.is_ok());
    REQUIRE(ir2.value().from_cache == true);
    REQUIRE(backend->call_count_ == 3);
}

TEST_CASE("OpenAiCompatibleTranslator lists models dynamically and translates text + vision images",
          "[translation][openai]") {
    MockHttpClient mock([](const HttpRequest& req) -> Result<HttpResponse> {
        // Must send direct Bearer API key header.
        const auto auth_it = req.headers.find("Authorization");
        if (auth_it == req.headers.end() || auth_it->second != "Bearer sk-test-123") {
            return Result<HttpResponse>::ok(json_response(401, {{"error", "unauthorized"}}));
        }

        if (req.method == HttpMethod::Get && req.url == "https://api.example.com/v1/models") {
            return Result<HttpResponse>::ok(json_response(
                200,
                {{"data", nlohmann::json::array({
                              {{"id", "gpt-4o-mini"}},
                              {{"id", "deepseek-chat"}},
                          })}}));
        }

        if (req.method == HttpMethod::Post &&
            req.url == "https://api.example.com/v1/chat/completions") {
            const auto body = nlohmann::json::parse(
                std::string(reinterpret_cast<const char*>(req.body.data()), req.body.size()));
            const std::string sys = body["messages"][0]["content"].get<std::string>();
            REQUIRE(sys.find("Series Context:") != std::string::npos);

            const auto& user_content = body["messages"][1]["content"];
            if (user_content.is_array()) {
                // Vision request: verify base64 data URI was sent.
                const std::string img_url = user_content[1]["image_url"]["url"].get<std::string>();
                REQUIRE(img_url.rfind("data:image/webp;base64,", 0) == 0);
            }

            const nlohmann::json inner = {
                {"original", "やった！"},
                {"translation", "Başardık!"},
                {"explanation", "Sevinç ünlemi"},
            };
            return Result<HttpResponse>::ok(json_response(
                200, {{"choices", nlohmann::json::array(
                                      {{{"message", {{"content", inner.dump()}}}}})}}));
        }

        return Result<HttpResponse>::ok(json_response(404, {{"error", "not found"}}));
    });

    // Empty API key rejected cleanly.
    OpenAiCompatibleTranslator no_key(mock, ApiProviderConfig{"", "https://api.example.com/v1", "", "openai"});
    REQUIRE(no_key.list_models().error().code == ErrorCode::InvalidArgument);

    ApiProviderConfig cfg;
    cfg.api_key = "sk-test-123";
    cfg.base_url = "https://api.example.com/v1/";
    cfg.default_model = "gpt-4o-mini";
    cfg.provider_name = "openai";

    OpenAiCompatibleTranslator translator(mock, cfg);

    auto models = translator.list_models();
    REQUIRE(models.is_ok());
    REQUIRE(models.value().size() == 2);
    REQUIRE(models.value()[0].id == "deepseek-chat");
    REQUIRE(models.value()[1].id == "gpt-4o-mini");
    REQUIRE(models.value()[1].supports_vision == true);

    TranslationRequest vision_req;
    vision_req.image = ImagePayload{{0x52, 0x49, 0x46, 0x46}, "image/webp", std::nullopt};
    vision_req.source_lang = "ja";
    vision_req.target_lang = "tr";
    vision_req.include_explanation = true;
    vision_req.series_context = SeriesContext{"onepiece", "One Piece", "Pirates", "Luffy", "Energetic", "{}", 0};

    auto res = translator.translate(vision_req);
    REQUIRE(res.is_ok());
    REQUIRE(res.value().original_text == "やった！");
    REQUIRE(res.value().translated_text == "Başardık!");
    REQUIRE(res.value().explanation == "Sevinç ünlemi");
    REQUIRE(res.value().model == "gpt-4o-mini");
}

TEST_CASE("GeminiTranslator lists generateContent models and translates multimodal requests",
          "[translation][gemini]") {
    MockHttpClient mock([](const HttpRequest& req) -> Result<HttpResponse> {
        const auto key_it = req.headers.find("x-goog-api-key");
        if (key_it == req.headers.end() || key_it->second != "AIza-test-key") {
            return Result<HttpResponse>::ok(json_response(403, {{"error", "forbidden"}}));
        }

        if (req.method == HttpMethod::Get &&
            req.url == "https://generativelanguage.googleapis.com/v1beta/models") {
            return Result<HttpResponse>::ok(json_response(
                200,
                {{"models",
                  nlohmann::json::array({
                      {{"name", "models/gemini-2.5-flash"},
                       {"displayName", "Gemini 2.5 Flash"},
                       {"supportedGenerationMethods", {"generateContent"}}},
                      {{"name", "models/text-embedding-004"},
                       {"displayName", "Embedding"},
                       {"supportedGenerationMethods", {"embedContent"}}},
                  })}}));
        }

        if (req.method == HttpMethod::Post &&
            req.url ==
                "https://generativelanguage.googleapis.com/v1beta/models/gemini-2.5-flash:generateContent") {
            const auto body = nlohmann::json::parse(
                std::string(reinterpret_cast<const char*>(req.body.data()), req.body.size()));
            REQUIRE(body.contains("system_instruction"));
            const auto& parts = body["contents"][0]["parts"];
            REQUIRE(parts.size() == 2);
            REQUIRE(parts[1].contains("inline_data"));
            REQUIRE(parts[1]["inline_data"]["mime_type"] == "image/png");

            const nlohmann::json out = {
                {"original", "ありがとう"},
                {"translation", "Teşekkürler"},
                {"explanation", ""},
            };
            return Result<HttpResponse>::ok(json_response(
                200, {{"candidates", nlohmann::json::array({{{"content",
                                                              {{"parts", nlohmann::json::array(
                                                                             {{{"text", out.dump()}}})}}}}})}}));
        }

        return Result<HttpResponse>::ok(json_response(404, {}));
    });

    ApiProviderConfig cfg;
    cfg.api_key = "AIza-test-key";
    cfg.default_model = "gemini-2.5-flash";

    GeminiTranslator gemini(mock, cfg);

    auto models = gemini.list_models();
    REQUIRE(models.is_ok());
    // Embedding-only model must be filtered out.
    REQUIRE(models.value().size() == 1);
    REQUIRE(models.value()[0].id == "gemini-2.5-flash");
    REQUIRE(models.value()[0].display_name == "Gemini 2.5 Flash");
    REQUIRE(models.value()[0].supports_vision == true);

    TranslationRequest req;
    req.text = "ありがとう";
    req.image = ImagePayload{{1, 2, 3, 4}, "image/png", std::nullopt};
    req.source_lang = "ja";
    req.target_lang = "tr";

    auto res = gemini.translate(req);
    REQUIRE(res.is_ok());
    REQUIRE(res.value().translated_text == "Teşekkürler");
    REQUIRE(res.value().provider == "gemini");
}

TEST_CASE("Local pipeline, Paired Node hooks, stubs, and TranslatorRegistry work modularly",
          "[translation][plugins]") {
    // 1. Default stubs report clean UnsupportedFormat.
    auto stub_local = std::make_shared<LocalPipelineTranslator>(
        std::make_shared<StubLocalOcrEngine>(), std::make_shared<StubLocalTranslator>());
    REQUIRE_FALSE(stub_local->capabilities().supports_text);
    TranslationRequest t_req;
    t_req.text = "hello";
    REQUIRE(stub_local->translate(t_req).error().code == ErrorCode::UnsupportedFormat);

    StubPairedNodeClient stub_node;
    REQUIRE(stub_node.ping().error().code == ErrorCode::UnsupportedFormat);

    // 2. Real custom OCR + Local LLM adapters compose cleanly inside LocalPipelineTranslator.
    auto ocr = std::make_shared<FakeLocalOcr>();
    auto llm = std::make_shared<FakeLocalLlm>();
    auto local_pipe = std::make_shared<LocalPipelineTranslator>(ocr, llm);
    REQUIRE(local_pipe->capabilities().supports_image);
    REQUIRE(local_pipe->list_models().value().size() == 1);

    TranslationRequest img_req;
    img_req.image = ImagePayload{{9, 8, 7}, "image/png", std::nullopt};
    img_req.source_lang = "ja";
    img_req.target_lang = "tr";
    img_req.series_context = SeriesContext{"yotsuba", "Yotsuba&!", "Slice of life", "Yotsuba", "Cute", "{}", 0};

    auto local_res = local_pipe->translate(img_req);
    REQUIRE(local_res.is_ok());
    REQUIRE(local_res.value().original_text == "おはようございます");
    REQUIRE(local_res.value().translated_text == "Günaydın (yerel)");
    REQUIRE(llm->last_system_prompt_.find("Yotsuba&!") != std::string::npos);

    // 3. HttpPairedNodeClient + PairedNodeTranslator over mock LAN HTTP.
    MockHttpClient lan_mock([](const HttpRequest& req) -> Result<HttpResponse> {
        REQUIRE(req.headers.at("X-Wakaru-Pair-Token") == "pair-secret");
        if (req.url == "http://192.168.1.42:8765/api/v1/status") {
            return Result<HttpResponse>::ok(json_response(
                200, {{"node_name", "Desktop-PC"}, {"version", "0.1"}, {"models", {"qwen-7b"}}}));
        }
        if (req.url == "http://192.168.1.42:8765/api/v1/translate") {
            return Result<HttpResponse>::ok(json_response(
                200, {{"original", "test"}, {"translation", "deneme"}, {"explanation", ""}}));
        }
        return Result<HttpResponse>::ok(json_response(404, {}));
    });

    auto lan_client = std::make_shared<HttpPairedNodeClient>(
        lan_mock, PairedNodeConfig{"192.168.1.42", 8765, "pair-secret", false, 5000});
    auto ping = lan_client->ping();
    REQUIRE(ping.is_ok());
    REQUIRE(ping.value().reachable);
    REQUIRE(ping.value().node_name == "Desktop-PC");

    PairedNodeTranslator paired_translator(lan_client);
    REQUIRE(paired_translator.list_models().value().size() == 1);
    TranslationRequest lan_req;
    lan_req.text = "test";
    lan_req.target_lang = "tr";
    auto lan_res = paired_translator.translate(lan_req);
    REQUIRE(lan_res.is_ok());
    REQUIRE(lan_res.value().translated_text == "deneme");

    // 4. TranslatorRegistry allows dynamic register/create/unregister.
    TranslatorRegistry registry;
    registry.register_provider("local", [&]() { return local_pipe; });
    REQUIRE(registry.has_provider("local"));
    REQUIRE(registry.list_provider_ids() == std::vector<std::string>{"local"});
    REQUIRE(registry.create("local").is_ok());
    REQUIRE(registry.unregister_provider("local"));
    REQUIRE(registry.create("local").error().code == ErrorCode::NotFound);
}
