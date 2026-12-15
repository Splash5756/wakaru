#pragma once

#include "wakaru/core/result.hpp"
#include "wakaru/core/types.hpp"
#include "wakaru/db/repositories.hpp"

#include <cstdint>
#include <map>
#include <optional>

namespace wakaru::services {

struct ActiveSession {
    std::optional<std::int64_t> item_id;
    MediaType media_type = MediaType::Unknown;
    std::int64_t started_at = 0;
    std::int32_t pages_read = 0;
    std::int32_t words_translated = 0;
};

struct DetailedStatsReport {
    StatsSummary overall;
    std::map<MediaType, StatsSummary> by_media_type;
    int active_days = 0;
    int current_streak_days = 0;
};

class IStatsTracker {
public:
    virtual ~IStatsTracker() = default;

    [[nodiscard]] virtual Result<void> start_session(std::optional<std::int64_t> item_id,
                                                     MediaType media_type,
                                                     std::int64_t now_unix = 0) = 0;
    virtual void record_pages_read(std::int32_t delta = 1) = 0;
    virtual void record_words_translated(std::int32_t delta = 1) = 0;

    [[nodiscard]] virtual Result<ReadingSessionStat> end_session(std::int64_t now_unix = 0) = 0;
    [[nodiscard]] virtual bool has_active_session() const noexcept = 0;
    [[nodiscard]] virtual std::optional<ActiveSession> active_session() const noexcept = 0;

    [[nodiscard]] virtual Result<DetailedStatsReport> get_report(
        std::optional<std::int64_t> since_unix = std::nullopt,
        std::int64_t now_unix = 0) = 0;
};

class StatsTracker final : public IStatsTracker {
public:
    explicit StatsTracker(db::IStatsRepository& stats_repo) noexcept : stats_repo_(stats_repo) {}

    [[nodiscard]] Result<void> start_session(std::optional<std::int64_t> item_id,
                                             MediaType media_type,
                                             std::int64_t now_unix = 0) override;
    void record_pages_read(std::int32_t delta = 1) override;
    void record_words_translated(std::int32_t delta = 1) override;

    [[nodiscard]] Result<ReadingSessionStat> end_session(std::int64_t now_unix = 0) override;
    [[nodiscard]] bool has_active_session() const noexcept override;
    [[nodiscard]] std::optional<ActiveSession> active_session() const noexcept override;

    [[nodiscard]] Result<DetailedStatsReport> get_report(
        std::optional<std::int64_t> since_unix = std::nullopt,
        std::int64_t now_unix = 0) override;

private:
    db::IStatsRepository& stats_repo_;
    std::optional<ActiveSession> active_;
};

}  // namespace wakaru::services
