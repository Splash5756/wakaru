#include "wakaru/audio/audiobook_tracker.hpp"

#include <algorithm>
#include <cmath>

namespace wakaru::audio {

namespace {

constexpr double kMinPlaybackSpeed = 0.5;
constexpr double kMaxPlaybackSpeed = 3.0;

}  // namespace

AudiobookTracker::AudiobookTracker(db::IProgressRepository& progress_repo) noexcept
    : progress_repo_(progress_repo) {}

Result<AudiobookPlaybackState> AudiobookTracker::load_book(std::int64_t item_id,
                                                           const AudiobookMetadata& metadata) {
    if (item_id <= 0) {
        return Result<AudiobookPlaybackState>::err(ErrorCode::InvalidArgument,
                                                   "item_id must be positive");
    }

    metadata_ = metadata;
    state_ = AudiobookPlaybackState{};
    state_.item_id = item_id;
    state_.duration_seconds = std::max(0.0, metadata.duration_seconds);
    state_.playback_speed = 1.0;
    state_.loaded = true;

    auto saved = progress_repo_.find_by_item_id(item_id);
    if (!saved) {
        return Result<AudiobookPlaybackState>::err(saved.error());
    }
    if (saved.value().has_value()) {
        state_.position_seconds =
            std::clamp(saved.value()->position_seconds, 0.0, state_.duration_seconds);
    }

    sync_current_chapter();
    return Result<AudiobookPlaybackState>::ok(state_);
}

Result<AudiobookPlaybackState> AudiobookTracker::seek(double seconds) {
    if (!state_.loaded) {
        return Result<AudiobookPlaybackState>::err(ErrorCode::InvalidArgument,
                                                   "No audiobook is currently loaded");
    }
    state_.position_seconds = std::clamp(seconds, 0.0, state_.duration_seconds);
    sync_current_chapter();
    return Result<AudiobookPlaybackState>::ok(state_);
}

Result<AudiobookPlaybackState> AudiobookTracker::skip_forward(double delta_seconds) {
    if (delta_seconds < 0.0) {
        return Result<AudiobookPlaybackState>::err(ErrorCode::InvalidArgument,
                                                   "delta_seconds must be non-negative");
    }
    return seek(state_.position_seconds + delta_seconds);
}

Result<AudiobookPlaybackState> AudiobookTracker::skip_backward(double delta_seconds) {
    if (delta_seconds < 0.0) {
        return Result<AudiobookPlaybackState>::err(ErrorCode::InvalidArgument,
                                                   "delta_seconds must be non-negative");
    }
    return seek(state_.position_seconds - delta_seconds);
}

Result<AudiobookPlaybackState> AudiobookTracker::jump_to_chapter(std::size_t chapter_index) {
    if (!state_.loaded) {
        return Result<AudiobookPlaybackState>::err(ErrorCode::InvalidArgument,
                                                   "No audiobook is currently loaded");
    }
    if (chapter_index >= metadata_.chapters.size()) {
        return Result<AudiobookPlaybackState>::err(ErrorCode::NotFound,
                                                   "Chapter index out of range");
    }
    return seek(metadata_.chapters[chapter_index].start_seconds);
}

Result<double> AudiobookTracker::set_speed(double speed) {
    if (!std::isfinite(speed) || speed < kMinPlaybackSpeed || speed > kMaxPlaybackSpeed) {
        return Result<double>::err(ErrorCode::InvalidArgument,
                                   "Playback speed must be between 0.5x and 3.0x");
    }
    state_.playback_speed = speed;
    return Result<double>::ok(state_.playback_speed);
}

void AudiobookTracker::set_sleep_timer(std::optional<double> seconds) {
    if (seconds.has_value() && *seconds > 0.0) {
        state_.sleep_timer_remaining_seconds = *seconds;
    } else {
        state_.sleep_timer_remaining_seconds = std::nullopt;
    }
}

Result<bool> AudiobookTracker::advance_playback(double real_elapsed_seconds) {
    if (!state_.loaded) {
        return Result<bool>::err(ErrorCode::InvalidArgument, "No audiobook is currently loaded");
    }
    if (real_elapsed_seconds < 0.0) {
        return Result<bool>::err(ErrorCode::InvalidArgument,
                                 "real_elapsed_seconds must be non-negative");
    }

    double effective_real = real_elapsed_seconds;
    bool sleep_expired = false;

    if (state_.sleep_timer_remaining_seconds.has_value()) {
        const double remaining = *state_.sleep_timer_remaining_seconds;
        if (real_elapsed_seconds >= remaining) {
            effective_real = remaining;
            state_.sleep_timer_remaining_seconds = std::nullopt;
            sleep_expired = true;
        } else {
            state_.sleep_timer_remaining_seconds = remaining - real_elapsed_seconds;
        }
    }

    state_.position_seconds = std::clamp(
        state_.position_seconds + effective_real * state_.playback_speed, 0.0,
        state_.duration_seconds);
    sync_current_chapter();

    return Result<bool>::ok(sleep_expired);
}

Result<void> AudiobookTracker::save_progress() {
    if (!state_.loaded) {
        return Result<void>::err(ErrorCode::InvalidArgument, "No audiobook is currently loaded");
    }

    ReadingProgress prog;
    prog.item_id = state_.item_id;
    prog.chapter_index = static_cast<std::int32_t>(state_.current_chapter_index);
    prog.page_index = 0;
    prog.position_seconds = state_.position_seconds;
    prog.total_pages = static_cast<std::int32_t>(metadata_.chapters.size());
    prog.total_seconds = state_.duration_seconds;
    prog.percent_complete = (state_.duration_seconds > 0.0)
                                ? std::clamp((state_.position_seconds / state_.duration_seconds) *
                                                 100.0,
                                             0.0, 100.0)
                                : 0.0;
    prog.last_read_at = current_unix_timestamp();

    return progress_repo_.save(prog);
}

AudiobookPlaybackState AudiobookTracker::state() const noexcept {
    return state_;
}

void AudiobookTracker::sync_current_chapter() noexcept {
    if (auto idx = metadata_.chapter_index_at(state_.position_seconds); idx.has_value()) {
        state_.current_chapter_index = *idx;
    } else {
        state_.current_chapter_index = 0;
    }
}

}  // namespace wakaru::audio
