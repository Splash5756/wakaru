#pragma once

#include "bridge/secret_store.hpp"

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/db/repositories.hpp"
#include "wakaru/net/http_client.hpp"
#include "wakaru/services/stats_tracker.hpp"
#include "wakaru/translation/translator_interface.hpp"

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace wakaru::desktop {

class MangaReaderBridge;

class TranslationBridge final : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool hasApiConfigured READ hasApiConfigured NOTIFY configChanged)
    // Model family: "local" | "openai" (ChatGPT) | "gemini" | "other"
    Q_PROPERTY(QString provider READ provider WRITE setProvider NOTIFY configChanged)
    Q_PROPERTY(QString apiKey READ apiKey WRITE setApiKey NOTIFY configChanged)
    Q_PROPERTY(QString baseUrl READ baseUrl WRITE setBaseUrl NOTIFY configChanged)
    Q_PROPERTY(QString selectedModel READ selectedModel WRITE setSelectedModel NOTIFY configChanged)
    Q_PROPERTY(QString modelSearchFilter READ modelSearchFilter WRITE setModelSearchFilter NOTIFY modelsChanged)
    Q_PROPERTY(QVariantList models READ models NOTIFY modelsChanged)
    Q_PROPERTY(QVariantList filteredModels READ filteredModels NOTIFY modelsChanged)

    // Local AI model file paths ("all_in_one" or "split" OCR + Translator)
    Q_PROPERTY(QString localMode READ localMode WRITE setLocalMode NOTIFY configChanged)
    Q_PROPERTY(QString localAllInOneModelPath READ localAllInOneModelPath WRITE setLocalAllInOneModelPath NOTIFY configChanged)
    Q_PROPERTY(QString localOcrModelPath READ localOcrModelPath WRITE setLocalOcrModelPath NOTIFY configChanged)
    Q_PROPERTY(QString localTranslatorModelPath READ localTranslatorModelPath WRITE setLocalTranslatorModelPath NOTIFY configChanged)

    Q_PROPERTY(qint64 cacheCount READ cacheCount NOTIFY dataChanged)
    Q_PROPERTY(QVariantList seriesContexts READ seriesContexts NOTIFY dataChanged)
    Q_PROPERTY(bool experimentalConcurrentAudio READ experimentalConcurrentAudio
                   WRITE setExperimentalConcurrentAudio NOTIFY configChanged)
    Q_PROPERTY(QString targetLanguage READ targetLanguage WRITE setTargetLanguage NOTIFY configChanged)
    Q_PROPERTY(bool explainEnabled READ explainEnabled WRITE setExplainEnabled NOTIFY configChanged)
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY lastStatusChanged)

    // Side Translation Card state (non-overlay floating panel beside manga/book content)
    Q_PROPERTY(bool cardVisible READ cardVisible NOTIFY cardChanged)
    Q_PROPERTY(bool cardBusy READ cardBusy NOTIFY cardChanged)
    Q_PROPERTY(QString cardOriginal READ cardOriginal NOTIFY cardChanged)
    Q_PROPERTY(QString cardTranslation READ cardTranslation NOTIFY cardChanged)
    Q_PROPERTY(QString cardExplanation READ cardExplanation NOTIFY cardChanged)
    Q_PROPERTY(QString cardProvider READ cardProvider NOTIFY cardChanged)
    Q_PROPERTY(QString cardModel READ cardModel NOTIFY cardChanged)
    Q_PROPERTY(bool cardFromCache READ cardFromCache NOTIFY cardChanged)
    Q_PROPERTY(QString cardError READ cardError NOTIFY cardChanged)

    // In-place manga bubble overlays (coordinates returned by AI model!)
    Q_PROPERTY(int overlayRevision READ overlayRevision NOTIFY overlaysChanged)
    Q_PROPERTY(bool showOverlaysOnImage READ showOverlaysOnImage WRITE setShowOverlaysOnImage NOTIFY overlaysChanged)

    // Full-chapter batch translation state
    Q_PROPERTY(bool chapterTranslateActive READ chapterTranslateActive NOTIFY chapterTranslateChanged)
    Q_PROPERTY(int chapterTranslateDone READ chapterTranslateDone NOTIFY chapterTranslateChanged)
    Q_PROPERTY(int chapterTranslateTotal READ chapterTranslateTotal NOTIFY chapterTranslateChanged)

public:
    TranslationBridge(std::shared_ptr<net::IHttpClient> http_client,
                      db::ITranslationCacheRepository& cache_repo,
                      db::ISeriesContextRepository& context_repo,
                      QString config_path = {},
                      db::ILibraryRepository* library_repo = nullptr,
                      archive::IArchiveFactory* archive_factory = nullptr,
                      SecretStore* secret_store = nullptr,
                      services::IStatsTracker* stats_tracker = nullptr,
                      QObject* parent = nullptr);
    ~TranslationBridge() override;

    void setMangaReaderBridge(MangaReaderBridge* reader) noexcept { manga_reader_ = reader; }

    [[nodiscard]] bool busy() const noexcept { return active_tasks_.load() > 0; }
    [[nodiscard]] bool hasApiConfigured() const noexcept {
        return provider_ != QStringLiteral("local") && !api_key_.trimmed().isEmpty();
    }
    [[nodiscard]] QString provider() const { return provider_; }
    [[nodiscard]] QString apiKey() const { return api_key_; }
    [[nodiscard]] QString baseUrl() const { return base_url_; }
    [[nodiscard]] QString selectedModel() const { return selected_model_; }
    [[nodiscard]] QString modelSearchFilter() const { return model_search_filter_; }
    [[nodiscard]] QVariantList models() const { return models_; }
    [[nodiscard]] QVariantList filteredModels() const { return filtered_models_; }
    [[nodiscard]] QString localMode() const { return local_mode_; }
    [[nodiscard]] QString localAllInOneModelPath() const { return local_all_in_one_path_; }
    [[nodiscard]] QString localOcrModelPath() const { return local_ocr_path_; }
    [[nodiscard]] QString localTranslatorModelPath() const { return local_translator_path_; }
    [[nodiscard]] qint64 cacheCount() const noexcept { return cache_count_; }
    [[nodiscard]] QVariantList seriesContexts() const { return series_contexts_; }
    [[nodiscard]] bool experimentalConcurrentAudio() const noexcept {
        return experimental_concurrent_audio_;
    }
    [[nodiscard]] QString targetLanguage() const { return target_language_; }
    [[nodiscard]] bool explainEnabled() const noexcept { return explain_enabled_; }
    [[nodiscard]] QString lastStatus() const { return last_status_; }

    [[nodiscard]] bool cardVisible() const noexcept { return card_visible_; }
    [[nodiscard]] bool cardBusy() const noexcept { return card_busy_; }
    [[nodiscard]] QString cardOriginal() const { return card_original_; }
    [[nodiscard]] QString cardTranslation() const { return card_translation_; }
    [[nodiscard]] QString cardExplanation() const { return card_explanation_; }
    [[nodiscard]] QString cardProvider() const { return card_provider_; }
    [[nodiscard]] QString cardModel() const { return card_model_; }
    [[nodiscard]] bool cardFromCache() const noexcept { return card_from_cache_; }
    [[nodiscard]] QString cardError() const { return card_error_; }
    [[nodiscard]] int overlayRevision() const noexcept { return overlay_revision_; }
    [[nodiscard]] bool showOverlaysOnImage() const noexcept { return show_overlays_on_image_; }
    [[nodiscard]] bool chapterTranslateActive() const noexcept { return chapter_translate_active_; }
    [[nodiscard]] int chapterTranslateDone() const noexcept { return chapter_translate_done_; }
    [[nodiscard]] int chapterTranslateTotal() const noexcept { return chapter_translate_total_; }

    void setProvider(const QString& p);
    void setApiKey(const QString& key);
    void setBaseUrl(const QString& url);
    void setSelectedModel(const QString& model);
    void setModelSearchFilter(const QString& filter);
    void setLocalMode(const QString& mode);
    void setLocalAllInOneModelPath(const QString& path);
    void setLocalOcrModelPath(const QString& path);
    void setLocalTranslatorModelPath(const QString& path);
    void setExperimentalConcurrentAudio(bool enabled);
    void setTargetLanguage(const QString& lang);
    void setExplainEnabled(bool enabled);
    void setShowOverlaysOnImage(bool show);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void fetchModels();
    Q_INVOKABLE bool clearCache();
    Q_INVOKABLE QVariantMap getSeriesContext(const QString& series_key) const;
    Q_INVOKABLE bool upsertSeriesContext(const QString& series_key,
                                         const QString& title,
                                         const QString& synopsis,
                                         const QString& characters,
                                         const QString& tone);
    Q_INVOKABLE bool removeSeriesContext(const QString& series_key);
    Q_INVOKABLE void summarizeSeriesWithAi(const QString& series_key, const QString& series_title);
    Q_INVOKABLE void summarizeChapterWithAi(const QString& series_title,
                                            const QString& chapter_title,
                                            qint64 item_id,
                                            bool send_full_chapter);
    Q_INVOKABLE QString urlToLocalFile(const QUrl& url) const;

    // Phase 5 Side Translation Card entry points (SQLite cached + SeriesContext injected + async!)
    Q_INVOKABLE void translateTextForCard(const QString& text,
                                          const QString& series_key = {},
                                          qint64 item_id = 0,
                                          bool bypass_cache = false);
    Q_INVOKABLE void translateMangaRegionForCard(qint64 item_id,
                                                 int page_index,
                                                 double x_norm,
                                                 double y_norm,
                                                 double w_norm,
                                                 double h_norm,
                                                 const QString& series_key = {},
                                                 bool bypass_cache = false);
    Q_INVOKABLE void retranslateCard();
    Q_INVOKABLE void closeTranslationCard();
    Q_INVOKABLE void copyTranslationToClipboard();
    Q_INVOKABLE QVariantList pageOverlays(qint64 item_id, int page_index) const;
    Q_INVOKABLE void inspectOverlayBubble(const QString& original,
                                          const QString& translation,
                                          const QString& explanation);
    Q_INVOKABLE void clearPageOverlays(qint64 item_id, int page_index);

    // Full-chapter sequential translation (uses SQLite cache + updates overlays page-by-page)
    Q_INVOKABLE void translateChapterPages(qint64 item_id, const QString& series_key = {});
    Q_INVOKABLE void cancelChapterTranslation();

    // Baked translated image & chapter CBZ exporters
    Q_INVOKABLE bool exportTranslatedPageImage(qint64 item_id,
                                               int page_index,
                                               const QUrl& dest_url);
    Q_INVOKABLE void exportTranslatedChapterCbz(qint64 item_id, const QUrl& dest_url);

    void waitForIdle(int timeout_ms = 10000);

signals:
    void busyChanged();
    void configChanged();
    void modelsChanged();
    void dataChanged();
    void cardChanged();
    void overlaysChanged();
    void chapterTranslateChanged();
    void chapterExportFinished(bool ok, const QString& status);
    void lastStatusChanged();
    void aiSeriesSummaryReady(const QString& seriesKey,
                              const QString& synopsis,
                              const QString& characters,
                              const QString& tone);
    void aiChapterSummaryReady(qint64 itemId, const QString& summary);

private:
    void dispatchCardTranslation(translation::TranslationRequest req,
                                 bool bypass_cache,
                                 qint64 overlay_item_id = 0,
                                 int overlay_page_index = -1,
                                 std::optional<std::array<double, 4>> crop_region = std::nullopt);
    void storePageOverlays(qint64 item_id,
                           int page_index,
                           const std::vector<translation::TranslatedRegion>& regions,
                           const QString& fallback_original,
                           const QString& fallback_translation,
                           const QString& fallback_explanation,
                           const std::optional<std::array<double, 4>>& crop_region);
    void advanceChapterTranslation();
    void loadOverlays();
    void saveOverlays() const;
    static std::string overlayKey(qint64 item_id, int page_index);
    std::optional<SeriesContext> resolveCombinedContext(const QString& series_key,
                                                        qint64 item_id) const;
    void rebuildFilteredModels();
    void loadApiKeyForActiveProvider();
    void saveConfig();
    void loadConfig();
    void setLastStatus(const QString& status);

    std::shared_ptr<net::IHttpClient> http_client_;
    db::ITranslationCacheRepository& cache_repo_;
    db::ISeriesContextRepository& context_repo_;
    QString config_path_;
    db::ILibraryRepository* library_repo_ = nullptr;
    archive::IArchiveFactory* archive_factory_ = nullptr;
    SecretStore* secret_store_ = nullptr;
    services::IStatsTracker* stats_tracker_ = nullptr;
    MangaReaderBridge* manga_reader_ = nullptr;

    std::atomic<int> active_tasks_{0};
    QString provider_ = QStringLiteral("openai");
    QString api_key_;
    QString base_url_;
    QString selected_model_;
    QString model_search_filter_;
    QVariantList models_;
    QVariantList filtered_models_;

    QString local_mode_ = QStringLiteral("all_in_one");
    QString local_all_in_one_path_;
    QString local_ocr_path_;
    QString local_translator_path_;

    qint64 cache_count_ = 0;
    QVariantList series_contexts_;
    bool experimental_concurrent_audio_ = false;
    QString target_language_ = QStringLiteral("tr");
    bool explain_enabled_ = false;
    QString last_status_;

    // Side card state
    bool card_visible_ = false;
    bool card_busy_ = false;
    QString card_original_;
    QString card_translation_;
    QString card_explanation_;
    QString card_provider_;
    QString card_model_;
    bool card_from_cache_ = false;
    QString card_error_;
    std::optional<translation::TranslationRequest> last_card_request_;
    qint64 last_card_item_id_ = 0;
    int last_card_page_index_ = -1;
    std::optional<std::array<double, 4>> last_card_crop_region_;
    QString last_card_series_key_;

    bool show_overlays_on_image_ = true;
    int overlay_revision_ = 0;
    QString overlays_path_;
    std::unordered_map<std::string, QVariantList> page_overlays_;

    // Chapter batch translation state
    bool chapter_translate_active_ = false;
    bool chapter_translate_cancelled_ = false;
    qint64 chapter_translate_item_id_ = 0;
    QString chapter_translate_series_key_;
    int chapter_translate_done_ = 0;
    int chapter_translate_total_ = 0;
};

}  // namespace wakaru::desktop
