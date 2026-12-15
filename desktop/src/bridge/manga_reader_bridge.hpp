#pragma once

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/db/repositories.hpp"
#include "wakaru/media/image_decoder.hpp"
#include "wakaru/media/page_prefetcher.hpp"
#include "wakaru/services/stats_tracker.hpp"

#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QString>

#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace wakaru::desktop {

class MangaReaderBridge final : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool isOpen READ isOpen NOTIFY sessionChanged)
    Q_PROPERTY(qint64 itemId READ itemId NOTIFY sessionChanged)
    Q_PROPERTY(QString seriesKey READ seriesKey NOTIFY sessionChanged)
    Q_PROPERTY(QString title READ title NOTIFY sessionChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY sessionChanged)
    Q_PROPERTY(int currentPage READ currentPage NOTIFY pageChanged)
    Q_PROPERTY(int sessionId READ sessionId NOTIFY sessionChanged)

    // Reading modes: "single" | "double" | "webtoon"
    Q_PROPERTY(QString readingMode READ readingMode WRITE setReadingMode NOTIFY viewSettingsChanged)
    // Reading direction: "rtl" | "ltr"
    Q_PROPERTY(QString readingDirection READ readingDirection WRITE setReadingDirection NOTIFY viewSettingsChanged)
    // Fit mode: "screen" | "width" | "height"
    Q_PROPERTY(QString fitMode READ fitMode WRITE setFitMode NOTIFY viewSettingsChanged)
    Q_PROPERTY(double zoomLevel READ zoomLevel WRITE setZoomLevel NOTIFY viewSettingsChanged)
    Q_PROPERTY(bool focusMode READ focusMode WRITE setFocusMode NOTIFY focusModeChanged)
    Q_PROPERTY(bool isBookmarkedCurrentPage READ isBookmarkedCurrentPage NOTIFY bookmarkChanged)
    Q_PROPERTY(qint64 cacheHits READ cacheHits NOTIFY pageChanged)
    Q_PROPERTY(qint64 cacheMisses READ cacheMisses NOTIFY pageChanged)
    Q_PROPERTY(int cachedPagesCount READ cachedPagesCount NOTIFY pageChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    MangaReaderBridge(db::ILibraryRepository& library_repo,
                      db::IProgressRepository& progress_repo,
                      db::IBookmarkRepository& bookmark_repo,
                      archive::IArchiveFactory& archive_factory,
                      services::IStatsTracker& stats_tracker,
                      QString prefs_path = {},
                      QObject* parent = nullptr);
    ~MangaReaderBridge() override;

    [[nodiscard]] bool isOpen() const noexcept { return is_open_; }
    [[nodiscard]] qint64 itemId() const noexcept { return item_id_; }
    [[nodiscard]] QString seriesKey() const { return series_key_; }
    [[nodiscard]] QString title() const { return title_; }
    [[nodiscard]] int pageCount() const noexcept { return page_count_; }
    [[nodiscard]] int currentPage() const noexcept { return current_page_; }
    [[nodiscard]] int sessionId() const noexcept { return session_id_; }

    [[nodiscard]] QString readingMode() const { return reading_mode_; }
    [[nodiscard]] QString readingDirection() const { return reading_direction_; }
    [[nodiscard]] QString fitMode() const { return fit_mode_; }
    [[nodiscard]] double zoomLevel() const noexcept { return zoom_level_; }
    [[nodiscard]] bool focusMode() const noexcept { return focus_mode_; }
    [[nodiscard]] bool isBookmarkedCurrentPage() const noexcept { return is_bookmarked_current_; }
    [[nodiscard]] qint64 cacheHits() const;
    [[nodiscard]] qint64 cacheMisses() const;
    [[nodiscard]] int cachedPagesCount() const;
    [[nodiscard]] QString lastError() const { return last_error_; }

    void setReadingMode(const QString& mode);
    void setReadingDirection(const QString& direction);
    void setFitMode(const QString& mode);
    void setZoomLevel(double zoom);
    void setFocusMode(bool enabled);

    Q_INVOKABLE bool openItem(qint64 item_id, int start_page = -1);
    Q_INVOKABLE void close();
    Q_INVOKABLE void goToPage(int page_index);
    Q_INVOKABLE void nextPage();
    Q_INVOKABLE void prevPage();
    Q_INVOKABLE void stepVisualLeft();
    Q_INVOKABLE void stepVisualRight();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void resetZoom();
    Q_INVOKABLE void toggleFocusMode();
    Q_INVOKABLE bool toggleBookmark();
    Q_INVOKABLE QString pageImageUrl(int page_index) const;
    Q_INVOKABLE void waitPrefetchIdle();

    // Thread-safe RAM page access used by MangaPageImageProvider and TranslationBridge.
    [[nodiscard]] QImage renderPageImage(int session_id, int page_index) const;
    [[nodiscard]] std::vector<std::uint8_t> extractRegionPngBytes(int page_index,
                                                                  double x_norm,
                                                                  double y_norm,
                                                                  double w_norm,
                                                                  double h_norm) const;

signals:
    void sessionChanged();
    void pageChanged();
    void viewSettingsChanged();
    void focusModeChanged();
    void bookmarkChanged();
    void progressUpdated();
    void lastErrorChanged();

private:
    void persistProgress();
    void refreshBookmarkState();
    void loadPrefs();
    void savePrefs() const;
    void setLastError(const QString& err);

    db::ILibraryRepository& library_repo_;
    db::IProgressRepository& progress_repo_;
    db::IBookmarkRepository& bookmark_repo_;
    archive::IArchiveFactory& archive_factory_;
    services::IStatsTracker& stats_tracker_;
    QString prefs_path_;

    std::shared_ptr<const media::IImageDecoder> decoder_;
    mutable std::mutex prefetcher_mutex_;
    std::unique_ptr<media::AsyncPagePrefetcher> prefetcher_;
    int active_session_id_ = 0;

    bool is_open_ = false;
    qint64 item_id_ = 0;
    QString series_key_;
    QString title_;
    int page_count_ = 0;
    int current_page_ = 0;
    int session_id_ = 0;

    QString reading_mode_ = QStringLiteral("single");
    QString reading_direction_ = QStringLiteral("rtl");
    QString fit_mode_ = QStringLiteral("screen");
    double zoom_level_ = 1.0;
    bool focus_mode_ = false;
    bool is_bookmarked_current_ = false;
    bool stats_session_owned_ = false;
    QString last_error_;
};

// Serves RAM-cached RGBA8888 pages straight from AsyncPagePrefetcher + LruPageCache.
class MangaPageImageProvider final : public QQuickImageProvider {
public:
    explicit MangaPageImageProvider(MangaReaderBridge& bridge);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    MangaReaderBridge& bridge_;
};

}  // namespace wakaru::desktop
