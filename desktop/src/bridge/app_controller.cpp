#include "bridge/app_controller.hpp"

#include "wakaru/db/migration.hpp"

#include <QFile>
#include <QFileInfo>

static void ensure_wakaru_resources_for_certs() {
    Q_INIT_RESOURCE(resources);
}

namespace wakaru::desktop {

namespace {

void install_bundled_ca_certificates(const std::filesystem::path& data_dir) {
    ensure_wakaru_resources_for_certs();
    QFile res(QStringLiteral(":/wakaru/certs/cacert.pem"));
    if (!res.open(QIODevice::ReadOnly)) {
        return;
    }
    const QByteArray pem = res.readAll();
    if (pem.isEmpty()) {
        return;
    }

    const std::filesystem::path dest = data_dir / "cacert.pem";
    std::error_code ec;
    const bool need_write =
        !std::filesystem::exists(dest, ec) ||
        static_cast<qint64>(std::filesystem::file_size(dest, ec)) != pem.size();
    if (need_write) {
        QFile out(QString::fromStdString(dest.string()));
        if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            out.write(pem);
            out.close();
        }
    }
    if (std::filesystem::is_regular_file(dest, ec)) {
        net::CurlHttpClient::set_ca_bundle_path(dest.string());
    }
}

}  // namespace

AppController::AppController(std::filesystem::path data_dir,
                             std::shared_ptr<net::IHttpClient> http_client,
                             QObject* parent)
    : QObject(parent),
      data_dir_(std::move(data_dir)),
      http_client_(http_client ? std::move(http_client)
                               : std::make_shared<net::CurlHttpClient>()) {
    std::error_code ec;
    std::filesystem::create_directories(data_dir_, ec);
    install_bundled_ca_certificates(data_dir_);

    const auto db_path = data_dir_ / "wakaru.db";
    (void)db_.open(db_path);
    db::MigrationRunner migrator(db_);
    db::CoreMigrationProvider migrations;
    (void)migrator.migrate(migrations);

    library_repo_ = std::make_unique<db::SqliteLibraryRepository>(db_);
    progress_repo_ = std::make_unique<db::SqliteProgressRepository>(db_);
    bookmark_repo_ = std::make_unique<db::SqliteBookmarkRepository>(db_);
    translation_cache_repo_ = std::make_unique<db::SqliteTranslationCacheRepository>(db_);
    stats_repo_ = std::make_unique<db::SqliteStatsRepository>(db_);
    series_context_repo_ = std::make_unique<db::SqliteSeriesContextRepository>(db_);
    watched_folder_repo_ = std::make_unique<db::SqliteWatchedFolderRepository>(db_);

    archive_factory_ = std::shared_ptr<archive::ArchiveFactory>(
        archive::ArchiveFactory::create_default().release());
    document_factory_ = document::DocumentFactory::create_default(archive_factory_);
    cover_extractor_ = std::make_unique<library::CoverExtractor>(*archive_factory_,
                                                                 data_dir_ / "covers");
    managed_storage_ = std::make_unique<library::ManagedStorage>(data_dir_ / "managed",
                                                                 *archive_factory_);
    library_scanner_ = std::make_unique<library::LibraryScanner>(
        *library_repo_, *watched_folder_repo_, *archive_factory_, *cover_extractor_,
        *managed_storage_);
    stats_tracker_ = std::make_unique<services::StatsTracker>(*stats_repo_);
    backup_service_ = std::make_unique<services::SqliteBackupService>(db_);

    const QString cfg_dir = QString::fromStdString(data_dir_.string());
    secret_store_ = std::make_unique<SecretStore>(cfg_dir + QStringLiteral("/.secrets.vault"));
    theme_manager_ = std::make_unique<ThemeManager>(cfg_dir + QStringLiteral("/theme.json"));
    i18n_manager_ = std::make_unique<I18nManager>(cfg_dir + QStringLiteral("/i18n"));
    shortcut_manager_ =
        std::make_unique<ShortcutManager>(cfg_dir + QStringLiteral("/shortcuts.json"));
    navigation_model_ =
        std::make_unique<NavigationModel>(cfg_dir + QStringLiteral("/navigation.json"));

    library_bridge_ = std::make_unique<LibraryBridge>(
        *library_repo_, *progress_repo_, *bookmark_repo_, *watched_folder_repo_, *library_scanner_,
        *cover_extractor_, archive_factory_.get(), cfg_dir + QStringLiteral("/series_meta.json"));
    stats_backup_bridge_ =
        std::make_unique<StatsBackupBridge>(*stats_tracker_, *backup_service_);
    web_source_bridge_ = std::make_unique<WebSourceBridge>(
        http_client_, *library_scanner_, data_dir_ / "downloads", secret_store_.get(),
        cfg_dir + QStringLiteral("/tracker_accounts.json"));
    translation_bridge_ = std::make_unique<TranslationBridge>(
        http_client_, *translation_cache_repo_, *series_context_repo_,
        cfg_dir + QStringLiteral("/translation_settings.json"), library_repo_.get(),
        archive_factory_.get(), secret_store_.get(), stats_tracker_.get());

    manga_reader_bridge_ = std::make_unique<MangaReaderBridge>(
        *library_repo_, *progress_repo_, *bookmark_repo_, *archive_factory_, *stats_tracker_,
        cfg_dir + QStringLiteral("/manga_reader_prefs.json"));
    document_reader_bridge_ = std::make_unique<DocumentReaderBridge>(
        *library_repo_, *progress_repo_, *bookmark_repo_, *document_factory_, *stats_tracker_,
        cfg_dir + QStringLiteral("/doc_reader_prefs.json"));
    audiobook_player_bridge_ = std::make_unique<AudiobookPlayerBridge>(
        *library_repo_, *progress_repo_, *stats_tracker_);

    translation_bridge_->setMangaReaderBridge(manga_reader_bridge_.get());

    QObject::connect(web_source_bridge_.get(), &WebSourceBridge::libraryUpdated,
                     library_bridge_.get(), &LibraryBridge::refresh);
    QObject::connect(web_source_bridge_.get(), &WebSourceBridge::itemImported,
                     library_bridge_.get(), &LibraryBridge::assignItemToSeries);
    QObject::connect(stats_backup_bridge_.get(), &StatsBackupBridge::databaseRestored,
                     library_bridge_.get(), &LibraryBridge::refresh);
    QObject::connect(stats_backup_bridge_.get(), &StatsBackupBridge::databaseRestored,
                     translation_bridge_.get(), &TranslationBridge::refresh);

    // Keep library & stats fresh whenever reader progress, bookmarks, or sessions update
    QObject::connect(manga_reader_bridge_.get(), &MangaReaderBridge::progressUpdated,
                     library_bridge_.get(), &LibraryBridge::refresh);
    QObject::connect(manga_reader_bridge_.get(), &MangaReaderBridge::progressUpdated,
                     stats_backup_bridge_.get(), &StatsBackupBridge::refresh);
    QObject::connect(document_reader_bridge_.get(), &DocumentReaderBridge::progressUpdated,
                     library_bridge_.get(), &LibraryBridge::refresh);
    QObject::connect(document_reader_bridge_.get(), &DocumentReaderBridge::progressUpdated,
                     stats_backup_bridge_.get(), &StatsBackupBridge::refresh);
    QObject::connect(audiobook_player_bridge_.get(), &AudiobookPlayerBridge::progressUpdated,
                     library_bridge_.get(), &LibraryBridge::refresh);
    QObject::connect(audiobook_player_bridge_.get(), &AudiobookPlayerBridge::progressUpdated,
                     stats_backup_bridge_.get(), &StatsBackupBridge::refresh);
}

}  // namespace wakaru::desktop
