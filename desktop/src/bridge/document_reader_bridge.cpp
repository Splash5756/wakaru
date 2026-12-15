#include "bridge/document_reader_bridge.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace wakaru::desktop {

DocumentReaderBridge::DocumentReaderBridge(db::ILibraryRepository& library_repo,
                                           db::IProgressRepository& progress_repo,
                                           db::IBookmarkRepository& bookmark_repo,
                                           document::IDocumentFactory& doc_factory,
                                           services::IStatsTracker& stats_tracker,
                                           QString prefs_path,
                                           QObject* parent)
    : QObject(parent),
      library_repo_(library_repo),
      progress_repo_(progress_repo),
      bookmark_repo_(bookmark_repo),
      doc_factory_(doc_factory),
      stats_tracker_(stats_tracker),
      prefs_path_(std::move(prefs_path)) {
    loadPrefs();
}

DocumentReaderBridge::~DocumentReaderBridge() {
    close();
}

void DocumentReaderBridge::setLastError(const QString& err) {
    if (last_error_ != err) {
        last_error_ = err;
        emit lastErrorChanged();
    }
}

void DocumentReaderBridge::loadPrefs() {
    if (prefs_path_.isEmpty() || !QFileInfo::exists(prefs_path_)) return;
    QFile file(prefs_path_);
    if (!file.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return;
    const QJsonObject obj = doc.object();

    if (const QString ff = obj.value(QStringLiteral("fontFamily")).toString().trimmed();
        !ff.isEmpty()) {
        font_family_ = ff;
    }
    if (obj.contains(QStringLiteral("fontSize"))) {
        font_size_ = std::clamp(obj.value(QStringLiteral("fontSize")).toInt(16), 12, 30);
    }
    if (obj.contains(QStringLiteral("lineHeight"))) {
        line_height_ = std::clamp(obj.value(QStringLiteral("lineHeight")).toDouble(1.65), 1.2, 2.2);
    }
    if (obj.contains(QStringLiteral("horizontalMargin"))) {
        horizontal_margin_ =
            std::clamp(obj.value(QStringLiteral("horizontalMargin")).toInt(56), 16, 180);
    }
    const QString pt = obj.value(QStringLiteral("pageTheme")).toString();
    if (pt == QStringLiteral("theme") || pt == QStringLiteral("warm") ||
        pt == QStringLiteral("sepia") || pt == QStringLiteral("night")) {
        page_theme_ = pt;
    }
}

void DocumentReaderBridge::savePrefs() const {
    if (prefs_path_.isEmpty()) return;
    QJsonObject obj;
    obj[QStringLiteral("fontFamily")] = font_family_;
    obj[QStringLiteral("fontSize")] = font_size_;
    obj[QStringLiteral("lineHeight")] = line_height_;
    obj[QStringLiteral("horizontalMargin")] = horizontal_margin_;
    obj[QStringLiteral("pageTheme")] = page_theme_;
    QDir().mkpath(QFileInfo(prefs_path_).absolutePath());
    QFile file(prefs_path_);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    }
}

void DocumentReaderBridge::setPdfTextMode(bool enabled) {
    if (pdf_text_mode_ == enabled) return;
    pdf_text_mode_ = enabled;
    emit viewSettingsChanged();
}

void DocumentReaderBridge::setFontFamily(const QString& family) {
    const QString trimmed = family.trimmed();
    if (trimmed.isEmpty() || font_family_ == trimmed) return;
    font_family_ = trimmed;
    savePrefs();
    emit viewSettingsChanged();
}

void DocumentReaderBridge::setFontSize(int size) {
    const int clamped = std::clamp(size, 12, 30);
    if (font_size_ == clamped) return;
    font_size_ = clamped;
    savePrefs();
    emit viewSettingsChanged();
}

void DocumentReaderBridge::setLineHeight(double lh) {
    const double clamped = std::clamp(lh, 1.2, 2.2);
    if (std::abs(line_height_ - clamped) < 0.005) return;
    line_height_ = clamped;
    savePrefs();
    emit viewSettingsChanged();
}

void DocumentReaderBridge::setHorizontalMargin(int margin) {
    const int clamped = std::clamp(margin, 16, 180);
    if (horizontal_margin_ == clamped) return;
    horizontal_margin_ = clamped;
    savePrefs();
    emit viewSettingsChanged();
}

void DocumentReaderBridge::setPageTheme(const QString& theme) {
    const QString t = theme.trimmed().toLower();
    if (t != QStringLiteral("theme") && t != QStringLiteral("warm") &&
        t != QStringLiteral("sepia") && t != QStringLiteral("night")) {
        return;
    }
    if (page_theme_ == t) return;
    page_theme_ = t;
    savePrefs();
    emit viewSettingsChanged();
}

void DocumentReaderBridge::setFocusMode(bool enabled) {
    if (focus_mode_ == enabled) return;
    focus_mode_ = enabled;
    emit focusModeChanged();
}

bool DocumentReaderBridge::openItem(qint64 item_id, int start_page) {
    setLastError({});

    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) {
        setLastError(QStringLiteral("Document item not found in library"));
        return false;
    }
    const LibraryItem& item = *found.value();
    const std::string path =
        !item.managed_path.empty() && std::filesystem::exists(item.managed_path)
            ? item.managed_path
            : item.source_path;

    auto opened = doc_factory_.open(path);
    if (!opened) {
        setLastError(QString::fromStdString(opened.error().message));
        return false;
    }

    if (is_open_ && stats_session_owned_ && stats_tracker_.has_active_session()) {
        (void)stats_tracker_.end_session();
        stats_session_owned_ = false;
    }

    QVariantList toc;
    QString meta_title = QString::fromStdString(item.title);
    QString meta_author;
    QString fmt;
    int total = 0;

    {
        std::lock_guard<std::mutex> lk(doc_mutex_);
        doc_ = std::move(opened.value());
        total = static_cast<int>(doc_->page_count());
        if (auto meta = doc_->metadata(); meta.is_ok()) {
            if (!meta.value().title.empty() && meta_title.isEmpty()) {
                meta_title = QString::fromStdString(meta.value().title);
            }
            meta_author = QString::fromStdString(meta.value().author);
            fmt = QString::fromStdString(meta.value().format).toLower();
        }
        if (auto toc_res = doc_->table_of_contents(); toc_res.is_ok()) {
            for (const auto& entry : toc_res.value()) {
                QVariantMap row;
                row[QStringLiteral("title")] = QString::fromStdString(entry.title);
                row[QStringLiteral("pageIndex")] = static_cast<int>(entry.page_index);
                row[QStringLiteral("level")] = entry.level;
                toc.append(row);
            }
        }
        ++active_session_id_;
        session_id_ = active_session_id_;
    }

    if (total <= 0) {
        setLastError(QStringLiteral("Document contains no readable pages"));
        close();
        return false;
    }

    is_open_ = true;
    item_id_ = item.id;
    series_key_ = QString::fromStdString(item.series_key);
    title_ = meta_title;
    author_ = meta_author;
    format_name_ = fmt.isEmpty() ? QStringLiteral("doc") : fmt;
    is_visual_pdf_ = (format_name_ == QStringLiteral("pdf"));
    pdf_text_mode_ = false;
    page_count_ = total;
    toc_items_ = std::move(toc);
    search_query_.clear();
    search_matches_.clear();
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
        (void)stats_tracker_.start_session(
            item.id, item.media_type == MediaType::Unknown ? MediaType::Book : item.media_type);
        stats_session_owned_ = true;
    }

    loadCurrentPageText();
    persistProgress();
    refreshBookmarkState();

    emit sessionChanged();
    emit pageChanged();
    emit searchChanged();
    emit viewSettingsChanged();
    emit focusModeChanged();
    return true;
}

void DocumentReaderBridge::close() {
    if (!is_open_) return;

    persistProgress();
    if (stats_session_owned_ && stats_tracker_.has_active_session()) {
        (void)stats_tracker_.end_session();
        stats_session_owned_ = false;
    }

    {
        std::lock_guard<std::mutex> lk(doc_mutex_);
        if (doc_) {
            doc_->close();
            doc_.reset();
        }
    }

    is_open_ = false;
    focus_mode_ = false;
    item_id_ = 0;
    series_key_.clear();
    title_.clear();
    author_.clear();
    format_name_.clear();
    is_visual_pdf_ = false;
    page_count_ = 0;
    current_page_ = 0;
    current_page_text_.clear();
    toc_items_.clear();
    search_query_.clear();
    search_matches_.clear();
    is_bookmarked_current_ = false;

    emit focusModeChanged();
    emit searchChanged();
    emit sessionChanged();
    emit progressUpdated();
}

void DocumentReaderBridge::goToPage(int page_index) {
    if (!is_open_ || page_count_ <= 0) return;
    const int clamped = std::clamp(page_index, 0, page_count_ - 1);
    if (clamped == current_page_) return;

    const int delta = std::abs(clamped - current_page_);
    current_page_ = clamped;
    if (stats_session_owned_) {
        stats_tracker_.record_pages_read(std::min(delta, 2));
    }

    loadCurrentPageText();
    persistProgress();
    refreshBookmarkState();
    emit pageChanged();
}

void DocumentReaderBridge::nextPage() {
    goToPage(current_page_ + 1);
}

void DocumentReaderBridge::prevPage() {
    goToPage(current_page_ - 1);
}

void DocumentReaderBridge::search(const QString& query) {
    search_query_ = query.trimmed();
    search_matches_.clear();

    if (is_open_ && !search_query_.isEmpty()) {
        std::lock_guard<std::mutex> lk(doc_mutex_);
        if (doc_) {
            if (auto res = doc_->search(search_query_.toStdString(), false); res.is_ok()) {
                for (const auto& m : res.value()) {
                    QVariantMap row;
                    row[QStringLiteral("pageIndex")] = static_cast<int>(m.page_index);
                    row[QStringLiteral("charOffset")] = static_cast<int>(m.char_offset);
                    row[QStringLiteral("length")] = static_cast<int>(m.length);
                    row[QStringLiteral("snippet")] = QString::fromStdString(m.snippet);
                    search_matches_.append(row);
                    if (search_matches_.size() >= 100) break;
                }
            }
        }
    }

    emit searchChanged();
}

void DocumentReaderBridge::clearSearch() {
    if (search_query_.isEmpty() && search_matches_.isEmpty()) return;
    search_query_.clear();
    search_matches_.clear();
    emit searchChanged();
}

void DocumentReaderBridge::jumpToMatch(int match_index) {
    if (match_index < 0 || match_index >= search_matches_.size()) return;
    const int page = search_matches_[match_index].toMap().value(QStringLiteral("pageIndex")).toInt();
    goToPage(page);
}

void DocumentReaderBridge::toggleFocusMode() {
    setFocusMode(!focus_mode_);
}

bool DocumentReaderBridge::toggleBookmark() {
    if (!is_open_ || item_id_ <= 0) return false;
    if (auto list = bookmark_repo_.list_by_item(item_id_); list.is_ok()) {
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

QString DocumentReaderBridge::pageImageUrl(int page_index, int dpi) const {
    if (!is_open_ || !is_visual_pdf_ || page_index < 0 || page_index >= page_count_) return {};
    return QStringLiteral("image://docpage/%1/%2/%3")
        .arg(session_id_)
        .arg(page_index)
        .arg(std::clamp(dpi, 72, 300));
}

QImage DocumentReaderBridge::renderPdfPage(int session_id, int page_index, int dpi) const {
    std::lock_guard<std::mutex> lk(doc_mutex_);
    if (!doc_ || session_id != active_session_id_ || page_index < 0 ||
        static_cast<std::size_t>(page_index) >= doc_->page_count()) {
        return {};
    }
    auto res = doc_->render_page(static_cast<std::size_t>(page_index),
                                 static_cast<double>(std::clamp(dpi, 72, 300)));
    if (!res || res.value().empty()) {
        return {};
    }
    const auto& rgba = res.value();
    QImage view(rgba.rgba_pixels.data(),
                static_cast<int>(rgba.width),
                static_cast<int>(rgba.height),
                static_cast<int>(rgba.stride),
                QImage::Format_RGBA8888);
    return view.copy();
}

void DocumentReaderBridge::loadCurrentPageText() {
    QString text;
    {
        std::lock_guard<std::mutex> lk(doc_mutex_);
        if (doc_ && current_page_ >= 0 &&
            static_cast<std::size_t>(current_page_) < doc_->page_count()) {
            if (auto res = doc_->page_text(static_cast<std::size_t>(current_page_)); res.is_ok()) {
                text = QString::fromStdString(res.value());
            }
        }
    }
    current_page_text_ = std::move(text);
}

void DocumentReaderBridge::persistProgress() {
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

void DocumentReaderBridge::refreshBookmarkState() {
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

DocumentPageImageProvider::DocumentPageImageProvider(DocumentReaderBridge& bridge)
    : QQuickImageProvider(QQuickImageProvider::Image,
                          QQmlImageProviderBase::ForceAsynchronousImageLoading),
      bridge_(bridge) {}

QImage DocumentPageImageProvider::requestImage(const QString& id,
                                               QSize* size,
                                               const QSize& requestedSize) {
    QImage img;
    const QStringList parts = id.split('/');
    if (parts.size() >= 2) {
        bool ok_s = false;
        bool ok_p = false;
        const int sid = parts[0].toInt(&ok_s);
        const int page_idx = parts[1].toInt(&ok_p);
        const int dpi = (parts.size() >= 3) ? parts[2].toInt() : 150;
        if (ok_s && ok_p) {
            img = bridge_.renderPdfPage(sid, page_idx, dpi > 0 ? dpi : 150);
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
