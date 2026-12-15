#include "wakaru/services/backup_service.hpp"

#include "wakaru/core/hash_utils.hpp"
#include "wakaru/core/types.hpp"

#include <sqlite3.h>

#include <array>
#include <fstream>
#include <vector>

namespace wakaru::services {

namespace {

Result<void> run_sqlite_backup(sqlite3* dest, sqlite3* src) {
    sqlite3_backup* backup = sqlite3_backup_init(dest, "main", src, "main");
    if (backup == nullptr) {
        const char* msg = sqlite3_errmsg(dest);
        return Result<void>::err(ErrorCode::DatabaseError,
                                 std::string("sqlite3_backup_init failed: ") +
                                     (msg != nullptr ? msg : "unknown error"));
    }

    int rc = SQLITE_OK;
    do {
        rc = sqlite3_backup_step(backup, 256);
        if (rc == SQLITE_BUSY || rc == SQLITE_LOCKED) {
            sqlite3_sleep(10);
        }
    } while (rc == SQLITE_OK || rc == SQLITE_BUSY || rc == SQLITE_LOCKED);

    const int finish_rc = sqlite3_backup_finish(backup);
    if (rc != SQLITE_DONE || finish_rc != SQLITE_OK) {
        const char* msg = sqlite3_errmsg(dest);
        return Result<void>::err(ErrorCode::DatabaseError,
                                 std::string("SQLite online backup failed: ") +
                                     (msg != nullptr ? msg : sqlite3_errstr(finish_rc)));
    }
    return Result<void>::ok();
}

Result<std::string> compute_full_file_sha256(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return Result<std::string>::err(ErrorCode::IoError,
                                        "Failed to open file for checksum: " + path.string());
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    return Result<std::string>::ok(sha256_hex(bytes));
}

Result<void> check_integrity_and_schema(sqlite3* handle, int& out_schema_version) {
    // 1. Run PRAGMA integrity_check.
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(handle, "PRAGMA integrity_check;", -1, &stmt, nullptr) !=
            SQLITE_OK) {
            return Result<void>::err(ErrorCode::CorruptedData, "Failed to run integrity check");
        }
        const int rc = sqlite3_step(stmt);
        std::string result_str;
        if (rc == SQLITE_ROW) {
            const unsigned char* txt = sqlite3_column_text(stmt, 0);
            if (txt != nullptr) {
                result_str = reinterpret_cast<const char*>(txt);
            }
        }
        sqlite3_finalize(stmt);
        if (result_str != "ok") {
            return Result<void>::err(ErrorCode::CorruptedData,
                                     "SQLite integrity check failed: " + result_str);
        }
    }

    // 2. Verify required Wakaru tables exist.
    static constexpr std::array<const char*, 5> kRequiredTables = {
        "schema_migrations", "library_items", "reading_progress", "bookmarks", "translation_cache",
    };

    for (const char* table : kRequiredTables) {
        sqlite3_stmt* stmt = nullptr;
        const std::string sql =
            "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name=?1;";
        if (sqlite3_prepare_v2(handle, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            return Result<void>::err(ErrorCode::CorruptedData, "Failed to inspect backup schema");
        }
        sqlite3_bind_text(stmt, 1, table, -1, SQLITE_STATIC);
        int found = 0;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            found = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
        if (found == 0) {
            return Result<void>::err(ErrorCode::CorruptedData,
                                     std::string("Backup missing required table: ") + table);
        }
    }

    // 3. Read schema version.
    {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(handle, "SELECT COALESCE(MAX(version), 0) FROM schema_migrations;",
                               -1, &stmt, nullptr) != SQLITE_OK) {
            return Result<void>::err(ErrorCode::CorruptedData,
                                     "Failed to query backup schema version");
        }
        out_schema_version = 0;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            out_schema_version = sqlite3_column_int(stmt, 0);
        }
        sqlite3_finalize(stmt);
    }

    return Result<void>::ok();
}

}  // namespace

Result<BackupInfo> SqliteBackupService::export_database(
    const std::filesystem::path& destination_path) {
    if (!db_.is_open() || db_.native_handle() == nullptr) {
        return Result<BackupInfo>::err(ErrorCode::DatabaseError, "Source database is not open");
    }
    if (destination_path.empty()) {
        return Result<BackupInfo>::err(ErrorCode::InvalidArgument,
                                       "Destination backup path cannot be empty");
    }

    std::error_code ec;
    if (destination_path.has_parent_path()) {
        std::filesystem::create_directories(destination_path.parent_path(), ec);
        if (ec) {
            return Result<BackupInfo>::err(ErrorCode::IoError,
                                           "Failed to create backup directory: " + ec.message());
        }
    }

    auto tmp_path = destination_path;
    tmp_path += ".tmp";
    std::filesystem::remove(tmp_path, ec);

    sqlite3* dest_db = nullptr;
    const int open_rc = sqlite3_open_v2(tmp_path.string().c_str(), &dest_db,
                                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    if (open_rc != SQLITE_OK || dest_db == nullptr) {
        std::string msg = (dest_db != nullptr) ? sqlite3_errmsg(dest_db) : sqlite3_errstr(open_rc);
        if (dest_db != nullptr) sqlite3_close_v2(dest_db);
        std::filesystem::remove(tmp_path, ec);
        return Result<BackupInfo>::err(ErrorCode::DatabaseError,
                                       "Failed to create temp backup file: " + msg);
    }

    auto backup_res = run_sqlite_backup(dest_db, db_.native_handle());
    int version = 0;
    if (backup_res.is_ok()) {
        backup_res = check_integrity_and_schema(dest_db, version);
    }
    sqlite3_close_v2(dest_db);

    if (!backup_res) {
        std::filesystem::remove(tmp_path, ec);
        return Result<BackupInfo>::err(backup_res.error());
    }

    std::filesystem::rename(tmp_path, destination_path, ec);
    if (ec) {
        std::filesystem::remove(tmp_path, ec);
        return Result<BackupInfo>::err(ErrorCode::IoError,
                                       "Failed to finalize backup file: " + ec.message());
    }

    auto hash_res = compute_full_file_sha256(destination_path);
    if (!hash_res) {
        return Result<BackupInfo>::err(hash_res.error());
    }

    BackupInfo info;
    info.path = destination_path;
    info.schema_version = version;
    info.created_at = current_unix_timestamp();
    info.file_size_bytes = std::filesystem::file_size(destination_path, ec);
    info.sha256 = std::move(hash_res.value());
    return Result<BackupInfo>::ok(std::move(info));
}

Result<BackupInfo> SqliteBackupService::verify_backup(
    const std::filesystem::path& backup_path) const {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(backup_path, ec)) {
        return Result<BackupInfo>::err(ErrorCode::NotFound,
                                       "Backup file not found: " + backup_path.string());
    }

    sqlite3* handle = nullptr;
    const int rc =
        sqlite3_open_v2(backup_path.string().c_str(), &handle, SQLITE_OPEN_READONLY, nullptr);
    if (rc != SQLITE_OK || handle == nullptr) {
        if (handle != nullptr) sqlite3_close_v2(handle);
        return Result<BackupInfo>::err(ErrorCode::CorruptedData,
                                       "Backup is not a valid SQLite database");
    }

    int version = 0;
    auto check_res = check_integrity_and_schema(handle, version);
    sqlite3_close_v2(handle);
    if (!check_res) {
        return Result<BackupInfo>::err(check_res.error());
    }

    auto hash_res = compute_full_file_sha256(backup_path);
    if (!hash_res) {
        return Result<BackupInfo>::err(hash_res.error());
    }

    BackupInfo info;
    info.path = backup_path;
    info.schema_version = version;
    info.created_at = current_unix_timestamp();
    info.file_size_bytes = std::filesystem::file_size(backup_path, ec);
    info.sha256 = std::move(hash_res.value());
    return Result<BackupInfo>::ok(std::move(info));
}

Result<void> SqliteBackupService::import_database(const std::filesystem::path& backup_path) {
    if (!db_.is_open() || db_.native_handle() == nullptr) {
        return Result<void>::err(ErrorCode::DatabaseError, "Target database is not open");
    }

    auto verified = verify_backup(backup_path);
    if (!verified) {
        return Result<void>::err(verified.error());
    }

    sqlite3* src_db = nullptr;
    const int rc =
        sqlite3_open_v2(backup_path.string().c_str(), &src_db, SQLITE_OPEN_READONLY, nullptr);
    if (rc != SQLITE_OK || src_db == nullptr) {
        if (src_db != nullptr) sqlite3_close_v2(src_db);
        return Result<void>::err(ErrorCode::DatabaseError,
                                 "Failed to open backup for import: " + backup_path.string());
    }

    auto restore_res = run_sqlite_backup(db_.native_handle(), src_db);
    sqlite3_close_v2(src_db);
    if (!restore_res) {
        return restore_res;
    }

    // Re-assert foreign keys on the live connection after restore.
    return db_.execute("PRAGMA foreign_keys = ON;");
}

}  // namespace wakaru::services
