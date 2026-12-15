#pragma once

#include "wakaru/db/database_interface.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

struct sqlite3;
struct sqlite3_stmt;

namespace wakaru::db {

enum class StepStatus {
    Row,
    Done,
};

class SqliteStatement {
public:
    SqliteStatement() = default;
    explicit SqliteStatement(sqlite3* db, sqlite3_stmt* stmt) noexcept;
    ~SqliteStatement();

    SqliteStatement(const SqliteStatement&) = delete;
    SqliteStatement& operator=(const SqliteStatement&) = delete;

    SqliteStatement(SqliteStatement&& other) noexcept;
    SqliteStatement& operator=(SqliteStatement&& other) noexcept;

    [[nodiscard]] Result<void> bind_int(int index, int value);
    [[nodiscard]] Result<void> bind_int64(int index, std::int64_t value);
    [[nodiscard]] Result<void> bind_double(int index, double value);
    [[nodiscard]] Result<void> bind_text(int index, std::string_view value);
    [[nodiscard]] Result<void> bind_null(int index);
    [[nodiscard]] Result<void> bind_optional_int64(int index, std::optional<std::int64_t> value);

    [[nodiscard]] Result<StepStatus> step();
    [[nodiscard]] Result<void> reset();

    [[nodiscard]] bool is_null(int col) const noexcept;
    [[nodiscard]] int column_int(int col) const noexcept;
    [[nodiscard]] std::int64_t column_int64(int col) const noexcept;
    [[nodiscard]] double column_double(int col) const noexcept;
    [[nodiscard]] std::string column_text(int col) const;
    [[nodiscard]] std::optional<std::int64_t> column_optional_int64(int col) const noexcept;

private:
    void finalize() noexcept;

    sqlite3* db_ = nullptr;
    sqlite3_stmt* stmt_ = nullptr;
};

class SqliteDatabase final : public IDatabase {
public:
    SqliteDatabase() = default;
    ~SqliteDatabase() override;

    SqliteDatabase(const SqliteDatabase&) = delete;
    SqliteDatabase& operator=(const SqliteDatabase&) = delete;

    SqliteDatabase(SqliteDatabase&& other) noexcept;
    SqliteDatabase& operator=(SqliteDatabase&& other) noexcept;

    [[nodiscard]] Result<void> open(const std::filesystem::path& path) override;
    void close() override;
    [[nodiscard]] bool is_open() const noexcept override;
    [[nodiscard]] const std::filesystem::path& path() const noexcept override;

    [[nodiscard]] Result<void> execute(std::string_view sql) override;
    [[nodiscard]] Result<void> begin_transaction() override;
    [[nodiscard]] Result<void> commit_transaction() override;
    [[nodiscard]] Result<void> rollback_transaction() override;
    [[nodiscard]] Result<int> schema_version() override;

    [[nodiscard]] Result<SqliteStatement> prepare(std::string_view sql);
    [[nodiscard]] std::int64_t last_insert_rowid() const noexcept;
    [[nodiscard]] int changes() const noexcept;
    [[nodiscard]] sqlite3* native_handle() const noexcept { return db_; }

private:
    sqlite3* db_ = nullptr;
    std::filesystem::path path_;
};

}  // namespace wakaru::db
