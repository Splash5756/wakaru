#pragma once

#include "bridge/audiobook_player_bridge.hpp"
#include "bridge/document_reader_bridge.hpp"
#include "bridge/i18n_manager.hpp"
#include "bridge/library_bridge.hpp"
#include "bridge/manga_reader_bridge.hpp"
#include "bridge/navigation_model.hpp"
#include "bridge/secret_store.hpp"
#include "bridge/shortcut_manager.hpp"
#include "bridge/stats_backup_bridge.hpp"
#include "bridge/theme_manager.hpp"
#include "bridge/translation_bridge.hpp"
#include "bridge/web_source_bridge.hpp"

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/db/sqlite_database.hpp"
#include "wakaru/db/sqlite_repositories.hpp"
#include "wakaru/document/document_factory.hpp"
#include "wakaru/library/cover_extractor.hpp"
#include "wakaru/library/library_scanner.hpp"
#include "wakaru/library/managed_storage.hpp"
#include "wakaru/net/http_client.hpp"
#include "wakaru/services/backup_service.hpp"
#include "wakaru/services/stats_tracker.hpp"

#include <QObject>
#include <QString>

#include <filesystem>
#include <memory>

namespace wakaru::desktop {

// Thin composition root wiring core C++20 services to QML bridge objects.
class AppController final : public QObject {
    Q_OBJECT

public:
    explicit AppController(std::filesystem::path data_dir,
                           std::shared_ptr<net::IHttpClient> http_client = nullptr,
                           QObject* parent = nullptr);

    [[nodiscard]] ThemeManager* themeManager() noexcept { return theme_manager_.get(); }
    [[nodiscard]] I18nManager* i18nManager() noexcept { return i18n_manager_.get(); }
    [[nodiscard]] ShortcutManager* shortcutManager() noexcept { return shortcut_manager_.get(); }
    [[nodiscard]] NavigationModel* navigationModel() noexcept { return navigation_model_.get(); }
    [[nodiscard]] LibraryBridge* libraryBridge() noexcept { return library_bridge_.get(); }
    [[nodiscard]] StatsBackupBridge* statsBackupBridge() noexcept {
        return stats_backup_bridge_.get();
    }
    [[nodiscard]] WebSourceBridge* webSourceBridge() noexcept { return web_source_bridge_.get(); }
    [[nodiscard]] TranslationBridge* translationBridge() noexcept {
        return translation_bridge_.get();
    }
    [[nodiscard]] MangaReaderBridge* mangaReaderBridge() noexcept {
        return manga_reader_bridge_.get();
    }
    [[nodiscard]] DocumentReaderBridge* documentReaderBridge() noexcept {
        return document_reader_bridge_.get();
    }
    [[nodiscard]] AudiobookPlayerBridge* audiobookPlayerBridge() noexcept {
        return audiobook_player_bridge_.get();
    }

    [[nodiscard]] db::SqliteDatabase& database() noexcept { return db_; }
    [[nodiscard]] db::ILibraryRepository& libraryRepository() noexcept { return *library_repo_; }
    [[nodiscard]] archive::IArchiveFactory& archiveFactory() noexcept { return *archive_factory_; }
    [[nodiscard]] SecretStore* secretStore() noexcept { return secret_store_.get(); }
    [[nodiscard]] std::shared_ptr<net::IHttpClient> httpClient() const noexcept {
        return http_client_;
    }

private:
    std::filesystem::path data_dir_;

    // Core services
    db::SqliteDatabase db_;
    std::unique_ptr<db::SqliteLibraryRepository> library_repo_;
    std::unique_ptr<db::SqliteProgressRepository> progress_repo_;
    std::unique_ptr<db::SqliteBookmarkRepository> bookmark_repo_;
    std::unique_ptr<db::SqliteTranslationCacheRepository> translation_cache_repo_;
    std::unique_ptr<db::SqliteStatsRepository> stats_repo_;
    std::unique_ptr<db::SqliteSeriesContextRepository> series_context_repo_;
    std::unique_ptr<db::SqliteWatchedFolderRepository> watched_folder_repo_;

    std::shared_ptr<archive::ArchiveFactory> archive_factory_;
    std::unique_ptr<document::DocumentFactory> document_factory_;
    std::unique_ptr<library::CoverExtractor> cover_extractor_;
    std::unique_ptr<library::ManagedStorage> managed_storage_;
    std::unique_ptr<library::LibraryScanner> library_scanner_;
    std::unique_ptr<services::StatsTracker> stats_tracker_;
    std::unique_ptr<services::SqliteBackupService> backup_service_;
    std::shared_ptr<net::IHttpClient> http_client_;

    // QML bridges
    std::unique_ptr<SecretStore> secret_store_;
    std::unique_ptr<ThemeManager> theme_manager_;
    std::unique_ptr<I18nManager> i18n_manager_;
    std::unique_ptr<ShortcutManager> shortcut_manager_;
    std::unique_ptr<NavigationModel> navigation_model_;
    std::unique_ptr<LibraryBridge> library_bridge_;
    std::unique_ptr<StatsBackupBridge> stats_backup_bridge_;
    std::unique_ptr<WebSourceBridge> web_source_bridge_;
    std::unique_ptr<TranslationBridge> translation_bridge_;
    std::unique_ptr<MangaReaderBridge> manga_reader_bridge_;
    std::unique_ptr<DocumentReaderBridge> document_reader_bridge_;
    std::unique_ptr<AudiobookPlayerBridge> audiobook_player_bridge_;
};

}  // namespace wakaru::desktop
