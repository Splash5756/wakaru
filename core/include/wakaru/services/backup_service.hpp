#pragma once

#include "wakaru/core/result.hpp"
#include "wakaru/db/sqlite_database.hpp"

#include <cstdint>
#include <filesystem>
#include <string>

namespace wakaru::services {

struct BackupInfo {
    std::filesystem::path path;
    int schema_version = 0;
    std::int64_t created_at = 0;
    std::uint64_t file_size_bytes = 0;
    std::string sha256;
};

class IBackupService {
public:
    virtual ~IBackupService() = default;

    // Atomically exports a consistent, integrity-checked snapshot of the database.
    [[nodiscard]] virtual Result<BackupInfo> export_database(
        const std::filesystem::path& destination_path) = 0;

    // Validates integrity and Wakaru schema structure of a backup file.
    [[nodiscard]] virtual Result<BackupInfo> verify_backup(
        const std::filesystem::path& backup_path) const = 0;

    // Verifies and restores the backup into the live database cleanly.
    [[nodiscard]] virtual Result<void> import_database(
        const std::filesystem::path& backup_path) = 0;
};

class SqliteBackupService final : public IBackupService {
public:
    explicit SqliteBackupService(db::SqliteDatabase& db) noexcept : db_(db) {}

    [[nodiscard]] Result<BackupInfo> export_database(
        const std::filesystem::path& destination_path) override;

    [[nodiscard]] Result<BackupInfo> verify_backup(
        const std::filesystem::path& backup_path) const override;

    [[nodiscard]] Result<void> import_database(const std::filesystem::path& backup_path) override;

private:
    db::SqliteDatabase& db_;
};

}  // namespace wakaru::services
