#include "wakaru/db/sqlite_database.hpp"

#include <sqlite3.h>

#include <utility>

namespace wakaru::db {

namespace {

[[nodiscard]] std::string sqlite_err_msg(sqlite3* db, int rc) {
    if (db != nullptr) {
        const char* msg = sqlite3_errmsg(db);
        if (msg != nullptr) {
            return std::string(msg);
        }
    }
    const char* str = sqlite3_errstr(rc);
    return str != nullptr ? std::string(str) : "Unknown SQLite error";
}

}  // namespace

SqliteStatement::SqliteStatement(sqlite3* db, sqlite3_stmt* stmt) noexcept
    : db_(db), stmt_(stmt) {}

SqliteStatement::~SqliteStatement() {
    finalize();
}

SqliteStatement::SqliteStatement(SqliteStatement&& other) noexcept
    : db_(std::exchange(other.db_, nullptr)), stmt_(std::exchange(other.stmt_, nullptr)) {}

SqliteStatement& SqliteStatement::operator=(SqliteStatement&& other) noexcept {
    if (this != &other) {
        finalize();
        db_ = std::exchange(other.db_, nullptr);
        stmt_ = std::exchange(other.stmt_, nullptr);
    }
    return *this;
}

void SqliteStatement::finalize() noexcept {
    if (stmt_ != nullptr) {
        sqlite3_finalize(stmt_);
        stmt_ = nullptr;
    }
    db_ = nullptr;
}

Result<void> SqliteStatement::bind_int(int index, int value) {
    const int rc = sqlite3_bind_int(stmt_, index, value);
    if (rc != SQLITE_OK) {
        return Result<void>::err(ErrorCode::DatabaseError, sqlite_err_msg(db_, rc));
    }
    return Result<void>::ok();
}

Result<void> SqliteStatement::bind_int64(int index, std::int64_t value) {
    const int rc = sqlite3_bind_int64(stmt_, index, static_cast<sqlite3_int64>(value));
    if (rc != SQLITE_OK) {
        return Result<void>::err(ErrorCode::DatabaseError, sqlite_err_msg(db_, rc));
    }
    return Result<void>::ok();
}

Result<void> SqliteStatement::bind_double(int index, double value) {
    const int rc = sqlite3_bind_double(stmt_, index, value);
    if (rc != SQLITE_OK) {
        return Result<void>::err(ErrorCode::DatabaseError, sqlite_err_msg(db_, rc));
    }
    return Result<void>::ok();
}

Result<void> SqliteStatement::bind_text(int index, std::string_view value) {
    const int rc = sqlite3_bind_text(stmt_, index, value.data(),
                                     static_cast<int>(value.size()), SQLITE_TRANSIENT);
    if (rc != SQLITE_OK) {
        return Result<void>::err(ErrorCode::DatabaseError, sqlite_err_msg(db_, rc));
    }
    return Result<void>::ok();
}

Result<void> SqliteStatement::bind_null(int index) {
    const int rc = sqlite3_bind_null(stmt_, index);
    if (rc != SQLITE_OK) {
        return Result<void>::err(ErrorCode::DatabaseError, sqlite_err_msg(db_, rc));
    }
    return Result<void>::ok();
}

Result<void> SqliteStatement::bind_optional_int64(int index, std::optional<std::int64_t> value) {
    if (value.has_value()) {
        return bind_int64(index, *value);
    }
    return bind_null(index);
}

Result<StepStatus> SqliteStatement::step() {
    const int rc = sqlite3_step(stmt_);
    if (rc == SQLITE_ROW) {
        return Result<StepStatus>::ok(StepStatus::Row);
    }
    if (rc == SQLITE_DONE) {
        return Result<StepStatus>::ok(StepStatus::Done);
    }
    return Result<StepStatus>::err(ErrorCode::DatabaseError, sqlite_err_msg(db_, rc));
}

Result<void> SqliteStatement::reset() {
    const int rc = sqlite3_reset(stmt_);
    if (rc != SQLITE_OK) {
        return Result<void>::err(ErrorCode::DatabaseError, sqlite_err_msg(db_, rc));
    }
    sqlite3_clear_bindings(stmt_);
    return Result<void>::ok();
}

bool SqliteStatement::is_null(int col) const noexcept {
    return sqlite3_column_type(stmt_, col) == SQLITE_NULL;
}

int SqliteStatement::column_int(int col) const noexcept {
    return sqlite3_column_int(stmt_, col);
}

std::int64_t SqliteStatement::column_int64(int col) const noexcept {
    return static_cast<std::int64_t>(sqlite3_column_int64(stmt_, col));
}

double SqliteStatement::column_double(int col) const noexcept {
    return sqlite3_column_double(stmt_, col);
}

std::string SqliteStatement::column_text(int col) const {
    const unsigned char* ptr = sqlite3_column_text(stmt_, col);
    if (ptr == nullptr) {
        return {};
    }
    const int len = sqlite3_column_bytes(stmt_, col);
    return std::string(reinterpret_cast<const char*>(ptr), static_cast<std::size_t>(len));
}

std::optional<std::int64_t> SqliteStatement::column_optional_int64(int col) const noexcept {
    if (is_null(col)) {
        return std::nullopt;
    }
    return column_int64(col);
}

SqliteDatabase::~SqliteDatabase() {
    close();
}

SqliteDatabase::SqliteDatabase(SqliteDatabase&& other) noexcept
    : db_(std::exchange(other.db_, nullptr)), path_(std::move(other.path_)) {}

SqliteDatabase& SqliteDatabase::operator=(SqliteDatabase&& other) noexcept {
    if (this != &other) {
        close();
        db_ = std::exchange(other.db_, nullptr);
        path_ = std::move(other.path_);
    }
    return *this;
}

Result<void> SqliteDatabase::open(const std::filesystem::path& path) {
    close();

    const bool is_memory = (path == ":memory:");
    if (!is_memory && path.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            return Result<void>::err(ErrorCode::IoError,
                                     "Failed to create database directory: " + ec.message());
        }
    }

    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
    const int rc = sqlite3_open_v2(path.string().c_str(), &db_, flags, nullptr);
    if (rc != SQLITE_OK) {
        std::string msg = sqlite_err_msg(db_, rc);
        close();
        return Result<void>::err(ErrorCode::DatabaseError, "Failed to open SQLite DB: " + msg);
    }

    path_ = path;
    sqlite3_busy_timeout(db_, 5000);

    auto fk_res = execute("PRAGMA foreign_keys = ON;");
    if (!fk_res) {
        close();
        return fk_res;
    }

    if (!is_memory) {
        auto wal_res = execute("PRAGMA journal_mode = WAL; PRAGMA synchronous = NORMAL;");
        if (!wal_res) {
            close();
            return wal_res;
        }
    }

    return Result<void>::ok();
}

void SqliteDatabase::close() {
    if (db_ != nullptr) {
        sqlite3_close_v2(db_);
        db_ = nullptr;
    }
    path_.clear();
}

bool SqliteDatabase::is_open() const noexcept {
    return db_ != nullptr;
}

const std::filesystem::path& SqliteDatabase::path() const noexcept {
    return path_;
}

Result<void> SqliteDatabase::execute(std::string_view sql) {
    if (!is_open()) {
        return Result<void>::err(ErrorCode::DatabaseError, "Database is not open");
    }
    const std::string sql_str(sql);
    char* err_msg = nullptr;
    const int rc = sqlite3_exec(db_, sql_str.c_str(), nullptr, nullptr, &err_msg);
    if (rc != SQLITE_OK) {
        std::string msg = (err_msg != nullptr) ? std::string(err_msg) : sqlite_err_msg(db_, rc);
        if (err_msg != nullptr) {
            sqlite3_free(err_msg);
        }
        return Result<void>::err(ErrorCode::DatabaseError, msg);
    }
    return Result<void>::ok();
}

Result<void> SqliteDatabase::begin_transaction() {
    return execute("BEGIN IMMEDIATE TRANSACTION;");
}

Result<void> SqliteDatabase::commit_transaction() {
    return execute("COMMIT;");
}

Result<void> SqliteDatabase::rollback_transaction() {
    return execute("ROLLBACK;");
}

Result<int> SqliteDatabase::schema_version() {
    if (!is_open()) {
        return Result<int>::err(ErrorCode::DatabaseError, "Database is not open");
    }
    auto check_stmt = prepare(
        "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='schema_migrations';");
    if (!check_stmt) {
        return Result<int>::err(check_stmt.error());
    }
    auto step_res = check_stmt.value().step();
    if (!step_res) {
        return Result<int>::err(step_res.error());
    }
    if (step_res.value() != StepStatus::Row || check_stmt.value().column_int(0) == 0) {
        return Result<int>::ok(0);
    }

    auto ver_stmt = prepare("SELECT COALESCE(MAX(version), 0) FROM schema_migrations;");
    if (!ver_stmt) {
        return Result<int>::err(ver_stmt.error());
    }
    auto ver_step = ver_stmt.value().step();
    if (!ver_step) {
        return Result<int>::err(ver_step.error());
    }
    return Result<int>::ok(ver_stmt.value().column_int(0));
}

Result<SqliteStatement> SqliteDatabase::prepare(std::string_view sql) {
    if (!is_open()) {
        return Result<SqliteStatement>::err(ErrorCode::DatabaseError, "Database is not open");
    }
    sqlite3_stmt* stmt = nullptr;
    const int rc = sqlite3_prepare_v2(db_, sql.data(), static_cast<int>(sql.size()), &stmt, nullptr);
    if (rc != SQLITE_OK) {
        return Result<SqliteStatement>::err(ErrorCode::DatabaseError, sqlite_err_msg(db_, rc));
    }
    return Result<SqliteStatement>::ok(SqliteStatement(db_, stmt));
}

std::int64_t SqliteDatabase::last_insert_rowid() const noexcept {
    if (db_ == nullptr) {
        return 0;
    }
    return static_cast<std::int64_t>(sqlite3_last_insert_rowid(db_));
}

int SqliteDatabase::changes() const noexcept {
    if (db_ == nullptr) {
        return 0;
    }
    return sqlite3_changes(db_);
}

}  // namespace wakaru::db
