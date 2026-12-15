#pragma once

#include "bridge/secret_store.hpp"

#include "wakaru/library/library_scanner.hpp"
#include "wakaru/net/http_client.hpp"
#include "wakaru/source/mangadex_source.hpp"
#include "wakaru/source/tracker_interface.hpp"
#include "wakaru/source/web_image_extractor.hpp"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <filesystem>
#include <memory>

namespace wakaru::desktop {

class WebSourceBridge final : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString busyMessage READ busyMessage NOTIFY busyChanged)
    Q_PROPERTY(QVariantList activeDownloads READ activeDownloads NOTIFY downloadsChanged)
    Q_PROPERTY(int activeDownloadCount READ activeDownloadCount NOTIFY downloadsChanged)
    Q_PROPERTY(QString webPageUrl READ webPageUrl NOTIFY webImagesChanged)
    Q_PROPERTY(QString webPageTitle READ webPageTitle NOTIFY webImagesChanged)
    Q_PROPERTY(QVariantList webImages READ webImages NOTIFY webImagesChanged)
    Q_PROPERTY(QVariantList mangaDexResults READ mangaDexResults NOTIFY mangaDexChanged)
    Q_PROPERTY(QString selectedMangaTitle READ selectedMangaTitle NOTIFY mangaDexChaptersChanged)
    Q_PROPERTY(QVariantList mangaDexChapters READ mangaDexChapters NOTIFY mangaDexChaptersChanged)
    Q_PROPERTY(QVariantList trackerResults READ trackerResults NOTIFY trackerResultsChanged)
    Q_PROPERTY(QVariantMap lastUpdateCheck READ lastUpdateCheck NOTIFY updateCheckChanged)
    Q_PROPERTY(QVariantList homeNews READ homeNews NOTIFY homeFeedChanged)
    Q_PROPERTY(QVariantList trackedUpdates READ trackedUpdates NOTIFY trackedUpdatesChanged)
    Q_PROPERTY(QString malClientId READ malClientId WRITE setMalClientId NOTIFY accountsChanged)
    Q_PROPERTY(QString malAccessToken READ malAccessToken WRITE setMalAccessToken NOTIFY accountsChanged)
    Q_PROPERTY(QString anilistToken READ anilistToken WRITE setAnilistToken NOTIFY accountsChanged)
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY lastStatusChanged)

public:
    WebSourceBridge(std::shared_ptr<net::IHttpClient> http_client,
                    library::ILibraryScanner& scanner,
                    std::filesystem::path downloads_dir,
                    SecretStore* secret_store = nullptr,
                    QString legacy_accounts_path = {},
                    QObject* parent = nullptr);
    ~WebSourceBridge() override;

    [[nodiscard]] bool busy() const noexcept { return active_tasks_.load() > 0; }
    [[nodiscard]] QString busyMessage() const { return busy_message_; }
    [[nodiscard]] QVariantList activeDownloads() const { return downloads_; }
    [[nodiscard]] int activeDownloadCount() const noexcept { return active_downloads_.load(); }
    [[nodiscard]] QString webPageUrl() const { return web_page_url_; }
    [[nodiscard]] QString webPageTitle() const { return web_page_title_; }
    [[nodiscard]] QVariantList webImages() const { return web_images_; }
    [[nodiscard]] QVariantList mangaDexResults() const { return mangadex_results_; }
    [[nodiscard]] QString selectedMangaTitle() const { return selected_manga_title_; }
    [[nodiscard]] QVariantList mangaDexChapters() const { return mangadex_chapters_; }
    [[nodiscard]] QVariantList trackerResults() const { return tracker_results_; }
    [[nodiscard]] QVariantMap lastUpdateCheck() const { return last_update_check_; }
    [[nodiscard]] QVariantList homeNews() const { return home_news_; }
    [[nodiscard]] QVariantList trackedUpdates() const { return tracked_updates_; }
    [[nodiscard]] QString malClientId() const { return mal_client_id_; }
    [[nodiscard]] QString malAccessToken() const { return mal_access_token_; }
    [[nodiscard]] QString anilistToken() const { return anilist_token_; }
    [[nodiscard]] QString lastStatus() const { return last_status_; }

    void setMalClientId(const QString& v);
    void setMalAccessToken(const QString& v);
    void setAnilistToken(const QString& v);

    Q_INVOKABLE void fetchWebImages(const QString& url);
    Q_INVOKABLE void downloadWebImagesToLibrary(const QString& title = {},
                                                const QString& target_series_key = {});
    Q_INVOKABLE void downloadSelectedWebImagesToLibrary(const QStringList& selected_urls,
                                                        const QString& title = {},
                                                        const QString& target_series_key = {});
    Q_INVOKABLE void searchMangaDex(const QString& query, int limit = 15);
    Q_INVOKABLE void loadMangaDexChapters(const QString& manga_id,
                                          const QString& manga_title = {},
                                          const QString& language = QStringLiteral("en"));
    Q_INVOKABLE void downloadMangaDexChapter(const QString& manga_title,
                                             const QString& chapter_id,
                                             const QString& chapter_number,
                                             const QString& target_series_key = {},
                                             const QString& custom_chapter_title = {});
    Q_INVOKABLE void searchTracker(const QString& provider, const QString& query, int limit = 10);
    Q_INVOKABLE void checkTrackerUpdates(const QString& provider,
                                         const QString& media_id,
                                         int local_chapter);
    Q_INVOKABLE void refreshHomeFeed();
    Q_INVOKABLE void checkTrackedSeriesList(const QVariantList& series_list);
    Q_INVOKABLE void dismissDownload(int download_id);
    Q_INVOKABLE void clearFinishedDownloads();
    Q_INVOKABLE QString previewImageUrl(const QString& image_url) const;

    // Blocks cleanly while pumping Qt events until background network tasks settle (tests).
    void waitForIdle(int timeout_ms = 10000);

signals:
    void busyChanged();
    void downloadsChanged();
    void webImagesChanged();
    void mangaDexChanged();
    void mangaDexChaptersChanged();
    void trackerResultsChanged();
    void updateCheckChanged();
    void homeFeedChanged();
    void trackedUpdatesChanged();
    void accountsChanged();
    void lastStatusChanged();
    void libraryUpdated();
    void itemImported(qint64 itemId, const QString& targetSeriesKey, const QString& customTitle);

private:
    void beginTask(const QString& message);
    void endTask();
    int startDownloadEntry(const QString& title, int total_pages);
    void updateDownloadEntry(int id, int completed, int total, const QString& status, const QString& message = {});
    void setBusyMessage(const QString& message);
    void setLastStatus(const QString& status);
    void loadAccounts();
    void saveAccounts() const;

    std::shared_ptr<net::IHttpClient> http_client_;
    library::ILibraryScanner& scanner_;
    std::filesystem::path downloads_dir_;
    SecretStore* secret_store_ = nullptr;
    QString accounts_path_;

    std::atomic<int> active_tasks_{0};
    std::atomic<int> active_downloads_{0};
    int next_download_id_ = 1;
    QVariantList downloads_;
    QString busy_message_;
    QString web_page_url_;
    QString web_page_title_;
    QVariantList web_images_;
    QVariantList mangadex_results_;
    QString selected_manga_title_;
    QVariantList mangadex_chapters_;
    QVariantList tracker_results_;
    QVariantMap last_update_check_;
    QVariantList home_news_;
    QVariantList tracked_updates_;
    QString mal_client_id_;
    QString mal_access_token_;
    QString anilist_token_;
    QString last_status_;
};

}  // namespace wakaru::desktop
