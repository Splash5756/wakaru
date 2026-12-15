#pragma once

#include "wakaru/core/result.hpp"

#include <filesystem>
#include <string_view>

namespace wakaru::db {

class IDatabase {
public:
    virtual ~IDatabase() = default;

    [[nodiscard]] virtual Result<void> open(const std::filesystem::path& path) = 0;
    virtual void close() = 0;
    [[nodiscard]] virtual bool is_open() const noexcept = 0;
    [[nodiscard]] virtual const std::filesystem::path& path() const noexcept = 0;

    [[nodiscard]] virtual Result<void> execute(std::string_view sql) = 0;
    [[nodiscard]] virtual Result<void> begin_transaction() = 0;
    [[nodiscard]] virtual Result<void> commit_transaction() = 0;
    [[nodiscard]] virtual Result<void> rollback_transaction() = 0;
    [[nodiscard]] virtual Result<int> schema_version() = 0;
};

class TransactionGuard {
public:
    explicit TransactionGuard(IDatabase& db) : db_(db) {}

    ~TransactionGuard() {
        if (active_) {
            (void)db_.rollback_transaction();
        }
    }

    TransactionGuard(const TransactionGuard&) = delete;
    TransactionGuard& operator=(const TransactionGuard&) = delete;

    [[nodiscard]] Result<void> begin() {
        auto res = db_.begin_transaction();
        if (res.is_ok()) {
            active_ = true;
        }
        return res;
    }

    [[nodiscard]] Result<void> commit() {
        if (!active_) {
            return Result<void>::err(ErrorCode::InvalidArgument, "Transaction is not active");
        }
        auto res = db_.commit_transaction();
        if (res.is_ok()) {
            active_ = false;
        }
        return res;
    }

    void rollback() {
        if (active_) {
            (void)db_.rollback_transaction();
            active_ = false;
        }
    }

private:
    IDatabase& db_;
    bool active_ = false;
};

}  // namespace wakaru::db
