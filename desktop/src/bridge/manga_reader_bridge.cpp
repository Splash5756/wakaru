#include "bridge/manga_reader_bridge.hpp"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>

namespace wakaru::desktop {

namespace {

media::PrefetchConfig default_reader_prefetch_config() {
    media::PrefetchConfig cfg;
    cfg.max_cache_bytes = 256u * 1024u * 1024u;
    cfg.prefetch_ahead = 4;  // Automatically prepares 4 pages ahead in RAM
    cfg.prefetch_behind = 1;
    cfg.worker_threads = 2;
    return cfg;
}

}  // namespace

MangaReaderBridge::MangaReaderBridge(db::ILibraryRepository& library_repo,
                                     db::IProgressRepository& progress_repo,
                                     db::IBookmarkRepository& bookmark_repo,
                                     archive::IArchiveFactory& archive_factory,
                                     services::IStatsTracker& stats_tracker,
                                     QString prefs_path,
                                     QObject* parent)
    : QObject(parent),
      library_repo_(library_repo),
      progress_repo_(progress_repo),
      bookmark_repo_(bookmark_repo),
      archive_factory_(archive_factory),
      stats_tracker_(stats_tracker),
      prefs_path_(std::move(prefs_path)),
      decoder_(std::make_shared<media::NativeImageDecoder>()),
      prefetcher_(std::make_unique<media::AsyncPagePrefetcher>(
          decoder_, default_reader_prefetch_config())) {
    loadPrefs();
}

MangaReaderBridge::~MangaReaderBridge() {
    close();
    if (prefetcher_) {
        prefetcher_->shutdown();
    }
}

qint64 MangaReaderBridge::cacheHits() const {
    std::lock_guard<std::mutex> lk(prefetcher_mutex_);
    return prefetcher_ ? static_cast<qint64>(prefetcher_->cache_stats().hits) : 0;
}

qint64 MangaReaderBridge::cacheMisses() const {
    std::lock_guard<std::mutex> lk(prefetcher_mutex_);
    return prefetcher_ ? static_cast<qint64>(prefetcher_->cache_stats().misses) : 0;
}

int MangaReaderBridge::cachedPagesCount() const {
    std::lock_guard<std::mutex> lk(prefetcher_mutex_);
    return prefetcher_ ? static_cast<int>(prefetcher_->cache_stats().entry_count) : 0;
}

void MangaReaderBridge::setLastError(const QString& err) {
    if (last_error_ != err) {
        last_error_ = err;
        emit lastErrorChanged();
    }
}

void MangaReaderBridge::loadPrefs() {
    if (prefs_path_.isEmpty() || !QFileInfo::exists(prefs_path_)) return;
    QFile file(prefs_path_);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();

    const QString rm = obj.value(QStringLiteral("readingMode")).toString();
    if (rm == QStringLiteral("single") || rm == QStringLiteral("double") ||
        rm == QStringLiteral("webtoon")) {
        reading_mode_ = rm;
    }
    const QString rd = obj.value(QStringLiteral("readingDirection")).toString();
    if (rd == QStringLiteral("rtl") || rd == QStringLiteral("ltr")) {
        reading_direction_ = rd;
    }
    const QString fm = obj.value(QStringLiteral("fitMode")).toString();
    if (fm == QStringLiteral("screen") || fm == QStringLiteral("width") ||
        fm == QStringLiteral("height")) {
        fit_mode_ = fm;
    }
}

void MangaReaderBridge::savePrefs() const {
    if (prefs_path_.isEmpty()) return;
    QJsonObject obj;
    obj[QStringLiteral("readingMode")] = reading_mode_;
    obj[QStringLiteral("readingDirection")] = reading_direction_;
    obj[QStringLiteral("fitMode")] = fit_mode_;
    QDir().mkpath(QFileInfo(prefs_path_).absolutePath());
    QFile file(prefs_path_);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    }
}

void MangaReaderBridge::setReadingMode(const QString& mode) {
    const QString m = mode.trimmed().toLower();
    if (m != QStringLiteral("single") && m != QStringLiteral("double") &&
        m != QStringLiteral("webtoon")) {
        return;
    }
    if (reading_mode_ == m) return;
    reading_mode_ = m;
    savePrefs();
    emit viewSettingsChanged();
}

void MangaReaderBridge::setReadingDirection(const QString& direction) {
    const QString d = direction.trimmed().toLower();
    if (d != QStringLiteral("rtl") && d != QStringLiteral("ltr")) return;
    if (reading_direction_ == d) return;
    reading_direction_ = d;
    savePrefs();
    emit viewSettingsChanged();
}

void MangaReaderBridge::setFitMode(const QString& mode) {
    const QString m = mode.trimmed().toLower();
    if (m != QStringLiteral("screen") && m != QStringLiteral("width") &&
        m != QStringLiteral("height")) {
        return;
    }
    if (fit_mode_ == m) return;
    fit_mode_ = m;
    zoom_level_ = 1.0;
    savePrefs();
    emit viewSettingsChanged();
}

void MangaReaderBridge::setZoomLevel(double zoom) {
    const double clamped = std::clamp(zoom, 0.5, 4.0);
    if (std::abs(zoom_level_ - clamped) < 0.001) return;
    zoom_level_ = clamped;
    emit viewSettingsChanged();
}

void MangaReaderBridge::setFocusMode(bool enabled) {
    if (focus_mode_ == enabled) return;
    focus_mode_ = enabled;
    emit focusModeChanged();
}

bool MangaReaderBridge::openItem(qint64 item_id, int start_page) {
    setLastError({});

    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) {
        setLastError(QStringLiteral("Manga item not found in library"));
        return false;
    }
    const LibraryItem& item = *found.value();
    const std::string path =
        !item.managed_path.empty() && std::filesystem::exists(item.managed_path)
            ? item.managed_path
            : item.source_path;

    auto opened = archive_factory_.open(path);
    if (!opened) {
        setLastError(QString::fromStdString(opened.error().message));
        return false;
    }

    std::shared_ptr<const archive::IArchive> shared_archive = std::move(opened.value());
    int total = 0;
    {
        std::lock_guard<std::mutex> lk(prefetcher_mutex_);
        auto set_res = prefetcher_->set_archive(shared_archive);
        if (!set_res) {
            setLastError(QString::fromStdString(set_res.error().message));
            return false;
        }
        total = static_cast<int>(prefetcher_->page_count());
        if (total <= 0) {
            setLastError(QStringLiteral("No readable image pages found in archive"));
            return false;
        }
        ++active_session_id_;
        session_id_ = active_session_id_;
    }

    if (is_open_ && stats_session_owned_ && stats_tracker_.has_active_session()) {
        (void)stats_tracker_.end_session();
        stats_session_owned_ = false;
    }

    is_open_ = true;
    item_id_ = item.id;
    series_key_ = QString::fromStdString(item.series_key);
    title_ = QString::fromStdString(item.title);
    page_count_ = total;
    zoom_level_ = 1.0;
    focus_mode_ = false;

    int initial_page = start_page;
    if (initial_page < 0) {
        if (auto prog = progress_repo_.find_by_item_id(item.id);
            prog.is_ok() && prog.value().has_value()) {
            initial_page = prog.value()->page_index;
        } else {
            initial_page = 0;
        }
    }
    current_page_ = std::clamp(initial_page, 0, std::max(0, page_count_ - 1));

    if (!stats_tracker_.has_active_session()) {
        (void)stats_tracker_.start_session(item.id, MediaType::Manga);
        stats_session_owned_ = true;
    }

    {
        std::lock_guard<std::mutex> lk(prefetcher_mutex_);
        prefetcher_->prefetch_around(static_cast<std::size_t>(current_page_));
    }

    persistProgress();
    refreshBookmarkState();

    emit sessionChanged();
    emit pageChanged();
    emit viewSettingsChanged();
    emit focusModeChanged();
    return true;
}

void MangaReaderBridge::close() {
    if (!is_open_) return;

    persistProgress();
    if (stats_session_owned_ && stats_tracker_.has_active_session()) {
        (void)stats_tracker_.end_session();
        stats_session_owned_ = false;
    }

    is_open_ = false;
    focus_mode_ = false;
    item_id_ = 0;
    series_key_.clear();
    title_.clear();
    page_count_ = 0;
    current_page_ = 0;
    is_bookmarked_current_ = false;

    emit focusModeChanged();
    emit sessionChanged();
    emit progressUpdated();
}

void MangaReaderBridge::goToPage(int page_index) {
    if (!is_open_ || page_count_ <= 0) return;
    const int clamped = std::clamp(page_index, 0, page_count_ - 1);
    if (clamped == current_page_) return;

    const int delta = std::abs(clamped - current_page_);
    current_page_ = clamped;
    if (stats_session_owned_) {
        stats_tracker_.record_pages_read(std::min(delta, 2));
    }

    {
        std::lock_guard<std::mutex> lk(prefetcher_mutex_);
        prefetcher_->prefetch_around(static_cast<std::size_t>(current_page_));
    }

    persistProgress();
    refreshBookmarkState();
    emit pageChanged();
}

void MangaReaderBridge::nextPage() {
    if (!is_open_ || page_count_ <= 0) return;
    const int step = (reading_mode_ == QStringLiteral("double")) ? 2 : 1;
    goToPage(current_page_ + step);
}

void MangaReaderBridge::prevPage() {
    if (!is_open_ || page_count_ <= 0) return;
    const int step = (reading_mode_ == QStringLiteral("double")) ? 2 : 1;
    goToPage(current_page_ - step);
}

void MangaReaderBridge::stepVisualLeft() {
    if (reading_direction_ == QStringLiteral("rtl")) {
        nextPage();
    } else {
        prevPage();
    }
}

void MangaReaderBridge::stepVisualRight() {
    if (reading_direction_ == QStringLiteral("rtl")) {
        prevPage();
    } else {
        nextPage();
    }
}

void MangaReaderBridge::zoomIn() {
    setZoomLevel(std::round((zoom_level_ + 0.25) * 100.0) / 100.0);
}

void MangaReaderBridge::zoomOut() {
    setZoomLevel(std::round((zoom_level_ - 0.25) * 100.0) / 100.0);
}

void MangaReaderBridge::resetZoom() {
    setZoomLevel(1.0);
}

void MangaReaderBridge::toggleFocusMode() {
    setFocusMode(!focus_mode_);
}

bool MangaReaderBridge::toggleBookmark() {
    if (!is_open_ || item_id_ <= 0) return false;
    auto list = bookmark_repo_.list_by_item(item_id_);
    if (list.is_ok()) {
        for (const auto& bm : list.value()) {
            if (bm.page_index == current_page_) {
                (void)bookmark_repo_.remove(bm.id);
                refreshBookmarkState();
                emit progressUpdated();
                return false;
            }
        }
    }

    Bookmark bm;
    bm.item_id = item_id_;
    bm.page_index = current_page_;
    bm.label = (title_ + QStringLiteral(" · p.%1").arg(current_page_ + 1)).toStdString();
    (void)bookmark_repo_.add(std::move(bm));
    refreshBookmarkState();
    emit progressUpdated();
    return true;
}

QString MangaReaderBridge::pageImageUrl(int page_index) const {
    if (!is_open_ || page_index < 0 || page_index >= page_count_) return {};
    return QStringLiteral("image://mangapage/%1/%2").arg(session_id_).arg(page_index);
}

void MangaReaderBridge::waitPrefetchIdle() {
    std::lock_guard<std::mutex> lk(prefetcher_mutex_);
    if (prefetcher_) {
        prefetcher_->wait_idle();
    }
}

QImage MangaReaderBridge::renderPageImage(int session_id, int page_index) const {
    std::shared_ptr<const media::DecodedImage> decoded;
    {
        std::lock_guard<std::mutex> lk(prefetcher_mutex_);
        if (!prefetcher_ || session_id != active_session_id_ || page_index < 0 ||
            static_cast<std::size_t>(page_index) >= prefetcher_->page_count()) {
            return {};
        }
        auto res = prefetcher_->request_page(static_cast<std::size_t>(page_index));
        if (!res || !res.value() || res.value()->empty()) {
            return {};
        }
        decoded = std::move(res.value());
    }

    QImage view(decoded->rgba_pixels.data(),
                static_cast<int>(decoded->width),
                static_cast<int>(decoded->height),
                static_cast<int>(decoded->stride),
                QImage::Format_RGBA8888);
    return view.copy();
}

std::vector<std::uint8_t> MangaReaderBridge::extractRegionPngBytes(int page_index,
                                                                   double x_norm,
                                                                   double y_norm,
                                                                   double w_norm,
                                                                   double h_norm) const {
    const QImage full = renderPageImage(session_id_, page_index);
    if (full.isNull()) return {};

    QImage target = full;
    if (w_norm > 0.01 && h_norm > 0.01) {
        const double cx = std::clamp(x_norm, 0.0, 1.0);
        const double cy = std::clamp(y_norm, 0.0, 1.0);
        const double cw = std::clamp(w_norm, 0.01, 1.0 - cx);
        const double ch = std::clamp(h_norm, 0.01, 1.0 - cy);
        const QRect crop(static_cast<int>(std::round(cx * full.width())),
                         static_cast<int>(std::round(cy * full.height())),
                         std::max(1, static_cast<int>(std::round(cw * full.width()))),
                         std::max(1, static_cast<int>(std::round(ch * full.height()))));
        target = full.copy(crop.intersected(full.rect()));
    }

    QByteArray ba;
    QBuffer buf(&ba);
    if (!buf.open(QIODevice::WriteOnly) || !target.save(&buf, "PNG")) {
        return {};
    }
    return std::vector<std::uint8_t>(reinterpret_cast<const std::uint8_t*>(ba.constData()),
                                     reinterpret_cast<const std::uint8_t*>(ba.constData()) +
                                         ba.size());
}

void MangaReaderBridge::persistProgress() {
    if (!is_open_ || item_id_ <= 0 || page_count_ <= 0) return;
    ReadingProgress prog;
    prog.item_id = item_id_;
    prog.page_index = current_page_;
    prog.total_pages = page_count_;
    prog.percent_complete =
        (static_cast<double>(current_page_ + 1) / static_cast<double>(page_count_)) * 100.0;
    prog.last_read_at = current_unix_timestamp();
    (void)progress_repo_.save(prog);
    emit progressUpdated();
}

void MangaReaderBridge::refreshBookmarkState() {
    bool found_bm = false;
    if (is_open_ && item_id_ > 0) {
        if (auto list = bookmark_repo_.list_by_item(item_id_); list.is_ok()) {
            for (const auto& bm : list.value()) {
                if (bm.page_index == current_page_) {
                    found_bm = true;
                    break;
                }
            }
        }
    }
    if (is_bookmarked_current_ != found_bm) {
        is_bookmarked_current_ = found_bm;
        emit bookmarkChanged();
    }
}

MangaPageImageProvider::MangaPageImageProvider(MangaReaderBridge& bridge)
    : QQuickImageProvider(QQuickImageProvider::Image,
                          QQmlImageProviderBase::ForceAsynchronousImageLoading),
      bridge_(bridge) {}

QImage MangaPageImageProvider::requestImage(const QString& id,
                                            QSize* size,
                                            const QSize& requestedSize) {
    QImage img;
    const QStringList parts = id.split('/');
    if (parts.size() >= 2) {
        bool ok_s = false;
        bool ok_p = false;
        const int sid = parts[0].toInt(&ok_s);
        const int page_idx = parts[1].toInt(&ok_p);
        if (ok_s && ok_p) {
            img = bridge_.renderPageImage(sid, page_idx);
        }
    }

    if (img.isNull()) {
        img = QImage(requestedSize.isValid() ? requestedSize : QSize(32, 32),
                     QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
    }

    if (size != nullptr) {
        *size = img.size();
    }
    return requestedSize.isValid()
               ? img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation)
               : img;
}

}  // namespace wakaru::desktop
