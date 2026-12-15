#pragma once

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/core/result.hpp"
#include "wakaru/core/types.hpp"
#include "wakaru/db/repositories.hpp"
#include "wakaru/library/cover_extractor.hpp"
#include "wakaru/library/managed_storage.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace wakaru::library {

struct ScanReport {
    int added = 0;
    int updated = 0;
    int skipped = 0;
    int removed = 0;
    std::vector<std::string> errors;
};

[[nodiscard]] MediaType classify_file_media_type(const std::filesystem::path& path);
[[nodiscard]] bool is_supported_media_file(const std::filesystem::path& path);

class ILibraryScanner {
public:
    virtual ~ILibraryScanner() = default;

    [[nodiscard]] virtual Result<ScanReport> scan_watched_folder(
        const std::filesystem::path& folder,
        bool recursive = true) = 0;

    [[nodiscard]] virtual Result<ScanReport> scan_all_watched_folders() = 0;

    [[nodiscard]] virtual Result<LibraryItem> import_manual_item(
        const std::filesystem::path& source_path,
        ImportMode mode = ImportMode::HardlinkOrIndex) = 0;
};

class LibraryScanner final : public ILibraryScanner {
public:
    LibraryScanner(db::ILibraryRepository& library_repo,
                   db::IWatchedFolderRepository& watched_repo,
                   const archive::IArchiveFactory& archive_factory,
                   ICoverExtractor& cover_extractor,
                   IManagedStorage& managed_storage);

    [[nodiscard]] Result<ScanReport> scan_watched_folder(
        const std::filesystem::path& folder,
        bool recursive = true) override;

    [[nodiscard]] Result<ScanReport> scan_all_watched_folders() override;

    [[nodiscard]] Result<LibraryItem> import_manual_item(
        const std::filesystem::path& source_path,
        ImportMode mode = ImportMode::HardlinkOrIndex) override;

private:
    [[nodiscard]] Result<LibraryItem> build_watched_item(const std::filesystem::path& item_path,
                                                         MediaType media_type,
                                                         const std::filesystem::path& root_folder);

    db::ILibraryRepository& library_repo_;
    db::IWatchedFolderRepository& watched_repo_;
    const archive::IArchiveFactory& archive_factory_;
    ICoverExtractor& cover_extractor_;
    IManagedStorage& managed_storage_;
};

}  // namespace wakaru::library
