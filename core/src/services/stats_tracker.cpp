#include "wakaru/services/stats_tracker.hpp"

#include <algorithm>
#include <set>

namespace wakaru::services {

namespace {

constexpr std::int64_t kSecondsPerDay = 86400;

std::int64_t unix_day(std::int64_t ts) noexcept {
    return ts >= 0 ? (ts / kSecondsPerDay) : ((ts - kSecondsPerDay + 1) / kSecondsPerDay);
}

}  // namespace

Result<void> StatsTracker::start_session(std::optional<std::int64_t> item_id,
                                         MediaType media_type,
                                         std::int64_t now_unix) {
    if (active_.has_value()) {
        return Result<void>::err(ErrorCode::AlreadyExists,
                                 "A reading/listening session is already active");
    }

    ActiveSession s;
    s.item_id = item_id;
    s.media_type = media_type;
    s.started_at = (now_unix > 0) ? now_unix : current_unix_timestamp();
    active_ = s;
    return Result<void>::ok();
}

void StatsTracker::record_pages_read(std::int32_t delta) {
    if (active_.has_value() && delta > 0) {
        active_->pages_read += delta;
    }
}

void StatsTracker::record_words_translated(std::int32_t delta) {
    if (active_.has_value() && delta > 0) {
        active_->words_translated += delta;
    }
}

Result<ReadingSessionStat> StatsTracker::end_session(std::int64_t now_unix) {
    if (!active_.has_value()) {
        return Result<ReadingSessionStat>::err(ErrorCode::InvalidArgument,
                                               "No active reading/listening session to end");
    }

    const ActiveSession s = *active_;
    const std::int64_t end_ts = (now_unix > 0) ? now_unix : current_unix_timestamp();
    const std::int64_t duration = std::max<std::int64_t>(0, end_ts - s.started_at);

    ReadingSessionStat stat;
    stat.item_id = s.item_id;
    stat.media_type = s.media_type;
    stat.started_at = s.started_at;
    stat.ended_at = std::max(s.started_at, end_ts);
    stat.duration_seconds = duration;
    stat.pages_read = s.pages_read;
    stat.words_translated = s.words_translated;

    auto saved = stats_repo_.record_session(std::move(stat));
    if (!saved) {
        return saved;
    }

    active_.reset();
    return saved;
}

bool StatsTracker::has_active_session() const noexcept {
    return active_.has_value();
}

std::optional<ActiveSession> StatsTracker::active_session() const noexcept {
    return active_;
}

Result<DetailedStatsReport> StatsTracker::get_report(std::optional<std::int64_t> since_unix,
                                                     std::int64_t now_unix) {
    auto sessions_res = stats_repo_.list_sessions(std::nullopt, 100000);
    if (!sessions_res) {
        return Result<DetailedStatsReport>::err(sessions_res.error());
    }

    DetailedStatsReport report;
    std::set<std::int64_t> active_day_set;

    for (const auto& s : sessions_res.value()) {
        if (since_unix.has_value() && s.started_at < *since_unix) {
            continue;
        }
        report.overall.total_sessions += 1;
        report.overall.total_duration_seconds += s.duration_seconds;
        report.overall.total_pages_read += s.pages_read;
        report.overall.total_words_translated += s.words_translated;

        auto& bucket = report.by_media_type[s.media_type];
        bucket.total_sessions += 1;
        bucket.total_duration_seconds += s.duration_seconds;
        bucket.total_pages_read += s.pages_read;
        bucket.total_words_translated += s.words_translated;

        active_day_set.insert(unix_day(s.started_at));
    }

    report.active_days = static_cast<int>(active_day_set.size());

    if (!active_day_set.empty()) {
        const std::int64_t ref_ts = (now_unix > 0) ? now_unix : current_unix_timestamp();
        const std::int64_t today = unix_day(ref_ts);
        std::int64_t cursor = today;

        // If user hasn't read today yet, allow streak anchored on yesterday.
        if (active_day_set.find(cursor) == active_day_set.end() &&
            active_day_set.find(cursor - 1) != active_day_set.end()) {
            cursor -= 1;
        }

        int streak = 0;
        while (active_day_set.find(cursor) != active_day_set.end()) {
            ++streak;
            --cursor;
        }
        report.current_streak_days = streak;
    }

    return Result<DetailedStatsReport>::ok(std::move(report));
}

}  // namespace wakaru::services
