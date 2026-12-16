#pragma once

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/core/types.hpp"
#include "wakaru/db/repositories.hpp"
#include "wakaru/library/cover_extractor.hpp"
#include "wakaru/library/library_scanner.hpp"

#include <QAbstractListModel>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <unordered_map>
#include <vector>

namespace wakaru::desktop {

struct SeriesMeta {
    QString key;
    QString name;
    QString media_type;
    QString cover_path;
    QString watch_folder;
    QString tracker_provider;
    QString tracker_media_id;
    QString tracker_title;
    std::vector<std::int64_t> chapter_order;
};

class LibraryItemModel final : public QAbstractListModel {
    Q_OBJECT

public:
    enum Roles {
        ItemIdRole = Qt::UserRole + 1,
        TitleRole,
        SourcePathRole,
        MediaTypeRole,
        CoverUrlRole,
        SeriesKeyRole,
        PageCountRole,
        StorageModeRole,
        FormatExtRole,
        ProgressPercentRole,
        SeriesNameRole,
        TrackerProviderRole,
    };

    explicit LibraryItemModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setItems(std::vector<LibraryItem> items,
                  std::unordered_map<std::int64_t, double> progress_by_id = {},
                  std::unordered_map<std::string, SeriesMeta> series_meta = {});

private:
    std::vector<LibraryItem> items_;
    std::unordered_map<std::int64_t, double> progress_by_id_;
    std::unordered_map<std::string, SeriesMeta> series_meta_;
};

class LibraryBridge final : public QObject {
    Q_OBJECT

    Q_PROPERTY(QObject* itemsModel READ itemsModel CONSTANT)
    Q_PROPERTY(QVariantList recentItems READ recentItems NOTIFY dataChanged)
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY dataChanged)
    Q_PROPERTY(QVariantList watchedFolders READ watchedFolders NOTIFY dataChanged)
    Q_PROPERTY(QVariantList seriesFolders READ seriesFolders NOTIFY dataChanged)
    Q_PROPERTY(QVariantList seriesList READ seriesList NOTIFY dataChanged)
    Q_PROPERTY(QVariantList filteredSeriesList READ filteredSeriesList NOTIFY filteredSeriesChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY dataChanged)
    Q_PROPERTY(int mangaCount READ mangaCount NOTIFY dataChanged)
    Q_PROPERTY(int booksCount READ booksCount NOTIFY dataChanged)
    Q_PROPERTY(int audiobooksCount READ audiobooksCount NOTIFY dataChanged)
    Q_PROPERTY(QString filterMediaType READ filterMediaType WRITE setFilterMediaType NOTIFY filterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged)
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY lastStatusChanged)

public:
    LibraryBridge(db::ILibraryRepository& library_repo,
                  db::IProgressRepository& progress_repo,
                  db::IBookmarkRepository& bookmark_repo,
                  db::IWatchedFolderRepository& watched_repo,
                  library::ILibraryScanner& scanner,
                  library::ICoverExtractor& cover_extractor,
                  archive::IArchiveFactory* archive_factory = nullptr,
                  QString series_meta_path = {},
                  QObject* parent = nullptr);

    [[nodiscard]] QObject* itemsModel() noexcept { return &model_; }
    [[nodiscard]] QVariantList recentItems() const { return recent_items_; }
    [[nodiscard]] QVariantList bookmarks() const { return bookmarks_; }
    [[nodiscard]] QVariantList watchedFolders() const { return watched_folders_; }
    [[nodiscard]] QVariantList seriesFolders() const { return series_folders_; }
    [[nodiscard]] QVariantList seriesList() const { return series_list_; }
    [[nodiscard]] QVariantList filteredSeriesList() const { return filtered_series_list_; }
    [[nodiscard]] int totalCount() const noexcept { return total_count_; }
    [[nodiscard]] int mangaCount() const noexcept { return manga_count_; }
    [[nodiscard]] int booksCount() const noexcept { return books_count_; }
    [[nodiscard]] int audiobooksCount() const noexcept { return audiobooks_count_; }
    [[nodiscard]] QString filterMediaType() const { return filter_media_type_; }
    [[nodiscard]] QString searchQuery() const { return search_query_; }
    [[nodiscard]] QString lastStatus() const { return last_status_; }

    void setFilterMediaType(const QString& media_type);
    void setSearchQuery(const QString& query);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool scanWatchedFolder(const QString& folder_path, bool recursive = true);
    Q_INVOKABLE bool rescanAll();
    Q_INVOKABLE bool removeWatchedFolder(const QString& folder_path);
    Q_INVOKABLE bool importManualFile(const QString& source_path);
    Q_INVOKABLE bool importFileToSeries(const QString& source_path,
                                        const QString& series_key,
                                        const QString& chapter_title = {},
                                        const QString& media_type = {});
    Q_INVOKABLE int importFilesToSeries(const QList<QUrl>& file_urls,
                                        const QString& series_key,
                                        const QString& chapter_title = {},
                                        const QString& media_type = {});
    Q_INVOKABLE bool assignItemToSeries(qint64 item_id,
                                        const QString& series_key,
                                        const QString& custom_title = {});

    // Series lifecycle & editing (used by Add Wizard, Series Edit Modal & Per-Series Watch Folders)
    Q_INVOKABLE QString createSeries(const QString& name,
                                     const QString& media_type = QStringLiteral("manga"),
                                     const QString& watch_folder = {});
    Q_INVOKABLE bool setSeriesWatchFolder(const QString& series_key, const QString& folder_path);
    Q_INVOKABLE bool scanSeriesFolder(const QString& series_key);
    Q_INVOKABLE QVariantMap getSeriesInfo(const QString& series_key) const;
    Q_INVOKABLE QVariantList itemsForSeries(const QString& series_key) const;
    Q_INVOKABLE bool renameSeries(const QString& series_key, const QString& new_name);
    Q_INVOKABLE bool setSeriesCover(const QString& series_key, const QString& image_path);
    Q_INVOKABLE bool linkSeriesTracker(const QString& series_key,
                                       const QString& provider,
                                       const QString& media_id,
                                       const QString& tracker_title);
    Q_INVOKABLE bool moveSeriesItem(const QString& series_key, qint64 item_id, int delta);
    Q_INVOKABLE bool renameLibraryItem(qint64 item_id, const QString& new_title);
    Q_INVOKABLE bool removeLibraryItem(qint64 item_id);
    Q_INVOKABLE bool mergeSeries(const QString& source_series_key, const QString& target_series_key);
    Q_INVOKABLE bool deleteSeries(const QString& series_key);

    // Chapter page editing (list, reorder, add, remove pages inside CBZ/ZIP/folder)
    Q_INVOKABLE QVariantList listChapterPages(qint64 item_id) const;
    Q_INVOKABLE bool moveChapterPage(qint64 item_id, int from_index, int to_index);
    Q_INVOKABLE bool addChapterPages(qint64 item_id, const QList<QUrl>& image_urls);
    Q_INVOKABLE bool removeChapterPage(qint64 item_id, int page_index);

    Q_INVOKABLE bool setCustomCover(qint64 item_id, const QString& image_path);
    Q_INVOKABLE bool addBookmark(qint64 item_id,
                                 int page_index,
                                 const QString& label,
                                 const QString& note = {});
    Q_INVOKABLE bool removeBookmark(qint64 bookmark_id);
    Q_INVOKABLE QString urlToLocalFile(const QUrl& url) const;

signals:
    void dataChanged();
    void filterChanged();
    void filteredSeriesChanged();
    void lastStatusChanged();

private:
    static std::string effectiveSeriesKey(const LibraryItem& item);
    std::filesystem::path dataRootDir() const;
    struct FolderScanCounts {
        int added = 0;
        int updated = 0;
        int removed = 0;
    };
    FolderScanCounts scanSeriesFolderInternal(const std::string& key);
    void applyFilter();
    void rebuildSeriesList();
    void loadSeriesMeta();
    void saveSeriesMeta() const;
    void setLastStatus(const QString& status);

    db::ILibraryRepository& library_repo_;
    db::IProgressRepository& progress_repo_;
    db::IBookmarkRepository& bookmark_repo_;
    db::IWatchedFolderRepository& watched_repo_;
    library::ILibraryScanner& scanner_;
    library::ICoverExtractor& cover_extractor_;
    archive::IArchiveFactory* archive_factory_ = nullptr;
    QString series_meta_path_;
    int page_edit_revision_ = 1;

    LibraryItemModel model_;
    std::vector<LibraryItem> all_items_;
    std::unordered_map<std::int64_t, double> progress_by_id_;
    std::unordered_map<std::string, SeriesMeta> series_meta_;
    QVariantList recent_items_;
    QVariantList bookmarks_;
    QVariantList watched_folders_;
    QVariantList series_folders_;
    QVariantList series_list_;
    QVariantList filtered_series_list_;

    int total_count_ = 0;
    int manga_count_ = 0;
    int books_count_ = 0;
    int audiobooks_count_ = 0;
    QString filter_media_type_ = QStringLiteral("all");
    QString search_query_;
    QString last_status_;
};

}  // namespace wakaru::desktop
