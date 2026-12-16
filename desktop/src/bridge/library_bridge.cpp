#include "bridge/library_bridge.hpp"

#include "bridge/android_uri_helper.hpp"
#include "wakaru/archive/archive_interface.hpp"
#include "wakaru/core/hash_utils.hpp"
#include "wakaru/core/natural_sort.hpp"

#include <archive.h>
#include <archive_entry.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

namespace wakaru::desktop {

namespace {

QString path_to_file_url(const std::string& p) {
    if (p.empty()) return {};
    return QUrl::fromLocalFile(QString::fromStdString(p)).toString();
}

QString slugify_series_key(const QString& name) {
    QString out;
    const QString lower = name.trimmed().toLower();
    bool prev_dash = false;
    for (QChar ch : lower) {
        if (ch.isLetterOrNumber()) {
            out.append(ch);
            prev_dash = false;
        } else if (!prev_dash && !out.isEmpty()) {
            out.append(QLatin1Char('-'));
            prev_dash = true;
        }
    }
    while (out.endsWith(QLatin1Char('-'))) out.chop(1);
    return out.isEmpty() ? QStringLiteral("series") : out;
}

MediaType parse_media_type_str(const QString& s, MediaType fallback) {
    const QString low = s.trimmed().toLower();
    if (low == QStringLiteral("manga")) return MediaType::Manga;
    if (low == QStringLiteral("book") || low == QStringLiteral("books")) return MediaType::Book;
    if (low == QStringLiteral("document")) return MediaType::Document;
    if (low == QStringLiteral("audiobook") || low == QStringLiteral("audio")) {
        return MediaType::Audiobook;
    }
    return fallback;
}

bool rewrite_pages_to_cbz(const std::filesystem::path& out_path,
                          const std::vector<std::pair<std::string, std::vector<std::uint8_t>>>& pages) {
    const std::filesystem::path tmp_path = out_path.string() + ".tmp";
    std::error_code ec;
    std::filesystem::create_directories(out_path.parent_path(), ec);

    ::archive* a = archive_write_new();
    if (!a) return false;
    archive_write_set_format_zip(a);
    archive_write_set_options(a, "zip:compression=store");

    if (archive_write_open_filename(a, tmp_path.string().c_str()) != ARCHIVE_OK) {
        archive_write_free(a);
        return false;
    }

    bool ok = true;
    for (std::size_t i = 0; i < pages.size(); ++i) {
        const std::string ext = std::filesystem::path(pages[i].first).extension().string();
        char name_buf[32];
        std::snprintf(name_buf, sizeof(name_buf), "%04zu%s", i + 1,
                      ext.empty() ? ".jpg" : ext.c_str());

        ::archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, name_buf);
        archive_entry_set_size(entry, static_cast<la_int64_t>(pages[i].second.size()));
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        if (archive_write_header(a, entry) != ARCHIVE_OK) {
            archive_entry_free(entry);
            ok = false;
            break;
        }
        if (!pages[i].second.empty()) {
            archive_write_data(a, pages[i].second.data(), pages[i].second.size());
        }
        archive_entry_free(entry);
    }

    archive_write_close(a);
    archive_write_free(a);
    if (!ok) {
        std::filesystem::remove(tmp_path, ec);
        return false;
    }
    std::filesystem::rename(tmp_path, out_path, ec);
    return !ec;
}

}  // namespace

LibraryItemModel::LibraryItemModel(QObject* parent) : QAbstractListModel(parent) {}

int LibraryItemModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(items_.size());
}

QVariant LibraryItemModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        static_cast<std::size_t>(index.row()) >= items_.size()) {
        return {};
    }
    const auto& item = items_[static_cast<std::size_t>(index.row())];
    const std::string eff_key =
        item.series_key.empty() ? ("item_" + std::to_string(item.id)) : item.series_key;
    const auto meta_it = series_meta_.find(eff_key);

    switch (role) {
        case ItemIdRole:
            return static_cast<qint64>(item.id);
        case TitleRole:
            return QString::fromStdString(item.title);
        case SourcePathRole:
            return QString::fromStdString(item.source_path);
        case MediaTypeRole:
            return QString::fromUtf8(to_string(item.media_type).data(),
                                     static_cast<qsizetype>(to_string(item.media_type).size()));
        case CoverUrlRole:
            if (!item.cover_path.empty()) return path_to_file_url(item.cover_path);
            if (meta_it != series_meta_.end() && !meta_it->second.cover_path.isEmpty()) {
                return path_to_file_url(meta_it->second.cover_path.toStdString());
            }
            return {};
        case SeriesKeyRole:
            return QString::fromStdString(eff_key);
        case PageCountRole:
            return item.page_count;
        case StorageModeRole:
            return QString::fromUtf8(to_string(item.storage_mode).data(),
                                     static_cast<qsizetype>(to_string(item.storage_mode).size()));
        case FormatExtRole: {
            const QString ext = QFileInfo(QString::fromStdString(item.source_path)).suffix().toUpper();
            return ext.isEmpty() ? QStringLiteral("DIR") : ext;
        }
        case ProgressPercentRole: {
            const auto it = progress_by_id_.find(item.id);
            return (it != progress_by_id_.end()) ? it->second : 0.0;
        }
        case SeriesNameRole:
            if (meta_it != series_meta_.end() && !meta_it->second.name.isEmpty()) {
                return meta_it->second.name;
            }
            return QString::fromStdString(item.title);
        case TrackerProviderRole:
            if (meta_it != series_meta_.end()) {
                return meta_it->second.tracker_provider;
            }
            return {};
        default:
            return {};
    }
}

QHash<int, QByteArray> LibraryItemModel::roleNames() const {
    return {
        {ItemIdRole, "itemId"},
        {TitleRole, "title"},
        {SourcePathRole, "sourcePath"},
        {MediaTypeRole, "mediaType"},
        {CoverUrlRole, "coverUrl"},
        {SeriesKeyRole, "seriesKey"},
        {PageCountRole, "pageCount"},
        {StorageModeRole, "storageMode"},
        {FormatExtRole, "formatExt"},
        {ProgressPercentRole, "progressPercent"},
        {SeriesNameRole, "seriesName"},
        {TrackerProviderRole, "trackerProvider"},
    };
}

void LibraryItemModel::setItems(std::vector<LibraryItem> items,
                                std::unordered_map<std::int64_t, double> progress_by_id,
                                std::unordered_map<std::string, SeriesMeta> series_meta) {
    beginResetModel();
    items_ = std::move(items);
    progress_by_id_ = std::move(progress_by_id);
    series_meta_ = std::move(series_meta);
    endResetModel();
}

LibraryBridge::LibraryBridge(db::ILibraryRepository& library_repo,
                             db::IProgressRepository& progress_repo,
                             db::IBookmarkRepository& bookmark_repo,
                             db::IWatchedFolderRepository& watched_repo,
                             library::ILibraryScanner& scanner,
                             library::ICoverExtractor& cover_extractor,
                             archive::IArchiveFactory* archive_factory,
                             QString series_meta_path,
                             QObject* parent)
    : QObject(parent),
      library_repo_(library_repo),
      progress_repo_(progress_repo),
      bookmark_repo_(bookmark_repo),
      watched_repo_(watched_repo),
      scanner_(scanner),
      cover_extractor_(cover_extractor),
      archive_factory_(archive_factory),
      series_meta_path_(std::move(series_meta_path)) {
    loadSeriesMeta();
    refresh();
}

std::string LibraryBridge::effectiveSeriesKey(const LibraryItem& item) {
    return item.series_key.empty() ? ("item_" + std::to_string(item.id)) : item.series_key;
}

std::filesystem::path LibraryBridge::dataRootDir() const {
    if (!series_meta_path_.isEmpty()) {
        return std::filesystem::path(series_meta_path_.toStdString()).parent_path();
    }
    return std::filesystem::temp_directory_path() / "wakaru_data";
}

void LibraryBridge::loadSeriesMeta() {
    series_meta_.clear();
    if (series_meta_path_.isEmpty()) return;
    QFile file(series_meta_path_);
    if (!file.open(QIODevice::ReadOnly)) return;

    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) return;

    const QJsonObject root = doc.object();
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (!it.value().isObject()) continue;
        const QJsonObject obj = it.value().toObject();
        SeriesMeta meta;
        meta.key = it.key();
        meta.name = obj[QStringLiteral("name")].toString();
        meta.media_type = obj[QStringLiteral("mediaType")].toString();
        meta.cover_path = obj[QStringLiteral("coverPath")].toString();
        meta.watch_folder = obj[QStringLiteral("watchFolder")].toString();
        meta.tracker_provider = obj[QStringLiteral("trackerProvider")].toString();
        meta.tracker_media_id = obj[QStringLiteral("trackerMediaId")].toString();
        meta.tracker_title = obj[QStringLiteral("trackerTitle")].toString();
        const QJsonArray arr = obj[QStringLiteral("chapterOrder")].toArray();
        for (const auto& v : arr) {
            meta.chapter_order.push_back(static_cast<std::int64_t>(v.toInteger()));
        }
        series_meta_[meta.key.toStdString()] = std::move(meta);
    }
}

void LibraryBridge::saveSeriesMeta() const {
    if (series_meta_path_.isEmpty()) return;
    QJsonObject root;
    for (const auto& [key, meta] : series_meta_) {
        QJsonObject obj;
        obj[QStringLiteral("name")] = meta.name;
        obj[QStringLiteral("mediaType")] = meta.media_type;
        obj[QStringLiteral("coverPath")] = meta.cover_path;
        obj[QStringLiteral("watchFolder")] = meta.watch_folder;
        obj[QStringLiteral("trackerProvider")] = meta.tracker_provider;
        obj[QStringLiteral("trackerMediaId")] = meta.tracker_media_id;
        obj[QStringLiteral("trackerTitle")] = meta.tracker_title;
        QJsonArray arr;
        for (auto id : meta.chapter_order) {
            arr.append(static_cast<qint64>(id));
        }
        obj[QStringLiteral("chapterOrder")] = arr;
        root[QString::fromStdString(key)] = obj;
    }

    QDir().mkpath(QFileInfo(series_meta_path_).absolutePath());
    QFile file(series_meta_path_);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    }
}

void LibraryBridge::setFilterMediaType(const QString& media_type) {
    if (filter_media_type_ == media_type) return;
    filter_media_type_ = media_type;
    applyFilter();
    emit filterChanged();
}

void LibraryBridge::setSearchQuery(const QString& query) {
    if (search_query_ == query) return;
    search_query_ = query;
    applyFilter();
    emit filterChanged();
}

void LibraryBridge::setLastStatus(const QString& status) {
    if (last_status_ != status) {
        last_status_ = status;
        emit lastStatusChanged();
    }
}

void LibraryBridge::applyFilter() {
    std::vector<LibraryItem> filtered;
    const QString q = search_query_.trimmed().toLower();

    for (const auto& item : all_items_) {
        if (filter_media_type_ == QStringLiteral("manga") && item.media_type != MediaType::Manga) {
            continue;
        }
        if (filter_media_type_ == QStringLiteral("books") &&
            item.media_type != MediaType::Book && item.media_type != MediaType::Document &&
            item.media_type != MediaType::Audiobook) {
            continue;
        }
        if (filter_media_type_ == QStringLiteral("audiobook") &&
            item.media_type != MediaType::Audiobook) {
            continue;
        }
        if (!q.isEmpty()) {
            const QString title = QString::fromStdString(item.title).toLower();
            const std::string ek = effectiveSeriesKey(item);
            const QString series = QString::fromStdString(ek).toLower();
            QString custom_name;
            if (auto it = series_meta_.find(ek); it != series_meta_.end()) {
                custom_name = it->second.name.toLower();
            }
            if (!title.contains(q) && !series.contains(q) && !custom_name.contains(q)) {
                continue;
            }
        }
        filtered.push_back(item);
    }

    model_.setItems(std::move(filtered), progress_by_id_, series_meta_);

    // Also build filteredSeriesList so Library displays SERIES cards instead of raw chapters!
    filtered_series_list_.clear();
    for (const auto& entry : series_list_) {
        const QVariantMap m = entry.toMap();
        const QString mt = m[QStringLiteral("mediaType")].toString().toLower();
        if (filter_media_type_ == QStringLiteral("manga") && mt != QStringLiteral("manga")) {
            continue;
        }
        if (filter_media_type_ == QStringLiteral("books") &&
            mt != QStringLiteral("book") && mt != QStringLiteral("document") &&
            mt != QStringLiteral("audiobook")) {
            continue;
        }
        if (filter_media_type_ == QStringLiteral("audiobook") && mt != QStringLiteral("audiobook")) {
            continue;
        }
        if (!q.isEmpty()) {
            const QString title = m[QStringLiteral("title")].toString().toLower();
            const QString key = m[QStringLiteral("seriesKey")].toString().toLower();
            if (!title.contains(q) && !key.contains(q)) {
                continue;
            }
        }
        filtered_series_list_.append(m);
    }
    emit filteredSeriesChanged();
}

void LibraryBridge::rebuildSeriesList() {
    series_list_.clear();
    std::set<std::string> seen;

    auto append_series = [&](const std::string& key) {
        if (key.empty() || seen.contains(key)) return;
        seen.insert(key);
        series_list_.append(getSeriesInfo(QString::fromStdString(key)));
    };

    for (const auto& [key, _] : series_meta_) {
        append_series(key);
    }
    for (const auto& item : all_items_) {
        append_series(effectiveSeriesKey(item));
    }
}

void LibraryBridge::refresh() {
    all_items_.clear();
    progress_by_id_.clear();
    total_count_ = 0;
    manga_count_ = 0;
    books_count_ = 0;
    audiobooks_count_ = 0;

    std::unordered_map<std::int64_t, LibraryItem> by_id;
    if (auto all = library_repo_.list_all(); all.is_ok()) {
        all_items_ = std::move(all.value());
        total_count_ = static_cast<int>(all_items_.size());
        for (const auto& item : all_items_) {
            by_id[item.id] = item;
            if (item.media_type == MediaType::Manga) {
                ++manga_count_;
            } else if (item.media_type == MediaType::Audiobook) {
                ++books_count_;
                ++audiobooks_count_;
            } else if (item.media_type == MediaType::Book ||
                       item.media_type == MediaType::Document) {
                ++books_count_;
            }
        }
    }

    recent_items_.clear();
    if (auto rec = progress_repo_.list_recently_read(50); rec.is_ok()) {
        for (const auto& p : rec.value()) {
            progress_by_id_[p.item_id] = p.percent_complete;
            const auto it = by_id.find(p.item_id);
            if (it == by_id.end()) continue;
            const std::string eff_key = effectiveSeriesKey(it->second);
            const QString ext = QFileInfo(QString::fromStdString(it->second.source_path)).suffix().toUpper();
            QVariantMap m;
            m[QStringLiteral("itemId")] = static_cast<qint64>(p.item_id);
            m[QStringLiteral("seriesKey")] = QString::fromStdString(eff_key);
            m[QStringLiteral("title")] = QString::fromStdString(it->second.title);
            m[QStringLiteral("mediaType")] = QString::fromUtf8(to_string(it->second.media_type).data());
            m[QStringLiteral("formatExt")] = ext.isEmpty() ? QStringLiteral("DIR") : ext;
            m[QStringLiteral("coverUrl")] = path_to_file_url(it->second.cover_path);
            m[QStringLiteral("pageIndex")] = p.page_index;
            m[QStringLiteral("totalPages")] = p.total_pages;
            m[QStringLiteral("percent")] = p.percent_complete;
            recent_items_.append(m);
        }
    }

    rebuildSeriesList();
    applyFilter();

    bookmarks_.clear();
    if (auto bms = bookmark_repo_.list_all(); bms.is_ok()) {
        for (const auto& b : bms.value()) {
            QVariantMap m;
            m[QStringLiteral("id")] = static_cast<qint64>(b.id);
            m[QStringLiteral("itemId")] = static_cast<qint64>(b.item_id);
            const auto it = by_id.find(b.item_id);
            m[QStringLiteral("itemTitle")] =
                (it != by_id.end()) ? QString::fromStdString(it->second.title) : QStringLiteral("Item");
            m[QStringLiteral("mediaType")] =
                (it != by_id.end()) ? QString::fromUtf8(to_string(it->second.media_type).data())
                                    : QStringLiteral("manga");
            const QString b_ext =
                (it != by_id.end())
                    ? QFileInfo(QString::fromStdString(it->second.source_path)).suffix().toUpper()
                    : QString{};
            m[QStringLiteral("formatExt")] = b_ext;
            m[QStringLiteral("pageIndex")] = b.page_index;
            m[QStringLiteral("label")] = QString::fromStdString(b.label);
            m[QStringLiteral("note")] = QString::fromStdString(b.note);
            bookmarks_.append(m);
        }
    }

    watched_folders_.clear();
    if (auto wfs = watched_repo_.list_all(); wfs.is_ok()) {
        for (const auto& wf : wfs.value()) {
            QVariantMap m;
            m[QStringLiteral("path")] = QString::fromStdString(wf.path);
            m[QStringLiteral("recursive")] = wf.recursive;
            m[QStringLiteral("enabled")] = wf.enabled;
            watched_folders_.append(m);
        }
    }

    series_folders_.clear();
    for (const auto& entry : series_list_) {
        const QVariantMap info = entry.toMap();
        const QString wf = info[QStringLiteral("watchFolder")].toString();
        if (wf.isEmpty()) continue;
        QVariantMap row;
        row[QStringLiteral("seriesKey")] = info[QStringLiteral("seriesKey")];
        row[QStringLiteral("title")] = info[QStringLiteral("title")];
        row[QStringLiteral("watchFolder")] = wf;
        row[QStringLiteral("itemCount")] = info[QStringLiteral("itemCount")];
        series_folders_.append(row);
    }

    emit dataChanged();
}

LibraryBridge::FolderScanCounts LibraryBridge::scanSeriesFolderInternal(const std::string& key) {
    FolderScanCounts counts;
    const auto meta_it = series_meta_.find(key);
    if (meta_it == series_meta_.end()) return counts;

    const QString raw_folder = meta_it->second.watch_folder.trimmed();
    if (raw_folder.isEmpty()) return counts;

    const QString resolved_str =
        materializeReadableFolder(raw_folder, dataRootDir() / "imports");
    const std::filesystem::path root_dir(resolved_str.toStdString());
    std::error_code ec;
    if (!std::filesystem::exists(root_dir, ec) || !std::filesystem::is_directory(root_dir, ec)) {
        return counts;
    }

    const MediaType preferred_type = parse_media_type_str(meta_it->second.media_type, MediaType::Unknown);

    auto dir_has_direct_images = [](const std::filesystem::path& d) {
        std::error_code dec;
        for (const auto& e : std::filesystem::directory_iterator(d, dec)) {
            if (dec) break;
            if (!e.is_regular_file(dec)) continue;
            const std::string fn = e.path().filename().string();
            if (!fn.empty() && fn.front() == '.') continue;
            if (archive::is_supported_image_extension(extension_lower(e.path()))) {
                return true;
            }
        }
        return false;
    };

    // Collect every chapter candidate inside this series's folder (files + image-folder chapters)
    std::vector<std::pair<std::filesystem::path, MediaType>> candidates;
    if (dir_has_direct_images(root_dir)) {
        candidates.emplace_back(root_dir, MediaType::Manga);
    }
    for (auto it = std::filesystem::recursive_directory_iterator(
             root_dir, std::filesystem::directory_options::skip_permission_denied, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        const auto& p = it->path();
        const std::string fname = p.filename().string();
        if (!fname.empty() && fname.front() == '.') {
            if (it->is_directory(ec)) it.disable_recursion_pending();
            continue;
        }
        if (it->is_directory(ec)) {
            if (dir_has_direct_images(p)) {
                candidates.emplace_back(p, MediaType::Manga);
                it.disable_recursion_pending();
            }
            continue;
        }
        if (it->is_regular_file(ec)) {
            const MediaType mt = library::classify_file_media_type(p);
            if (mt != MediaType::Unknown) {
                candidates.emplace_back(p, mt);
            }
        }
    }

    std::sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
        return natural_less(a.first.filename().string(), b.first.filename().string());
    });

    std::set<std::string> seen_paths;
    auto& meta = series_meta_[key];

    for (const auto& [cand_path, detected_type] : candidates) {
        const std::string path_str = cand_path.string();
        seen_paths.insert(path_str);

        std::error_code m_ec;
        std::int64_t mtime_sec = 0;
        if (const auto ft = std::filesystem::last_write_time(cand_path, m_ec); !m_ec) {
            mtime_sec =
                std::chrono::duration_cast<std::chrono::seconds>(ft.time_since_epoch()).count();
        }

        auto existing = library_repo_.find_by_source_path(path_str);
        if (existing.is_ok() && existing.value().has_value()) {
            LibraryItem cur = *existing.value();
            if (cur.series_key == key && cur.source_mtime == mtime_sec) {
                if (std::find(meta.chapter_order.begin(), meta.chapter_order.end(), cur.id) ==
                    meta.chapter_order.end()) {
                    meta.chapter_order.push_back(cur.id);
                }
                continue;
            }
            cur.series_key = key;
            cur.source_mtime = mtime_sec;
            if (auto upd = library_repo_.upsert(std::move(cur)); upd.is_ok()) {
                ++counts.updated;
                if (std::find(meta.chapter_order.begin(), meta.chapter_order.end(), upd.value().id) ==
                    meta.chapter_order.end()) {
                    meta.chapter_order.push_back(upd.value().id);
                }
            }
            continue;
        }

        LibraryItem item;
        item.source_path = path_str;
        item.storage_mode = StorageMode::Watched;
        item.media_type = (detected_type != MediaType::Unknown)
                              ? detected_type
                              : (preferred_type != MediaType::Unknown ? preferred_type : MediaType::Manga);
        item.series_key = key;
        item.source_mtime = mtime_sec;

        if (std::filesystem::is_directory(cand_path, m_ec)) {
            item.title = cand_path.filename().string();
            if (archive_factory_ && archive_factory_->supports(cand_path)) {
                if (auto opened = archive_factory_->open(cand_path); opened.is_ok()) {
                    if (auto imgs = opened.value()->list_image_entries(); imgs.is_ok()) {
                        item.page_count = static_cast<std::int32_t>(imgs.value().size());
                        item.chapter_count = imgs.value().empty() ? 0 : 1;
                    }
                }
            }
            item.content_hash = sha256_hex(item.source_path + ":" + std::to_string(item.page_count));
        } else {
            item.title = cand_path.stem().string();
            item.file_size = static_cast<std::int64_t>(std::filesystem::file_size(cand_path, m_ec));
            if (auto fp = compute_file_fingerprint(cand_path); fp.is_ok()) {
                item.content_hash = fp.value();
            }
            if (item.media_type == MediaType::Manga && archive_factory_ &&
                archive_factory_->supports(cand_path)) {
                if (auto opened = archive_factory_->open(cand_path); opened.is_ok()) {
                    if (auto imgs = opened.value()->list_image_entries(); imgs.is_ok()) {
                        item.page_count = static_cast<std::int32_t>(imgs.value().size());
                        item.chapter_count = imgs.value().empty() ? 0 : 1;
                    }
                }
            }
        }

        if (item.media_type == MediaType::Manga) {
            if (auto cov = cover_extractor_.extract_cover(cand_path, item.source_path, false);
                cov.is_ok()) {
                item.cover_path = cov.value().string();
            }
        }

        if (auto inserted = library_repo_.upsert(std::move(item)); inserted.is_ok()) {
            ++counts.added;
            if (std::find(meta.chapter_order.begin(), meta.chapter_order.end(), inserted.value().id) ==
                meta.chapter_order.end()) {
                meta.chapter_order.push_back(inserted.value().id);
            }
        }
    }

    // Prune watched items belonging to THIS series's folder that were removed from disk
    const std::string root_prefix = root_dir.generic_string();
    if (auto all = library_repo_.list_all(); all.is_ok()) {
        for (const auto& item : all.value()) {
            if (item.storage_mode != StorageMode::Watched || effectiveSeriesKey(item) != key) {
                continue;
            }
            const std::string cand_gen = std::filesystem::path(item.source_path).generic_string();
            const bool inside_folder =
                cand_gen == root_prefix ||
                (cand_gen.size() > root_prefix.size() &&
                 cand_gen.compare(0, root_prefix.size(), root_prefix) == 0 &&
                 (root_prefix.back() == '/' || cand_gen[root_prefix.size()] == '/'));
            if (inside_folder && !seen_paths.contains(item.source_path)) {
                if (auto rm = library_repo_.remove(item.id); rm.is_ok() && rm.value()) {
                    ++counts.removed;
                    meta.chapter_order.erase(
                        std::remove(meta.chapter_order.begin(), meta.chapter_order.end(), item.id),
                        meta.chapter_order.end());
                }
            }
        }
    }

    saveSeriesMeta();
    return counts;
}

bool LibraryBridge::scanWatchedFolder(const QString& folder_path, bool recursive) {
    const QString cleaned = folder_path.trimmed();
    if (cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("Folder path is empty"));
        return false;
    }
    const QString resolved = materializeReadableFolder(cleaned, dataRootDir() / "imports");
    auto res = scanner_.scan_watched_folder(resolved.toStdString(), recursive);
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Scanned folder: +%1 added, %2 updated, %3 removed")
                      .arg(res.value().added)
                      .arg(res.value().updated)
                      .arg(res.value().removed));
    return true;
}

bool LibraryBridge::rescanAll() {
    int added = 0;
    int updated = 0;
    int removed = 0;

    // 1. Scan every series's linked watch folder (keeps all chapters inside their owning series!)
    std::vector<std::string> keys;
    keys.reserve(series_meta_.size());
    for (const auto& [k, m] : series_meta_) {
        if (!m.watch_folder.trimmed().isEmpty()) {
            keys.push_back(k);
        }
    }
    for (const auto& k : keys) {
        const auto c = scanSeriesFolderInternal(k);
        added += c.added;
        updated += c.updated;
        removed += c.removed;
    }

    // 2. Also scan any legacy standalone watched folders if present
    if (!watched_folders_.isEmpty()) {
        auto res = scanner_.scan_all_watched_folders();
        if (res.is_ok()) {
            added += res.value().added;
            updated += res.value().updated;
            removed += res.value().removed;
        }
    }

    refresh();
    setLastStatus(QStringLiteral("Rescan complete: +%1 added, %2 updated, %3 removed")
                      .arg(added)
                      .arg(updated)
                      .arg(removed));
    return true;
}

bool LibraryBridge::removeWatchedFolder(const QString& folder_path) {
    auto res = watched_repo_.remove_by_path(folder_path.toStdString());
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Removed watched folder"));
    return res.value();
}

bool LibraryBridge::importManualFile(const QString& source_path) {
    const QString cleaned = source_path.trimmed();
    if (cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("Import path is empty"));
        return false;
    }
    const std::filesystem::path imports_root =
        series_meta_path_.isEmpty()
            ? (std::filesystem::temp_directory_path() / "wakaru_imports")
            : (std::filesystem::path(series_meta_path_.toStdString()).parent_path() / "imports");
    const QString resolved = materializeReadableFile(cleaned, imports_root, QStringLiteral("files"));
    auto res = scanner_.import_manual_item(resolved.toStdString());
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Imported: ") + QString::fromStdString(res.value().title));
    return true;
}

bool LibraryBridge::importFileToSeries(const QString& source_path,
                                       const QString& series_key,
                                       const QString& chapter_title,
                                       const QString& media_type) {
    const QString cleaned = source_path.trimmed();
    if (cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("Import path is empty"));
        return false;
    }
    const std::filesystem::path imports_root =
        series_meta_path_.isEmpty()
            ? (std::filesystem::temp_directory_path() / "wakaru_imports")
            : (std::filesystem::path(series_meta_path_.toStdString()).parent_path() / "imports");
    const QString resolved = materializeReadableFile(cleaned, imports_root, QStringLiteral("files"));
    auto res = scanner_.import_manual_item(resolved.toStdString());
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }

    LibraryItem item = std::move(res.value());
    if (!series_key.trimmed().isEmpty()) {
        item.series_key = series_key.trimmed().toStdString();
    }
    if (!chapter_title.trimmed().isEmpty()) {
        item.title = chapter_title.trimmed().toStdString();
    }
    if (!media_type.trimmed().isEmpty()) {
        item.media_type = parse_media_type_str(media_type, item.media_type);
    }

    auto upd = library_repo_.upsert(std::move(item));
    if (!upd) {
        setLastStatus(QString::fromStdString(upd.error().message));
        return false;
    }

    const std::string sk = effectiveSeriesKey(upd.value());
    auto& meta = series_meta_[sk];
    if (meta.key.isEmpty()) meta.key = QString::fromStdString(sk);
    if (std::find(meta.chapter_order.begin(), meta.chapter_order.end(), upd.value().id) ==
        meta.chapter_order.end()) {
        meta.chapter_order.push_back(upd.value().id);
    }
    saveSeriesMeta();
    refresh();
    setLastStatus(QStringLiteral("Imported to series: ") +
                  QString::fromStdString(upd.value().title));
    return true;
}

int LibraryBridge::importFilesToSeries(const QList<QUrl>& file_urls,
                                       const QString& series_key,
                                       const QString& chapter_title,
                                       const QString& media_type) {
    int imported = 0;
    const bool single = (file_urls.size() == 1);
    for (const QUrl& u : file_urls) {
        const QString p = normalizeDialogUrl(u);
        if (p.isEmpty()) continue;
        if (importFileToSeries(p, series_key, single ? chapter_title : QString{}, media_type)) {
            ++imported;
        }
    }
    if (file_urls.size() > 1) {
        setLastStatus(QStringLiteral("Imported %1 / %2 file(s)")
                          .arg(imported)
                          .arg(file_urls.size()));
    }
    return imported;
}

bool LibraryBridge::assignItemToSeries(qint64 item_id,
                                       const QString& series_key,
                                       const QString& custom_title) {
    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) {
        return false;
    }
    LibraryItem item = std::move(*found.value());
    if (!series_key.trimmed().isEmpty()) {
        item.series_key = series_key.trimmed().toStdString();
    }
    if (!custom_title.trimmed().isEmpty()) {
        item.title = custom_title.trimmed().toStdString();
    }
    auto upd = library_repo_.upsert(std::move(item));
    if (!upd) {
        setLastStatus(QString::fromStdString(upd.error().message));
        return false;
    }
    const std::string sk = effectiveSeriesKey(upd.value());
    auto& meta = series_meta_[sk];
    if (meta.key.isEmpty()) meta.key = QString::fromStdString(sk);
    if (std::find(meta.chapter_order.begin(), meta.chapter_order.end(), upd.value().id) ==
        meta.chapter_order.end()) {
        meta.chapter_order.push_back(upd.value().id);
    }
    saveSeriesMeta();
    refresh();
    return true;
}

QString LibraryBridge::createSeries(const QString& name,
                                    const QString& media_type,
                                    const QString& watch_folder) {
    const QString cleaned_name = name.trimmed();
    if (cleaned_name.isEmpty()) {
        setLastStatus(QStringLiteral("Series name cannot be empty"));
        return {};
    }

    QString base_key = slugify_series_key(cleaned_name);
    QString key = base_key;
    int suffix = 2;
    while (series_meta_.contains(key.toStdString())) {
        if (series_meta_[key.toStdString()].name.compare(cleaned_name, Qt::CaseInsensitive) == 0) {
            return key;
        }
        key = base_key + QStringLiteral("-") + QString::number(suffix++);
    }

    QString bound_folder = watch_folder.trimmed();
    if (bound_folder.isEmpty()) {
        // Automatically create and bind a clean empty folder for this series!
        const std::filesystem::path auto_dir = dataRootDir() / "series" / key.toStdString();
        std::error_code ec;
        std::filesystem::create_directories(auto_dir, ec);
        bound_folder = QString::fromStdString(auto_dir.string());
    } else {
        bound_folder = materializeReadableFolder(bound_folder, dataRootDir() / "imports");
    }

    SeriesMeta meta;
    meta.key = key;
    meta.name = cleaned_name;
    meta.media_type = media_type.trimmed().isEmpty() ? QStringLiteral("manga") : media_type.trimmed();
    meta.watch_folder = bound_folder;
    series_meta_[key.toStdString()] = std::move(meta);
    saveSeriesMeta();

    const auto counts = scanSeriesFolderInternal(key.toStdString());
    refresh();
    if (counts.added > 0) {
        setLastStatus(QStringLiteral("Series created: %1 (+%2 chapter(s))")
                          .arg(cleaned_name)
                          .arg(counts.added));
    } else {
        setLastStatus(QStringLiteral("Series created: ") + cleaned_name);
    }
    return key;
}

bool LibraryBridge::setSeriesWatchFolder(const QString& series_key, const QString& folder_path) {
    const std::string key = series_key.trimmed().toStdString();
    const QString cleaned = folder_path.trimmed();
    if (key.empty() || cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("Folder path is empty"));
        return false;
    }

    const QString resolved = materializeReadableFolder(cleaned, dataRootDir() / "imports");
    auto& meta = series_meta_[key];
    if (meta.key.isEmpty()) meta.key = QString::fromStdString(key);
    meta.watch_folder = resolved;
    saveSeriesMeta();

    const auto counts = scanSeriesFolderInternal(key);
    refresh();
    setLastStatus(QStringLiteral("Series folder linked: +%1 added, %2 updated, %3 removed")
                      .arg(counts.added)
                      .arg(counts.updated)
                      .arg(counts.removed));
    return true;
}

bool LibraryBridge::scanSeriesFolder(const QString& series_key) {
    const std::string key = series_key.trimmed().toStdString();
    if (key.empty()) return false;
    auto& meta = series_meta_[key];
    if (meta.key.isEmpty()) meta.key = QString::fromStdString(key);
    if (meta.watch_folder.trimmed().isEmpty()) {
        const std::filesystem::path auto_dir = dataRootDir() / "series" / key;
        std::error_code ec;
        std::filesystem::create_directories(auto_dir, ec);
        meta.watch_folder = QString::fromStdString(auto_dir.string());
        saveSeriesMeta();
    }
    const auto counts = scanSeriesFolderInternal(key);
    refresh();
    setLastStatus(QStringLiteral("Series folder scanned: +%1 added, %2 updated, %3 removed")
                      .arg(counts.added)
                      .arg(counts.updated)
                      .arg(counts.removed));
    return true;
}

QVariantMap LibraryBridge::getSeriesInfo(const QString& series_key) const {
    const std::string key = series_key.trimmed().toStdString();
    QVariantMap out;
    out[QStringLiteral("seriesKey")] = QString::fromStdString(key);

    int count = 0;
    double progress_sum = 0.0;
    QString inferred_title;
    QString inferred_type = QStringLiteral("manga");
    QString inferred_cover;
    QString inferred_ext;
    for (const auto& item : all_items_) {
        if (effectiveSeriesKey(item) != key) continue;
        ++count;
        if (auto pit = progress_by_id_.find(item.id); pit != progress_by_id_.end()) {
            progress_sum += pit->second;
        }
        if (inferred_title.isEmpty()) {
            inferred_title = QString::fromStdString(item.title);
            inferred_type = QString::fromUtf8(to_string(item.media_type).data());
            const QString ext = QFileInfo(QString::fromStdString(item.source_path)).suffix().toUpper();
            inferred_ext = ext.isEmpty() ? QStringLiteral("DIR") : ext;
        }
        if (inferred_cover.isEmpty() && !item.cover_path.empty()) {
            inferred_cover = path_to_file_url(item.cover_path);
        }
    }

    const auto it = series_meta_.find(key);
    if (it != series_meta_.end()) {
        out[QStringLiteral("title")] =
            it->second.name.isEmpty() ? (inferred_title.isEmpty() ? QString::fromStdString(key) : inferred_title)
                                      : it->second.name;
        out[QStringLiteral("mediaType")] =
            it->second.media_type.isEmpty() ? inferred_type : it->second.media_type;
        out[QStringLiteral("coverUrl")] =
            !it->second.cover_path.isEmpty() ? path_to_file_url(it->second.cover_path.toStdString())
                                             : inferred_cover;
        out[QStringLiteral("watchFolder")] = it->second.watch_folder;
        out[QStringLiteral("trackerProvider")] = it->second.tracker_provider;
        out[QStringLiteral("trackerMediaId")] = it->second.tracker_media_id;
        out[QStringLiteral("trackerTitle")] = it->second.tracker_title;
    } else {
        out[QStringLiteral("title")] =
            inferred_title.isEmpty() ? QString::fromStdString(key) : inferred_title;
        out[QStringLiteral("mediaType")] = inferred_type;
        out[QStringLiteral("coverUrl")] = inferred_cover;
        out[QStringLiteral("watchFolder")] = QString{};
        out[QStringLiteral("trackerProvider")] = QString{};
        out[QStringLiteral("trackerMediaId")] = QString{};
        out[QStringLiteral("trackerTitle")] = QString{};
    }
    out[QStringLiteral("itemCount")] = count;
    out[QStringLiteral("formatExt")] = inferred_ext;
    out[QStringLiteral("progressPercent")] = (count > 0) ? (progress_sum / static_cast<double>(count)) : 0.0;
    return out;
}

QVariantList LibraryBridge::itemsForSeries(const QString& series_key) const {
    const std::string key = series_key.trimmed().toStdString();
    std::vector<LibraryItem> matching;
    for (const auto& item : all_items_) {
        if (effectiveSeriesKey(item) == key) {
            matching.push_back(item);
        }
    }

    if (const auto it = series_meta_.find(key);
        it != series_meta_.end() && !it->second.chapter_order.empty()) {
        std::unordered_map<std::int64_t, std::size_t> rank;
        for (std::size_t i = 0; i < it->second.chapter_order.size(); ++i) {
            rank[it->second.chapter_order[i]] = i;
        }
        std::stable_sort(matching.begin(), matching.end(),
                         [&](const LibraryItem& a, const LibraryItem& b) {
                             const auto ra = rank.contains(a.id) ? rank[a.id] : rank.size() + 1;
                             const auto rb = rank.contains(b.id) ? rank[b.id] : rank.size() + 1;
                             return ra < rb;
                         });
    }

    QVariantList result;
    for (const auto& item : matching) {
        const QString ext = QFileInfo(QString::fromStdString(item.source_path)).suffix().toUpper();
        QVariantMap row;
        row[QStringLiteral("itemId")] = static_cast<qint64>(item.id);
        row[QStringLiteral("title")] = QString::fromStdString(item.title);
        row[QStringLiteral("pageCount")] = item.page_count;
        row[QStringLiteral("formatExt")] = ext.isEmpty() ? QStringLiteral("DIR") : ext;
        row[QStringLiteral("coverUrl")] = path_to_file_url(item.cover_path);
        row[QStringLiteral("sourcePath")] = QString::fromStdString(item.source_path);
        result.append(row);
    }
    return result;
}

bool LibraryBridge::renameSeries(const QString& series_key, const QString& new_name) {
    const std::string key = series_key.trimmed().toStdString();
    const QString cleaned = new_name.trimmed();
    if (key.empty() || cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("Series name cannot be empty"));
        return false;
    }

    auto& meta = series_meta_[key];
    meta.key = QString::fromStdString(key);
    meta.name = cleaned;

    // If this is a single-item series, also update that item's display title so the card reflects it immediately.
    std::vector<LibraryItem> matching;
    for (const auto& item : all_items_) {
        if (effectiveSeriesKey(item) == key) matching.push_back(item);
    }
    if (matching.size() == 1) {
        matching[0].title = cleaned.toStdString();
        (void)library_repo_.upsert(matching[0]);
    }

    saveSeriesMeta();
    refresh();
    setLastStatus(QStringLiteral("Series renamed to: ") + cleaned);
    return true;
}

bool LibraryBridge::setSeriesCover(const QString& series_key, const QString& image_path) {
    const std::string key = series_key.trimmed().toStdString();
    const QString cleaned = image_path.trimmed();
    if (key.empty() || cleaned.isEmpty()) return false;

    const std::filesystem::path imports_root =
        series_meta_path_.isEmpty()
            ? (std::filesystem::temp_directory_path() / "wakaru_imports")
            : (std::filesystem::path(series_meta_path_.toStdString()).parent_path() / "imports");
    const QString resolved = materializeReadableFile(cleaned, imports_root, QStringLiteral("covers"));

    std::string cover_dest;
    for (const auto& item : all_items_) {
        if (effectiveSeriesKey(item) != key) continue;
        auto extracted = cover_extractor_.set_custom_cover(item.source_path, resolved.toStdString());
        if (extracted) {
            cover_dest = extracted.value().string();
            (void)library_repo_.update_cover(item.id, cover_dest);
        }
    }
    if (cover_dest.empty()) {
        auto extracted = cover_extractor_.set_custom_cover(key, resolved.toStdString());
        if (!extracted) {
            setLastStatus(QString::fromStdString(extracted.error().message));
            return false;
        }
        cover_dest = extracted.value().string();
    }

    auto& meta = series_meta_[key];
    meta.key = QString::fromStdString(key);
    meta.cover_path = QString::fromStdString(cover_dest);
    saveSeriesMeta();
    refresh();
    setLastStatus(QStringLiteral("Series cover updated"));
    return true;
}

bool LibraryBridge::linkSeriesTracker(const QString& series_key,
                                      const QString& provider,
                                      const QString& media_id,
                                      const QString& tracker_title) {
    const std::string key = series_key.trimmed().toStdString();
    if (key.empty()) return false;

    auto& meta = series_meta_[key];
    meta.key = QString::fromStdString(key);
    meta.tracker_provider = provider.trimmed();
    meta.tracker_media_id = media_id.trimmed();
    meta.tracker_title = tracker_title.trimmed();
    saveSeriesMeta();
    refresh();
    if (meta.tracker_provider.isEmpty()) {
        setLastStatus(QStringLiteral("Tracker link removed"));
    } else {
        setLastStatus(QStringLiteral("Linked %1 #%2").arg(meta.tracker_provider, meta.tracker_media_id));
    }
    return true;
}

bool LibraryBridge::moveSeriesItem(const QString& series_key, qint64 item_id, int delta) {
    const std::string key = series_key.trimmed().toStdString();
    if (key.empty() || delta == 0) return false;

    const QVariantList ordered = itemsForSeries(series_key);
    std::vector<std::int64_t> ids;
    ids.reserve(static_cast<std::size_t>(ordered.size()));
    for (const auto& v : ordered) {
        ids.push_back(v.toMap()[QStringLiteral("itemId")].toLongLong());
    }

    const auto it = std::find(ids.begin(), ids.end(), static_cast<std::int64_t>(item_id));
    if (it == ids.end()) return false;

    const auto idx = static_cast<int>(std::distance(ids.begin(), it));
    const int target = idx + delta;
    if (target < 0 || target >= static_cast<int>(ids.size())) return false;

    std::swap(ids[static_cast<std::size_t>(idx)], ids[static_cast<std::size_t>(target)]);
    auto& meta = series_meta_[key];
    meta.key = QString::fromStdString(key);
    meta.chapter_order = std::move(ids);
    saveSeriesMeta();
    refresh();
    setLastStatus(QStringLiteral("Chapter order updated"));
    return true;
}

bool LibraryBridge::renameLibraryItem(qint64 item_id, const QString& new_title) {
    const QString cleaned = new_title.trimmed();
    if (cleaned.isEmpty()) return false;
    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) return false;

    LibraryItem item = std::move(*found.value());
    item.title = cleaned.toStdString();
    auto upd = library_repo_.upsert(std::move(item));
    if (!upd) {
        setLastStatus(QString::fromStdString(upd.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Chapter renamed: ") + cleaned);
    return true;
}

bool LibraryBridge::removeLibraryItem(qint64 item_id) {
    auto res = library_repo_.remove(item_id);
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    for (auto& [_, meta] : series_meta_) {
        meta.chapter_order.erase(
            std::remove(meta.chapter_order.begin(), meta.chapter_order.end(), item_id),
            meta.chapter_order.end());
    }
    saveSeriesMeta();
    refresh();
    setLastStatus(QStringLiteral("Chapter removed from library"));
    return res.value();
}

bool LibraryBridge::mergeSeries(const QString& source_series_key,
                                const QString& target_series_key) {
    const std::string src = source_series_key.trimmed().toStdString();
    const std::string dst = target_series_key.trimmed().toStdString();
    if (src.empty() || dst.empty() || src == dst) return false;

    auto& dst_meta = series_meta_[dst];
    if (dst_meta.key.isEmpty()) dst_meta.key = QString::fromStdString(dst);

    int moved = 0;
    for (auto item : all_items_) {
        if (effectiveSeriesKey(item) != src) continue;
        item.series_key = dst;
        if (auto upd = library_repo_.upsert(item); upd.is_ok()) {
            ++moved;
            if (std::find(dst_meta.chapter_order.begin(), dst_meta.chapter_order.end(), item.id) ==
                dst_meta.chapter_order.end()) {
                dst_meta.chapter_order.push_back(item.id);
            }
        }
    }

    series_meta_.erase(src);
    saveSeriesMeta();
    refresh();
    setLastStatus(QStringLiteral("Merged %1 item(s) into target series").arg(moved));
    return true;
}

bool LibraryBridge::deleteSeries(const QString& series_key) {
    const std::string key = series_key.trimmed().toStdString();
    if (key.empty()) return false;

    int deleted = 0;
    for (const auto& item : all_items_) {
        if (effectiveSeriesKey(item) != key) continue;
        if (auto res = library_repo_.remove(item.id); res.is_ok() && res.value()) {
            ++deleted;
        }
    }
    series_meta_.erase(key);
    saveSeriesMeta();
    refresh();
    setLastStatus(QStringLiteral("Deleted series (%1 item(s))").arg(deleted));
    return true;
}

bool LibraryBridge::setCustomCover(qint64 item_id, const QString& image_path) {
    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) {
        setLastStatus(QStringLiteral("Library item not found"));
        return false;
    }
    const std::filesystem::path imports_root =
        series_meta_path_.isEmpty()
            ? (std::filesystem::temp_directory_path() / "wakaru_imports")
            : (std::filesystem::path(series_meta_path_.toStdString()).parent_path() / "imports");
    const QString resolved =
        materializeReadableFile(image_path.trimmed(), imports_root, QStringLiteral("covers"));
    auto extracted =
        cover_extractor_.set_custom_cover(found.value()->source_path, resolved.toStdString());
    if (!extracted) {
        setLastStatus(QString::fromStdString(extracted.error().message));
        return false;
    }
    auto upd = library_repo_.update_cover(item_id, extracted.value().string());
    if (!upd) {
        setLastStatus(QString::fromStdString(upd.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Cover updated"));
    return true;
}

bool LibraryBridge::addBookmark(qint64 item_id,
                                int page_index,
                                const QString& label,
                                const QString& note) {
    Bookmark bm;
    bm.item_id = item_id;
    bm.page_index = page_index;
    bm.label = label.toStdString();
    bm.note = note.toStdString();
    auto res = bookmark_repo_.add(std::move(bm));
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Bookmark saved"));
    return true;
}

bool LibraryBridge::removeBookmark(qint64 bookmark_id) {
    auto res = bookmark_repo_.remove(bookmark_id);
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    refresh();
    setLastStatus(QStringLiteral("Bookmark removed"));
    return res.value();
}

QString LibraryBridge::urlToLocalFile(const QUrl& url) const {
    return normalizeDialogUrl(url);
}

QVariantList LibraryBridge::listChapterPages(qint64 item_id) const {
    QVariantList out;
    if (!archive_factory_) return out;
    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) return out;

    auto arch = archive_factory_->open(found.value()->source_path);
    if (!arch) return out;

    auto entries_res = arch.value()->list_image_entries();
    if (!entries_res) return out;
    const auto& entries = entries_res.value();
    for (std::size_t i = 0; i < entries.size(); ++i) {
        QVariantMap row;
        row[QStringLiteral("index")] = static_cast<int>(i);
        row[QStringLiteral("name")] = QString::fromStdString(entries[i].path);
        row[QStringLiteral("previewUrl")] =
            QStringLiteral("image://chapterpage/%1/%2/%3")
                .arg(item_id)
                .arg(static_cast<int>(i))
                .arg(page_edit_revision_);
        out.append(row);
    }
    return out;
}

bool LibraryBridge::moveChapterPage(qint64 item_id, int from_index, int to_index) {
    if (!archive_factory_ || from_index == to_index || from_index < 0 || to_index < 0) return false;
    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) return false;
    LibraryItem item = std::move(*found.value());

    auto arch = archive_factory_->open(item.source_path);
    if (!arch) {
        setLastStatus(QStringLiteral("Unable to open chapter archive for editing"));
        return false;
    }

    auto entries_res = arch.value()->list_image_entries();
    if (!entries_res) return false;
    const auto& entries = entries_res.value();
    if (static_cast<std::size_t>(from_index) >= entries.size() ||
        static_cast<std::size_t>(to_index) >= entries.size()) {
        return false;
    }

    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> pages;
    pages.reserve(entries.size());
    for (const auto& e : entries) {
        auto data = arch.value()->read_entry(e.path);
        if (!data) return false;
        pages.emplace_back(e.path, std::move(data.value()));
    }
    arch.value().reset();

    auto moved_page = std::move(pages[static_cast<std::size_t>(from_index)]);
    pages.erase(pages.begin() + from_index);
    pages.insert(pages.begin() + to_index, std::move(moved_page));

    const std::filesystem::path src_path(item.source_path);
    if (std::filesystem::is_directory(src_path)) {
        // Rename/rewrite inside folder cleanly via numbered filenames
        const std::filesystem::path stage_dir = src_path / ".wakaru_reorder_tmp";
        std::error_code ec;
        std::filesystem::create_directories(stage_dir, ec);
        for (const auto& e : entries) {
            std::filesystem::remove(src_path / e.path, ec);
        }
        for (std::size_t i = 0; i < pages.size(); ++i) {
            const std::string ext = std::filesystem::path(pages[i].first).extension().string();
            char name_buf[32];
            std::snprintf(name_buf, sizeof(name_buf), "%04zu%s", i + 1,
                          ext.empty() ? ".jpg" : ext.c_str());
            std::ofstream out(src_path / name_buf, std::ios::binary);
            out.write(reinterpret_cast<const char*>(pages[i].second.data()),
                      static_cast<std::streamsize>(pages[i].second.size()));
        }
        std::filesystem::remove_all(stage_dir, ec);
    } else {
        std::filesystem::path target_cbz = src_path;
        const std::string ext = to_lower_ascii(src_path.extension().string());
        if (ext != ".cbz" && ext != ".zip") {
            target_cbz.replace_extension(".cbz");
        }
        if (!rewrite_pages_to_cbz(target_cbz, pages)) {
            setLastStatus(QStringLiteral("Failed to write reordered chapter archive"));
            return false;
        }
        item.source_path = target_cbz.string();
    }

    item.page_count = static_cast<int>(pages.size());
    (void)library_repo_.upsert(item);
    ++page_edit_revision_;
    refresh();
    setLastStatus(QStringLiteral("Page order updated"));
    return true;
}

bool LibraryBridge::addChapterPages(qint64 item_id, const QList<QUrl>& image_urls) {
    if (!archive_factory_ || image_urls.isEmpty()) return false;
    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) return false;
    LibraryItem item = std::move(*found.value());

    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> pages;
    if (auto arch = archive_factory_->open(item.source_path); arch.is_ok()) {
        if (auto entries_res = arch.value()->list_image_entries(); entries_res.is_ok()) {
            const auto& entries = entries_res.value();
            pages.reserve(entries.size() + static_cast<std::size_t>(image_urls.size()));
            for (const auto& e : entries) {
                if (auto data = arch.value()->read_entry(e.path); data.is_ok()) {
                    pages.emplace_back(e.path, std::move(data.value()));
                }
            }
        }
    }

    const std::filesystem::path imports_root =
        series_meta_path_.isEmpty()
            ? (std::filesystem::temp_directory_path() / "wakaru_imports")
            : (std::filesystem::path(series_meta_path_.toStdString()).parent_path() / "imports");
    int added = 0;
    for (const QUrl& u : image_urls) {
        const QString p = materializeReadableFile(urlToLocalFile(u), imports_root, QStringLiteral("pages"));
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QByteArray raw = f.readAll();
        if (raw.isEmpty()) continue;
        std::vector<std::uint8_t> bytes(reinterpret_cast<const std::uint8_t*>(raw.constData()),
                                        reinterpret_cast<const std::uint8_t*>(raw.constData()) + raw.size());
        pages.emplace_back(QFileInfo(p).fileName().toStdString(), std::move(bytes));
        ++added;
    }
    if (added == 0) return false;

    const std::filesystem::path src_path(item.source_path);
    if (std::filesystem::is_directory(src_path)) {
        for (std::size_t i = pages.size() - static_cast<std::size_t>(added); i < pages.size(); ++i) {
            const std::string ext = std::filesystem::path(pages[i].first).extension().string();
            char name_buf[32];
            std::snprintf(name_buf, sizeof(name_buf), "%04zu%s", i + 1,
                          ext.empty() ? ".jpg" : ext.c_str());
            std::ofstream out(src_path / name_buf, std::ios::binary);
            out.write(reinterpret_cast<const char*>(pages[i].second.data()),
                      static_cast<std::streamsize>(pages[i].second.size()));
        }
    } else {
        std::filesystem::path target_cbz = src_path;
        const std::string ext = to_lower_ascii(src_path.extension().string());
        if (ext != ".cbz" && ext != ".zip") {
            target_cbz.replace_extension(".cbz");
        }
        if (!rewrite_pages_to_cbz(target_cbz, pages)) {
            setLastStatus(QStringLiteral("Failed to add pages to chapter archive"));
            return false;
        }
        item.source_path = target_cbz.string();
    }

    item.page_count = static_cast<int>(pages.size());
    (void)library_repo_.upsert(item);
    ++page_edit_revision_;
    refresh();
    setLastStatus(QStringLiteral("Added %1 page(s)").arg(added));
    return true;
}

bool LibraryBridge::removeChapterPage(qint64 item_id, int page_index) {
    if (!archive_factory_ || page_index < 0) return false;
    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) return false;
    LibraryItem item = std::move(*found.value());

    auto arch = archive_factory_->open(item.source_path);
    if (!arch) return false;

    auto entries_res = arch.value()->list_image_entries();
    if (!entries_res) return false;
    const auto& entries = entries_res.value();
    if (static_cast<std::size_t>(page_index) >= entries.size()) return false;

    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> pages;
    pages.reserve(entries.size() - 1);
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (static_cast<int>(i) == page_index) continue;
        if (auto data = arch.value()->read_entry(entries[i].path); data.is_ok()) {
            pages.emplace_back(entries[i].path, std::move(data.value()));
        }
    }
    arch.value().reset();

    const std::filesystem::path src_path(item.source_path);
    if (std::filesystem::is_directory(src_path)) {
        std::error_code ec;
        std::filesystem::remove(src_path / entries[static_cast<std::size_t>(page_index)].path, ec);
    } else {
        std::filesystem::path target_cbz = src_path;
        const std::string ext = to_lower_ascii(src_path.extension().string());
        if (ext != ".cbz" && ext != ".zip") {
            target_cbz.replace_extension(".cbz");
        }
        if (!rewrite_pages_to_cbz(target_cbz, pages)) {
            setLastStatus(QStringLiteral("Failed to remove page from chapter archive"));
            return false;
        }
        item.source_path = target_cbz.string();
    }

    item.page_count = static_cast<int>(pages.size());
    (void)library_repo_.upsert(item);
    ++page_edit_revision_;
    refresh();
    setLastStatus(QStringLiteral("Page removed"));
    return true;
}

bool rewrite_pages_to_cbz(const std::filesystem::path& out_path,
                          const std::vector<std::pair<std::string, std::vector<std::uint8_t>>>& pages) {
    const std::filesystem::path tmp_path = out_path.string() + ".tmp";
    std::error_code ec;
    std::filesystem::create_directories(out_path.parent_path(), ec);

    ::archive* a = archive_write_new();
    if (!a) return false;
    archive_write_set_format_zip(a);
    archive_write_set_options(a, "zip:compression=store");

    if (archive_write_open_filename(a, tmp_path.string().c_str()) != ARCHIVE_OK) {
        archive_write_free(a);
        return false;
    }

    bool ok = true;
    for (std::size_t i = 0; i < pages.size(); ++i) {
        const std::string ext = std::filesystem::path(pages[i].first).extension().string();
        char name_buf[32];
        std::snprintf(name_buf, sizeof(name_buf), "%04zu%s", i + 1,
                      ext.empty() ? ".jpg" : ext.c_str());

        ::archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, name_buf);
        archive_entry_set_size(entry, static_cast<la_int64_t>(pages[i].second.size()));
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        if (archive_write_header(a, entry) != ARCHIVE_OK) {
            archive_entry_free(entry);
            ok = false;
            break;
        }
        if (!pages[i].second.empty()) {
            archive_write_data(a, pages[i].second.data(), pages[i].second.size());
        }
        archive_entry_free(entry);
    }

    archive_write_close(a);
    archive_write_free(a);
    if (!ok) {
        std::filesystem::remove(tmp_path, ec);
        return false;
    }
    std::filesystem::rename(tmp_path, out_path, ec);
    return !ec;
}

}  // namespace wakaru::desktop
