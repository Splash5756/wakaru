#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include "bridge/android_uri_helper.hpp"
#include "bridge/app_controller.hpp"
#include "bridge/audiobook_player_bridge.hpp"
#include "bridge/document_reader_bridge.hpp"
#include "bridge/manga_reader_bridge.hpp"
#include "bridge/qml_bootstrap.hpp"
#include "bridge/svg_icon_provider.hpp"

#include <atomic>
#include <cstdlib>

#include <QBuffer>
#include <QColor>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlError>
#include <QQuickStyle>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

using namespace wakaru;
using namespace wakaru::net;
using namespace wakaru::desktop;

namespace {

class OfflineMockHttp final : public IHttpClient {
public:
    mutable std::atomic<int> chat_completions_calls{0};
    mutable std::string last_chat_request_body;

    Result<HttpResponse> send(const HttpRequest& req) const override {
        HttpResponse r;
        r.status_code = 200;
        r.effective_url = req.url;

        if (req.url == "https://web.test/ch1") {
            const std::string html =
                "<html><head><title>Web Ch1</title></head>"
                "<body><img data-src=\"/img/01.jpg\"><img src=\"/img/02.webp\"></body></html>";
            r.body.assign(html.begin(), html.end());
            return Result<HttpResponse>::ok(std::move(r));
        }

        if (req.url == "https://web.test/img/01.jpg" || req.url == "https://web.test/img/02.webp" ||
            req.url.find("uploads.mangadex.org/data/") != std::string::npos) {
            // Genuine valid 1x1 PNG encoded by Qt so libpng & QQuickImage decode cleanly.
            static const std::vector<std::uint8_t> kValidPng1x1 = []() {
                QImage px(1, 1, QImage::Format_RGB32);
                px.fill(QColor(0x2B, 0x7A, 0x69));
                QByteArray ba;
                QBuffer buf(&ba);
                buf.open(QIODevice::WriteOnly);
                px.save(&buf, "PNG");
                return std::vector<std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>(ba.constData()),
                    reinterpret_cast<const std::uint8_t*>(ba.constData()) + ba.size());
            }();
            r.headers["content-type"] = "image/png";
            r.body = kValidPng1x1;
            return Result<HttpResponse>::ok(std::move(r));
        }

        if (req.url.find("/chat/completions") != std::string::npos) {
            chat_completions_calls.fetch_add(1);
            last_chat_request_body.assign(req.body.begin(), req.body.end());

            // Return summary JSON for AI context summary prompts, bubbles JSON with box_2d for images, or single object for text
            std::string content_payload =
                R"({"original":"雨の日","translation":"Yağmurlu gün","explanation":"の particle links nouns."})";
            if (last_chat_request_body.find("translation context assistant") != std::string::npos ||
                last_chat_request_body.find("summarize the key events") != std::string::npos ||
                last_chat_request_body.find("Summarize what happens") != std::string::npos) {
                content_payload =
                    R"({"synopsis":"Mock AI synopsis.","characters":"Iori, Kohei","tone":"Comedy"})";
            } else if (last_chat_request_body.find("box_2d") != std::string::npos) {
                content_payload =
                    R"([{"original":"UH...","translation":"Iıı...","explanation":"","box_2d":[100,200,300,600]},{"original":"WHERE AM I...?","translation":"Neredeyim ben...?","explanation":"","box_2d":[500,100,700,800]}])";
            }
            const nlohmann::json j = {
                {"choices",
                 nlohmann::json::array({{{"message", {{"content", content_payload}}}}})},
            };
            const std::string s = j.dump();
            r.body.assign(s.begin(), s.end());
            return Result<HttpResponse>::ok(std::move(r));
        }

        if (req.url.find("/models") != std::string::npos) {
            const nlohmann::json j = {
                {"data", nlohmann::json::array({{{"id", "gpt-4o-mini"}}, {{"id", "deepseek-chat"}}})}};
            const std::string s = j.dump();
            r.body.assign(s.begin(), s.end());
            return Result<HttpResponse>::ok(std::move(r));
        }

        if (req.url.find("/manga?title=") != std::string::npos) {
            const nlohmann::json j = {
                {"data", nlohmann::json::array({{
                             {"id", "md-1"},
                             {"attributes", {{"title", {{"en", "Mock Manga"}}}, {"status", "ongoing"}}},
                         }})},
            };
            const std::string s = j.dump();
            r.body.assign(s.begin(), s.end());
            return Result<HttpResponse>::ok(std::move(r));
        }

        if (req.url.find("/manga/md-1/feed") != std::string::npos) {
            const nlohmann::json j = {
                {"data", nlohmann::json::array({{
                             {"id", "ch-1"},
                             {"attributes",
                              {{"chapter", "1"}, {"title", "Pilot"}, {"translatedLanguage", "en"}, {"pages", 2}}},
                         }})},
            };
            const std::string s = j.dump();
            r.body.assign(s.begin(), s.end());
            return Result<HttpResponse>::ok(std::move(r));
        }

        if (req.url.find("/at-home/server/ch-1") != std::string::npos) {
            const nlohmann::json j = {
                {"baseUrl", "https://uploads.mangadex.org"},
                {"chapter", {{"hash", "h123"}, {"data", {"p1.jpg", "p2.jpg"}}}},
            };
            const std::string s = j.dump();
            r.body.assign(s.begin(), s.end());
            return Result<HttpResponse>::ok(std::move(r));
        }

        if (req.url == "https://graphql.anilist.co") {
            const nlohmann::json j = {
                {"data", {{"Media", {{"id", 10}, {"title", {{"english", "Mock Manga"}}}, {"chapters", 50}}}}},
            };
            const std::string s = j.dump();
            r.body.assign(s.begin(), s.end());
            return Result<HttpResponse>::ok(std::move(r));
        }

        r.status_code = 404;
        return Result<HttpResponse>::ok(std::move(r));
    }
};

// Ensures no theme color token carries a pure/vivid red hue (Mockup Revision 3).
bool is_reddish_color(const QString& hex) {
    const QColor c(hex);
    return c.isValid() && c.red() > 170 && c.green() < 90 && c.blue() < 90;
}

}  // namespace

int main(int argc, char* argv[]) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    return Catch::Session().run(argc, argv);
}

TEST_CASE("ThemeManager supports Bal Washi/Gece Bakir/Sumi/Aizome/AMOLED without red and JSON round-trip",
          "[desktop][theme]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_theme";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);
    const QString theme_file = QString::fromStdString((temp_dir / "theme.json").string());

    ThemeManager tm(theme_file);
    REQUIRE(tm.preset() == "bal_washi");
    REQUIRE(tm.bgCanvas() == "#F5EFE0");
    REQUIRE(tm.accent() == "#2B7A69");
    REQUIRE(tm.accentAi() == "#2E5E8E");
    REQUIRE(tm.accentSecondary() == "#C98D26");
    REQUIRE(tm.presetPreviews().size() == 5);
    REQUIRE(tm.exportQmlSnippet().contains("bgCanvas"));

    for (const QString& p : {QStringLiteral("bal_washi"), QStringLiteral("gece_bakir"),
                             QStringLiteral("sumi"), QStringLiteral("aizome"),
                             QStringLiteral("amoled")}) {
        tm.applyPreset(p);
        REQUIRE(tm.preset() == p);
        REQUIRE_FALSE(tm.bgCard().isEmpty());
        REQUIRE_FALSE(tm.accentAi().isEmpty());
        REQUIRE_FALSE(is_reddish_color(tm.accent()));
        REQUIRE_FALSE(is_reddish_color(tm.accentAi()));
        REQUIRE_FALSE(is_reddish_color(tm.accentSecondary()));
        REQUIRE_FALSE(is_reddish_color(tm.statusNotice()));
    }

    tm.applyPreset(QStringLiteral("bal_washi"));
    tm.setAccent(QStringLiteral("#3A5A50"));
    tm.setCornerRadius(14);
    tm.setBaseFontSize(16);
    tm.setCardDensity(QStringLiteral("spacious"));
    REQUIRE(tm.preset() == "custom");
    REQUIRE(tm.saveToFile());

    ThemeManager reloaded(theme_file);
    REQUIRE(reloaded.accent() == "#3A5A50");
    REQUIRE(reloaded.cornerRadius() == 14);
    REQUIRE(reloaded.baseFontSize() == 16);
    REQUIRE(reloaded.cardDensity() == "spacious");

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("I18nManager switches TR/EN and loads external JSON overrides", "[desktop][i18n]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_i18n";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    I18nManager i18n(QString::fromStdString(temp_dir.string()));
    REQUIRE(i18n.language() == "en");
    REQUIRE(i18n.translate("nav.library") == "Library");

    const int rev0 = i18n.revision();
    i18n.setLanguage("tr");
    REQUIRE(i18n.revision() > rev0);
    REQUIRE(i18n.translate("nav.library") == "Kitaplık");
    REQUIRE(i18n.translate("settings.preset_bal_washi") == "Bal Washi");

    const auto custom_tr = temp_dir / "custom_tr.json";
    {
        std::ofstream out(custom_tr);
        out << R"({"nav.home":"Evim"})";
    }
    REQUIRE(i18n.loadExternalTranslation("tr", QString::fromStdString(custom_tr.string())));
    REQUIRE(i18n.translate("nav.home") == "Evim");
    REQUIRE(i18n.translate("nav.books") == "Books");

    REQUIRE(i18n.importCustomLanguageFile(QUrl::fromLocalFile(QString::fromStdString(custom_tr.string()))));
    REQUIRE(i18n.language() == "other");
    REQUIRE(i18n.translate("nav.home") == "Evim");

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("ShortcutManager and NavigationModel customize, prevent conflicts, and persist JSON",
          "[desktop][nav][shortcuts]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_nav_sc";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir);

    const QString sc_path = QString::fromStdString((temp_dir / "shortcuts.json").string());
    const QString nav_path = QString::fromStdString((temp_dir / "navigation.json").string());

    ShortcutManager sc(sc_path);
    REQUIRE(sc.rowCount() == 7);
    REQUIRE(sc.sequenceFor("nav.home") == "Ctrl+1");
    REQUIRE(sc.sequenceFor("nav.manga").isEmpty());
    REQUIRE_FALSE(sc.setShortcut("nav.home", "Ctrl+2"));
    REQUIRE_FALSE(sc.lastError().isEmpty());
    REQUIRE(sc.setShortcut("nav.home", "Alt+1"));

    ShortcutManager sc_reloaded(sc_path);
    REQUIRE(sc_reloaded.sequenceFor("nav.home") == "Alt+1");

    NavigationModel nav(nav_path);
    REQUIRE(nav.rowCount() == 9);
    nav.setTabVisible(8, false);
    REQUIRE(nav.data(nav.index(8, 0), NavigationModel::VisibleRole).toBool() == true);

    nav.setTabVisible(6, false);
    nav.moveUp(2);
    REQUIRE(nav.data(nav.index(1, 0), NavigationModel::TabIdRole).toString() == "manga");

    NavigationModel nav_reloaded(nav_path);
    REQUIRE(nav_reloaded.data(nav_reloaded.index(1, 0), NavigationModel::TabIdRole).toString() == "manga");
    REQUIRE(nav_reloaded.data(nav_reloaded.index(6, 0), NavigationModel::VisibleRole).toBool() == false);

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("Async bridges, CBZ downloads, searchable models, and Main.qml offscreen smoke test",
          "[desktop][qml][smoke]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_qml_smoke";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir / "media");

    {
        std::ofstream out(temp_dir / "media" / "sample.md");
        out << "# Test Book\nHello Wakaru.\n";
    }

    auto mock_http = std::make_shared<OfflineMockHttp>();
    AppController controller(temp_dir / "data", mock_http);

    // 1. Library scan & full series lifecycle (create, tracker link, import, reorder, merge, delete).
    REQUIRE(controller.libraryBridge()->scanWatchedFolder(
        QString::fromStdString((temp_dir / "media").string())));
    REQUIRE(controller.libraryBridge()->totalCount() == 1);
    REQUIRE(controller.libraryBridge()->booksCount() == 1);

    const QString s1 = controller.libraryBridge()->createSeries("Vagabond", "manga");
    const QString s2 = controller.libraryBridge()->createSeries("Vagabond Alt", "manga");
    REQUIRE_FALSE(s1.isEmpty());
    REQUIRE_FALSE(s2.isEmpty());
    REQUIRE(controller.libraryBridge()->linkSeriesTracker(s1, "anilist", "30656", "Vagabond"));
    REQUIRE(controller.libraryBridge()->getSeriesInfo(s1)["trackerMediaId"].toString() == "30656");

    {
        std::ofstream out(temp_dir / "media" / "ch1.md");
        out << "Chapter 1\n";
    }
    {
        std::ofstream out(temp_dir / "media" / "ch2.md");
        out << "Chapter 2\n";
    }
    REQUIRE(controller.libraryBridge()->importFileToSeries(
        QString::fromStdString((temp_dir / "media" / "ch1.md").string()), s1, "Ch 01", "manga"));
    REQUIRE(controller.libraryBridge()->importFileToSeries(
        QString::fromStdString((temp_dir / "media" / "ch2.md").string()), s2, "Ch 02", "manga"));
    REQUIRE(controller.libraryBridge()->mergeSeries(s2, s1));
    const QVariantList chs = controller.libraryBridge()->itemsForSeries(s1);
    REQUIRE(chs.size() == 2);
    REQUIRE(controller.libraryBridge()->moveSeriesItem(s1, chs[1].toMap()["itemId"].toLongLong(), -1));
    REQUIRE(controller.libraryBridge()->itemsForSeries(s1)[0].toMap()["title"].toString() == "Ch 02");
    REQUIRE(controller.libraryBridge()->renameSeries(s1, "Vagabond Deluxe"));
    REQUIRE(controller.libraryBridge()->getSeriesInfo(s1)["title"].toString() == "Vagabond Deluxe");
    REQUIRE(controller.libraryBridge()->deleteSeries(s1));
    REQUIRE(controller.libraryBridge()->itemsForSeries(s1).isEmpty());

    // 2. Async Web image fetcher + Selective CBZ download + Chapter page editing (reorder/remove)!
    controller.webSourceBridge()->fetchWebImages("https://web.test/ch1");
    controller.webSourceBridge()->waitForIdle();
    REQUIRE_FALSE(controller.webSourceBridge()->busy());
    REQUIRE(controller.webSourceBridge()->webImages().size() == 2);

    controller.webSourceBridge()->downloadWebImagesToLibrary("Web Gallery");
    controller.webSourceBridge()->waitForIdle();
    REQUIRE(controller.libraryBridge()->mangaCount() == 1);

    // Verify Chapter page listing, reorder & remove on the downloaded CBZ!
    qint64 cbz_id = -1;
    for (const auto& s : controller.libraryBridge()->seriesList()) {
        const QVariantMap sm = s.toMap();
        if (sm["mediaType"].toString() == "manga") {
            const QVariantList chs_for_s =
                controller.libraryBridge()->itemsForSeries(sm["seriesKey"].toString());
            if (!chs_for_s.isEmpty()) {
                cbz_id = chs_for_s[0].toMap()["itemId"].toLongLong();
                break;
            }
        }
    }
    REQUIRE(cbz_id > 0);
    const QVariantList pages0 = controller.libraryBridge()->listChapterPages(cbz_id);
    REQUIRE(pages0.size() == 2);
    REQUIRE(controller.libraryBridge()->moveChapterPage(cbz_id, 0, 1));
    REQUIRE(controller.libraryBridge()->removeChapterPage(cbz_id, 1));
    REQUIRE(controller.libraryBridge()->listChapterPages(cbz_id).size() == 1);

    // 3. Async MangaDex search + chapters + Download chapter to Library as CBZ.
    controller.webSourceBridge()->searchMangaDex("Mock");
    controller.webSourceBridge()->waitForIdle();
    REQUIRE(controller.webSourceBridge()->mangaDexResults().size() == 1);

    controller.webSourceBridge()->loadMangaDexChapters("md-1", "Mock Manga", "en");
    controller.webSourceBridge()->waitForIdle();
    REQUIRE(controller.webSourceBridge()->mangaDexChapters().size() == 1);

    controller.webSourceBridge()->downloadMangaDexChapter("Mock Manga", "ch-1", "1");
    controller.webSourceBridge()->waitForIdle();
    REQUIRE(controller.libraryBridge()->mangaCount() == 2);

    // 4. Async AniList tracker check.
    controller.webSourceBridge()->checkTrackerUpdates("anilist", "10", 40);
    controller.webSourceBridge()->waitForIdle();
    REQUIRE(controller.webSourceBridge()->lastUpdateCheck()["newCount"].toInt() == 10);

    // 5. Async Translation /models fetch + search filter + Series Context.
    controller.translationBridge()->setApiKey("sk-offline-key");
    controller.translationBridge()->fetchModels();
    controller.translationBridge()->waitForIdle();
    REQUIRE(controller.translationBridge()->models().size() == 2);
    controller.translationBridge()->setModelSearchFilter("deepseek");
    REQUIRE(controller.translationBridge()->filteredModels().size() == 1);
    REQUIRE(controller.translationBridge()->upsertSeriesContext("frieren", "Frieren", "Journey",
                                                                "Frieren", "Calm"));
    REQUIRE(controller.translationBridge()->seriesContexts().size() == 1);
    REQUIRE(controller.translationBridge()->getSeriesContext("frieren")["tone"].toString() == "Calm");

    controller.translationBridge()->setProvider("local");
    controller.translationBridge()->setLocalMode("split");
    controller.translationBridge()->setLocalOcrModelPath("/models/ocr.onnx");
    REQUIRE(controller.translationBridge()->provider() == "local");
    REQUIRE(controller.translationBridge()->localOcrModelPath() == "/models/ocr.onnx");
    controller.translationBridge()->setProvider("openai");

    controller.webSourceBridge()->setMalClientId("test-mal-client");
    REQUIRE(controller.webSourceBridge()->malClientId() == "test-mal-client");
    REQUIRE_FALSE(controller.libraryBridge()->filteredSeriesList().isEmpty());

    // 5a. Encrypted SecretStore persistence across restarts + zero plaintext on disk!
    {
        const auto vault_path = temp_dir / "data" / ".secrets.vault";
        REQUIRE(std::filesystem::exists(vault_path));
        std::ifstream vf(vault_path, std::ios::binary);
        const std::string raw((std::istreambuf_iterator<char>(vf)), std::istreambuf_iterator<char>());
        REQUIRE(raw.find("sk-offline-key") == std::string::npos);
        REQUIRE(raw.find("test-mal-client") == std::string::npos);

        // Reopen AppController against same data dir -> secrets decrypt cleanly!
        AppController reopened(temp_dir / "data", mock_http);
        REQUIRE(reopened.translationBridge()->apiKey() == "sk-offline-key");
        REQUIRE(reopened.webSourceBridge()->malClientId() == "test-mal-client");
    }

    // Verify MangaDex download tracked progress entries cleanly!
    REQUIRE_FALSE(controller.webSourceBridge()->activeDownloads().isEmpty());
    REQUIRE(controller.webSourceBridge()->activeDownloads().first().toMap()["percent"].toInt() == 100);

    // 5b. AI Series Summary & Chapter Summary (normal + lightning full-chapter mode)
    REQUIRE(controller.translationBridge()->hasApiConfigured());
    QString got_series_syn;
    QObject::connect(controller.translationBridge(), &TranslationBridge::aiSeriesSummaryReady,
                     [&](const QString&, const QString& syn, const QString&, const QString&) {
                         got_series_syn = syn;
                     });
    controller.translationBridge()->summarizeSeriesWithAi("frieren", "Frieren");
    controller.translationBridge()->waitForIdle();
    REQUIRE(got_series_syn == "Mock AI synopsis.");

    QString got_ch_sum;
    QObject::connect(controller.translationBridge(), &TranslationBridge::aiChapterSummaryReady,
                     [&](qint64, const QString& sum) { got_ch_sum = sum; });
    controller.translationBridge()->summarizeChapterWithAi("Frieren", "Ch 1", 1, true);
    controller.translationBridge()->waitForIdle();
    REQUIRE_FALSE(got_ch_sum.isEmpty());

    // 6. Backup export/verify.
    const QString bk_file = QString::fromStdString((temp_dir / "backup.db").string());
    REQUIRE(controller.statsBackupBridge()->exportBackup(bk_file));
    REQUIRE(controller.statsBackupBridge()->verifyBackup(bk_file));

    // 7. Crisp SVG icon provider check (restored original logo + new icons).
    SvgIconProvider icon_provider;
    QSize sz;
    const QImage logo = icon_provider.requestImage("wakaru_logo/orig", &sz, QSize(32, 32));
    REQUIRE_FALSE(logo.isNull());
    REQUIRE(logo.pixelColor(16, 16).alpha() > 0);
    for (const char* icon : {"menu", "pencil", "arrow_right", "arrow_left", "link", "merge", "close", "zap"}) {
        const QImage img =
            icon_provider.requestImage(QString::fromLatin1(icon) + "/2B7A69", &sz, QSize(24, 24));
        REQUIRE_FALSE(img.isNull());
    }

    // 8. Full Main.qml offscreen load & live navigation across all 9 tabs + 4 themes!
    QQmlApplicationEngine engine;
    registerQmlEnvironment(engine, controller);

    QList<QQmlError> qml_errors;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings,
                     [&](const QList<QQmlError>& errs) { qml_errors.append(errs); });

    engine.loadFromModule("Wakaru.Desktop", "Main");
    REQUIRE_FALSE(engine.rootObjects().isEmpty());

    for (const char* tab : {"home", "library", "manga", "books", "recent", "bookmarks", "web",
                            "statistics", "settings"}) {
        controller.navigationModel()->setCurrentTabId(QString::fromLatin1(tab));
        QCoreApplication::processEvents();
    }
    controller.i18nManager()->setLanguage("tr");
    for (int i = 0; i < 5; ++i) {
        controller.themeManager()->cyclePreset();
        QCoreApplication::processEvents();
    }

    for (const auto& err : qml_errors) {
        UNSCOPED_INFO("QML warning/error: " << err.toString().toStdString());
    }
    REQUIRE(qml_errors.isEmpty());

    std::filesystem::remove_all(temp_dir);
}

TEST_CASE("Phase 5: MangaReader, DocumentReader, Side Translation Card cache, AudiobookPlayer, and QML views",
          "[desktop][phase5][qml]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_phase5";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir / "media" / "manga_ch1");

    // 1. Create a 2-page synthetic manga chapter directory (valid PNGs)
    for (int i = 1; i <= 2; ++i) {
        QImage page(120, 180, QImage::Format_RGB32);
        page.fill(i == 1 ? QColor(0xF5, 0xEF, 0xE0) : QColor(0xDC, 0xE9, 0xE3));
        const QString p = QString::fromStdString(
            (temp_dir / "media" / "manga_ch1" / ("0" + std::to_string(i) + ".png")).string());
        REQUIRE(page.save(p, "PNG"));
    }

    // 2. Create a synthetic markdown document
    const auto md_path = temp_dir / "media" / "kokoro.md";
    {
        std::ofstream out(md_path);
        out << "# Kokoro\n"
            << "Sensei walked quietly across the garden in Wakaru.\n"
            << "A calm warm paper reading experience.\n";
    }

    // 3. Create a real 6-second synthetic MP3 audiobook with 2 chapters via ffmpeg
    const auto ffmeta = temp_dir / "chapters.ffmeta";
    {
        std::ofstream out(ffmeta, std::ios::binary | std::ios::trunc);
        out << ";FFMETADATA1\n"
            << "title=Norwegian Wood Audio\n"
            << "artist=Haruki Test\n"
            << "[CHAPTER]\nTIMEBASE=1/1000\nSTART=0\nEND=3000\ntitle=Chapter One\n"
            << "[CHAPTER]\nTIMEBASE=1/1000\nSTART=3000\nEND=6000\ntitle=Chapter Two\n";
    }
    const auto mp3_path = temp_dir / "media" / "norwegian_wood.mp3";
    const std::string ff_cmd =
        "ffmpeg -y -v error -f lavfi -i anullsrc=r=44100:cl=mono -i \"" + ffmeta.string() +
        "\" -map 0:a -map_metadata 1 -map_chapters 1 -t 6 -c:a libmp3lame \"" +
        mp3_path.string() + "\"";
    REQUIRE(std::system(ff_cmd.c_str()) == 0);

    auto mock_http = std::make_shared<OfflineMockHttp>();
    AppController controller(temp_dir / "data", mock_http);

    REQUIRE(controller.libraryBridge()->scanWatchedFolder(
        QString::fromStdString((temp_dir / "media").string())));

    qint64 manga_id = 0;
    qint64 doc_id = 0;
    qint64 audio_id = 0;
    const auto all_items = controller.libraryRepository().list_all().value();
    for (const auto& item : all_items) {
        if (item.media_type == MediaType::Manga) manga_id = item.id;
        else if (item.media_type == MediaType::Book || item.media_type == MediaType::Document)
            doc_id = item.id;
        else if (item.media_type == MediaType::Audiobook) audio_id = item.id;
    }
    REQUIRE(manga_id > 0);
    REQUIRE(doc_id > 0);
    REQUIRE(audio_id > 0);

    // ---- Test A: MangaReaderBridge + AsyncPagePrefetcher + MangaPageImageProvider ----
    auto* mr = controller.mangaReaderBridge();
    REQUIRE(mr->openItem(manga_id));
    REQUIRE(mr->isOpen());
    REQUIRE(mr->pageCount() == 2);
    REQUIRE(mr->currentPage() == 0);
    mr->waitPrefetchIdle();
    REQUIRE(mr->cachedPagesCount() >= 1);  // Page 1 prefetched ahead in background!

    MangaPageImageProvider manga_provider(*mr);
    QSize sz;
    const QImage p0 = manga_provider.requestImage(
        QStringLiteral("%1/0").arg(mr->sessionId()), &sz, QSize());
    REQUIRE_FALSE(p0.isNull());
    REQUIRE(p0.width() == 120);
    REQUIRE(p0.height() == 180);
    const QImage p1 = manga_provider.requestImage(
        QStringLiteral("%1/1").arg(mr->sessionId()), &sz, QSize());
    REQUIRE_FALSE(p1.isNull());
    REQUIRE(mr->cachedPagesCount() >= 2);
    REQUIRE(mr->cacheHits() >= 1);  // Page 1 was served straight from RAM LRU prefetch cache!

    // RTL visual left goes forward; LTR visual left goes back
    mr->setReadingDirection("rtl");
    mr->stepVisualLeft();
    REQUIRE(mr->currentPage() == 1);
    mr->setReadingDirection("ltr");
    mr->stepVisualLeft();
    REQUIRE(mr->currentPage() == 0);

    mr->setReadingMode("double");
    REQUIRE(mr->readingMode() == "double");
    mr->setReadingMode("webtoon");
    REQUIRE(mr->readingMode() == "webtoon");
    mr->setReadingMode("single");
    mr->setFitMode("width");
    REQUIRE(mr->fitMode() == "width");
    mr->zoomIn();
    REQUIRE(mr->zoomLevel() > 1.0);
    mr->resetZoom();
    REQUIRE(mr->zoomLevel() == 1.0);
    mr->toggleFocusMode();
    REQUIRE(mr->focusMode());
    mr->toggleFocusMode();
    REQUIRE_FALSE(mr->focusMode());
    REQUIRE(mr->toggleBookmark());
    REQUIRE(mr->isBookmarkedCurrentPage());

    // ---- Test B: Side Translation Card + SQLite translation_cache + SeriesContext ----
    auto* tb = controller.translationBridge();
    tb->setProvider("openai");
    tb->setApiKey("sk-p5-test");
    tb->setSelectedModel("gpt-4o-mini");
    tb->setTargetLanguage("tr");
    tb->setExplainEnabled(true);
    REQUIRE(tb->upsertSeriesContext("s_manga", "Vagabond", "Samurai journey", "Musashi", "Poetic"));

    const int calls_before = mock_http->chat_completions_calls.load();
    tb->translateTextForCard("雨の日", "s_manga", manga_id);
    tb->waitForIdle();
    REQUIRE(tb->cardVisible());
    REQUIRE(tb->cardTranslation() == "Yağmurlu gün");
    REQUIRE_FALSE(tb->cardExplanation().isEmpty());
    REQUIRE_FALSE(tb->cardFromCache());
    REQUIRE(mock_http->chat_completions_calls.load() == calls_before + 1);
    REQUIRE(mock_http->last_chat_request_body.find("Samurai journey") != std::string::npos);

    // Identical translation MUST come from SQLite cache with ZERO new API calls!
    tb->translateTextForCard("雨の日", "s_manga", manga_id);
    tb->waitForIdle();
    REQUIRE(tb->cardFromCache());
    REQUIRE(mock_http->chat_completions_calls.load() == calls_before + 1);

    // Manga region translation -> parses JSON array + box_2d coordinates onto page overlays & caches!
    tb->translateMangaRegionForCard(manga_id, 0, 0.1, 0.1, 0.5, 0.4, "s_manga");
    tb->waitForIdle();
    REQUIRE_FALSE(tb->cardTranslation().contains("["));
    REQUIRE(tb->cardTranslation().contains("Iıı..."));
    REQUIRE(tb->cardTranslation().contains("Neredeyim ben...?"));
    REQUIRE_FALSE(tb->cardFromCache());
    REQUIRE(mock_http->chat_completions_calls.load() == calls_before + 2);
    const QVariantList overlays = tb->pageOverlays(manga_id, 0);
    REQUIRE(overlays.size() == 2);
    REQUIRE(overlays[0].toMap()["translation"].toString() == "Iıı...");
    // box_2d [100,200,300,600] -> local [x=0.2,y=0.1,w=0.4,h=0.2] mapped into crop [0.1,0.1,0.5,0.4] -> x=0.2, y=0.14
    REQUIRE(std::abs(overlays[0].toMap()["x"].toDouble() - 0.20) < 0.01);
    REQUIRE(std::abs(overlays[0].toMap()["y"].toDouble() - 0.14) < 0.01);

    tb->translateMangaRegionForCard(manga_id, 0, 0.1, 0.1, 0.5, 0.4, "s_manga");
    tb->waitForIdle();
    REQUIRE(tb->cardFromCache());
    REQUIRE(mock_http->chat_completions_calls.load() == calls_before + 2);

    // Full-chapter batch translation (translates all pages in chapter & updates overlays)
    tb->translateChapterPages(manga_id, "s_manga");
    tb->waitForIdle();
    REQUIRE_FALSE(tb->chapterTranslateActive());
    REQUIRE(tb->chapterTranslateDone() == 2);
    REQUIRE_FALSE(tb->pageOverlays(manga_id, 0).isEmpty());
    REQUIRE_FALSE(tb->pageOverlays(manga_id, 1).isEmpty());

    // Single-page baked PNG export (from Reader)
    const auto baked_png = temp_dir / "exports" / "page1_baked.png";
    REQUIRE(tb->exportTranslatedPageImage(
        manga_id, 0, QUrl::fromLocalFile(QString::fromStdString(baked_png.string()))));
    REQUIRE(std::filesystem::exists(baked_png));
    QImage exported_img(QString::fromStdString(baked_png.string()));
    REQUIRE_FALSE(exported_img.isNull());
    REQUIRE(exported_img.width() == 120);
    REQUIRE(exported_img.height() == 180);

    // Full-chapter baked CBZ export (from Series page chapter row!)
    const auto baked_cbz = temp_dir / "exports" / "ch1_translated.cbz";
    bool export_ok = false;
    QObject::connect(tb, &TranslationBridge::chapterExportFinished,
                     [&](bool ok, const QString&) { export_ok = ok; });
    tb->exportTranslatedChapterCbz(
        manga_id, QUrl::fromLocalFile(QString::fromStdString(baked_cbz.string())));
    tb->waitForIdle();
    REQUIRE(export_ok);
    REQUIRE(std::filesystem::exists(baked_cbz));
    auto verify_cbz = controller.archiveFactory().open(baked_cbz);
    REQUIRE(verify_cbz.is_ok());
    REQUIRE(verify_cbz.value()->list_image_entries().value().size() == 2);

    mr->close();
    REQUIRE_FALSE(mr->isOpen());

    // ---- Test C: DocumentReaderBridge (MD/TXT/EPUB/DOCX/PDF) ----
    auto* dr = controller.documentReaderBridge();
    REQUIRE(dr->openItem(doc_id));
    REQUIRE(dr->isOpen());
    REQUIRE(dr->pageCount() >= 1);
    REQUIRE(dr->currentPageText().contains("Wakaru"));
    dr->search("Wakaru");
    REQUIRE_FALSE(dr->searchMatches().isEmpty());
    dr->jumpToMatch(0);
    dr->setFontFamily("Serif");
    dr->setFontSize(18);
    dr->setLineHeight(1.8);
    dr->setHorizontalMargin(72);
    dr->setPageTheme("sepia");
    REQUIRE(dr->toggleBookmark());
    REQUIRE(dr->isBookmarkedCurrentPage());
    dr->close();

    // ---- Test D: AudiobookPlayerBridge (FFmpeg chapters, speed, skip, sleep timer, resume) ----
    auto* ap = controller.audiobookPlayerBridge();
    REQUIRE(ap->openItem(audio_id, false));
    REQUIRE(ap->isLoaded());
    REQUIRE(ap->isOpen());
    REQUIRE(ap->chapters().size() == 2);
    ap->setPlaybackRate(1.5);
    REQUIRE(ap->playbackRate() == 1.5);
    ap->jumpToChapter(1);
    REQUIRE(ap->currentChapterIndex() == 1);
    REQUIRE(ap->positionSeconds() >= 2.9);
    ap->skipForward(1.5);
    REQUIRE(ap->positionSeconds() >= 4.4);
    ap->skipBackward(1.0);
    ap->setSleepTimerMinutes(15);
    REQUIRE(ap->sleepTimerActive());
    REQUIRE(ap->sleepTimerRemainingSeconds() == 900);
    ap->cancelSleepTimer();
    REQUIRE_FALSE(ap->sleepTimerActive());

    // Experimental concurrent audio keeps audiobook loaded when closing view
    tb->setExperimentalConcurrentAudio(true);
    ap->closeView(false);
    REQUIRE_FALSE(ap->isOpen());
    REQUIRE(ap->isLoaded());

    // Verify saved position resumes on reopen!
    const double saved_pos = ap->positionSeconds();
    ap->stopAndUnload();
    REQUIRE(ap->openItem(audio_id, false));
    REQUIRE(std::abs(ap->positionSeconds() - saved_pos) < 0.25);

    // ---- Test E: Full Main.qml offscreen smoke test across all Phase 5 views ----
    QQmlApplicationEngine engine;
    registerQmlEnvironment(engine, controller);
    QList<QQmlError> qml_errors;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings,
                     [&](const QList<QQmlError>& errs) { qml_errors.append(errs); });
    engine.loadFromModule("Wakaru.Desktop", "Main");
    REQUIRE_FALSE(engine.rootObjects().isEmpty());

    QObject* root_win = engine.rootObjects().first();
    // Open each reader view + side translation card + mini audio bar in QML!
    QMetaObject::invokeMethod(root_win, "openMediaItem",
                              Q_ARG(QVariant, QVariant::fromValue(manga_id)),
                              Q_ARG(QVariant, QVariant("manga")),
                              Q_ARG(QVariant, QVariant("DIR")),
                              Q_ARG(QVariant, QVariant(0)));
    QCoreApplication::processEvents();
    REQUIRE(mr->isOpen());

    QMetaObject::invokeMethod(root_win, "openMediaItem",
                              Q_ARG(QVariant, QVariant::fromValue(doc_id)),
                              Q_ARG(QVariant, QVariant("book")),
                              Q_ARG(QVariant, QVariant("MD")),
                              Q_ARG(QVariant, QVariant(0)));
    QCoreApplication::processEvents();
    REQUIRE(dr->isOpen());

    QMetaObject::invokeMethod(root_win, "openMediaItem",
                              Q_ARG(QVariant, QVariant::fromValue(audio_id)),
                              Q_ARG(QVariant, QVariant("audiobook")),
                              Q_ARG(QVariant, QVariant("MP3")),
                              Q_ARG(QVariant, QVariant(-1)));
    QCoreApplication::processEvents();
    REQUIRE(ap->isOpen());

    // Test classic Android Portrait Mobile layout at narrow 360x780 phone dimensions!
    root_win->setProperty("width", 360);
    root_win->setProperty("height", 780);
    controller.themeManager()->setCompactLayout(true);
    for (const char* mtab : {"home", "library", "bookmarks", "statistics", "settings"}) {
        QMetaObject::invokeMethod(root_win, "navigatePage", Q_ARG(QVariant, QVariant(mtab)));
        QCoreApplication::processEvents();
    }
    QMetaObject::invokeMethod(root_win, "openSeriesPage", Q_ARG(QVariant, QVariant("s_manga")));
    QCoreApplication::processEvents();
    QMetaObject::invokeMethod(root_win, "openMediaItem",
                              Q_ARG(QVariant, QVariant::fromValue(manga_id)),
                              Q_ARG(QVariant, QVariant("manga")),
                              Q_ARG(QVariant, QVariant("DIR")),
                              Q_ARG(QVariant, QVariant(0)));
    QCoreApplication::processEvents();
    controller.themeManager()->setCompactLayout(false);

    // ---- Test F: Android SAF / Qt VFS URI materialization + multi-file import ----
    {
        const auto imports_dir = temp_dir / "uri_imports";
        // Simulate a non-POSIX Qt VFS URI (like Android content:// opened through QFile)
        const QString materialized =
            materializeReadableFile(QStringLiteral(":/wakaru/i18n/tr.json"), imports_dir,
                                    QStringLiteral("lang"));
        REQUIRE(std::filesystem::exists(materialized.toStdString()));
        REQUIRE(std::filesystem::file_size(materialized.toStdString()) > 100);

        // Verify copyLocalFileToTarget writes cleanly to a new destination path
        const auto copied_dst = temp_dir / "uri_exports" / "tr_copy.json";
        REQUIRE(copyLocalFileToTarget(materialized.toStdString(),
                                      QString::fromStdString(copied_dst.string())));
        REQUIRE(std::filesystem::exists(copied_dst));
        REQUIRE(std::filesystem::file_size(copied_dst) ==
                std::filesystem::file_size(materialized.toStdString()));

        // Verify LibraryBridge::importFilesToSeries handles multiple URLs cleanly
        const auto batch_md = temp_dir / "batch_doc.md";
        {
            std::ofstream out(batch_md);
            out << "# Batch Chapter\n\nAndroid import test.";
        }
        const QList<QUrl> urls = {QUrl::fromLocalFile(QString::fromStdString(batch_md.string()))};
        REQUIRE(controller.libraryBridge()->importFilesToSeries(urls, "s_doc", "Batch 1", "book") == 1);
    }

    // ---- Test G: Bundled Mozilla CA cert extraction + Per-Series Watch Folders ----
    {
        // 1. AppController extracts :/wakaru/certs/cacert.pem into data_dir/cacert.pem & configures CurlHttpClient!
        const auto ca_file = temp_dir / "data" / "cacert.pem";
        REQUIRE(std::filesystem::exists(ca_file));
        REQUIRE(std::filesystem::file_size(ca_file) > 50000);
        REQUIRE(net::CurlHttpClient::ca_bundle_path() == ca_file.string());

        // 2. Creating a series WITHOUT a folder automatically creates & binds an empty folder!
        const QString auto_key = controller.libraryBridge()->createSeries("Auto Folder Series", "book");
        REQUIRE_FALSE(auto_key.isEmpty());
        const QVariantMap auto_info = controller.libraryBridge()->getSeriesInfo(auto_key);
        const QString auto_folder = auto_info["watchFolder"].toString();
        REQUIRE_FALSE(auto_folder.isEmpty());
        REQUIRE(std::filesystem::is_directory(auto_folder.toStdString()));

        // Dropping 2 files into that auto-created folder and calling rescanAll() adds BOTH as chapters of THAT series!
        {
            std::ofstream f1(std::filesystem::path(auto_folder.toStdString()) / "ch01.txt");
            f1 << "Chapter 1 text";
            std::ofstream f2(std::filesystem::path(auto_folder.toStdString()) / "ch02.txt");
            f2 << "Chapter 2 text";
        }
        REQUIRE(controller.libraryBridge()->rescanAll());
        const QVariantList auto_chapters = controller.libraryBridge()->itemsForSeries(auto_key);
        REQUIRE(auto_chapters.size() == 2);

        // 3. Creating a series WITH a custom folder imports all files inside strictly under THAT series (never spawning stray series!)
        const auto custom_dir = temp_dir / "custom_series_folder";
        std::filesystem::create_directories(custom_dir);
        {
            std::ofstream f1(custom_dir / "vol1.md");
            f1 << "# Vol 1";
            std::ofstream f2(custom_dir / "vol2.md");
            f2 << "# Vol 2";
        }
        const int series_before = controller.libraryBridge()->seriesList().size();
        const QString bound_key = controller.libraryBridge()->createSeries(
            "Bound Folder Series", "book", QString::fromStdString(custom_dir.string()));
        REQUIRE_FALSE(bound_key.isEmpty());
        REQUIRE(controller.libraryBridge()->seriesList().size() == series_before + 1);
        REQUIRE(controller.libraryBridge()->itemsForSeries(bound_key).size() == 2);
        REQUIRE_FALSE(controller.libraryBridge()->seriesFolders().isEmpty());
    }

    ap->stopAndUnload();
    dr->close();
    mr->close();

    for (const auto& err : qml_errors) {
        UNSCOPED_INFO("Phase 5 QML warning/error: " << err.toString().toStdString());
    }
    REQUIRE(qml_errors.isEmpty());

    std::filesystem::remove_all(temp_dir);
}
