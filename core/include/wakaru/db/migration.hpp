#pragma once

#include "wakaru/core/result.hpp"
#include "wakaru/db/sqlite_database.hpp"

#include <string>
#include <vector>

namespace wakaru::db {

struct Migration {
    int version = 0;
    std::string name;
    std::string up_sql;
};

class IMigrationProvider {
public:
    virtual ~IMigrationProvider() = default;
    [[nodiscard]] virtual std::vector<Migration> migrations() const = 0;
};

class CoreMigrationProvider final : public IMigrationProvider {
public:
    [[nodiscard]] std::vector<Migration> migrations() const override;
};

class MigrationRunner {
public:
    explicit MigrationRunner(SqliteDatabase& db);

    // Applies all pending migrations in ascending version order.
    // Returns the number of newly applied migrations.
    [[nodiscard]] Result<int> migrate(const IMigrationProvider& provider);

    [[nodiscard]] Result<int> current_version();

private:
    [[nodiscard]] Result<void> ensure_migrations_table();
    [[nodiscard]] Result<bool> is_applied(int version);

    SqliteDatabase& db_;
};

}  // namespace wakaru::db
