#pragma once

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/core/result.hpp"
#include "wakaru/core/types.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace wakaru::library {

enum class ImportMode {
    HardlinkOrIndex = 0,  // Zero extra disk usage: hardlink on same FS, index reference across FS
    IndexOnly,            // Never link/copy file; only write fast index sidecar
    Copy,                 // Explicitly copy file into managed directory
};

struct ManagedIndex {
    std::string item_key;
    std::string source_path;
    std::string managed_path;
    MediaType media_type = MediaType::Unknown;
    std::string content_hash;
    std::int64_t file_size = 0;
    std::int32_t chapter_count = 0;
    std::int32_t page_count = 0;
    std::vector<std::string> entries;
};

struct ManagedImportResult {
    std::string item_key;
    std::filesystem::path managed_path;
    std::filesystem::path index_path;
    std::string content_hash;
    std::int64_t file_size = 0;
    std::int32_t chapter_count = 0;
    std::int32_t page_count = 0;
    bool used_hardlink = false;
    bool used_copy = false;
};

class IManagedStorage {
public:
    virtual ~IManagedStorage() = default;

    [[nodiscard]] virtual Result<ManagedImportResult> import_item(
        const std::filesystem::path& source_path,
        MediaType media_type,
        ImportMode mode = ImportMode::HardlinkOrIndex) = 0;

    [[nodiscard]] virtual Result<ManagedIndex> load_index(
        const std::filesystem::path& index_path) const = 0;

    [[nodiscard]] virtual Result<void> remove_managed(std::string_view item_key) = 0;
};

class ManagedStorage final : public IManagedStorage {
public:
    ManagedStorage(std::filesystem::path managed_root,
                   const archive::IArchiveFactory& archive_factory);

    [[nodiscard]] Result<ManagedImportResult> import_item(
        const std::filesystem::path& source_path,
        MediaType media_type,
        ImportMode mode = ImportMode::HardlinkOrIndex) override;

    [[nodiscard]] Result<ManagedIndex> load_index(
        const std::filesystem::path& index_path) const override;

    [[nodiscard]] Result<void> remove_managed(std::string_view item_key) override;

private:
    std::filesystem::path managed_root_;
    const archive::IArchiveFactory& archive_factory_;
};

}  // namespace wakaru::library
