#pragma once

#include "wakaru/audio/audiobook_reader.hpp"
#include "wakaru/core/result.hpp"
#include "wakaru/db/repositories.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace wakaru::audio {

struct AudiobookPlaybackState {
    std::int64_t item_id = 0;
    double position_seconds = 0.0;
    double duration_seconds = 0.0;
    double playback_speed = 1.0;  // 0.5x - 3.0x per SPEC.md
    std::size_t current_chapter_index = 0;
    std::optional<double> sleep_timer_remaining_seconds;
    bool loaded = false;
};

class IAudiobookTracker {
public:
    virtual ~IAudiobookTracker() = default;

    [[nodiscard]] virtual Result<AudiobookPlaybackState> load_book(
        std::int64_t item_id,
        const AudiobookMetadata& metadata) = 0;

    [[nodiscard]] virtual Result<AudiobookPlaybackState> seek(double seconds) = 0;
    [[nodiscard]] virtual Result<AudiobookPlaybackState> skip_forward(
        double delta_seconds = 15.0) = 0;
    [[nodiscard]] virtual Result<AudiobookPlaybackState> skip_backward(
        double delta_seconds = 15.0) = 0;
    [[nodiscard]] virtual Result<AudiobookPlaybackState> jump_to_chapter(
        std::size_t chapter_index) = 0;

    [[nodiscard]] virtual Result<double> set_speed(double speed) = 0;
    virtual void set_sleep_timer(std::optional<double> seconds) = 0;

    // Advances playback by real_elapsed_seconds (scaled by playback_speed).
    // Returns true if the sleep timer expired during this tick.
    [[nodiscard]] virtual Result<bool> advance_playback(double real_elapsed_seconds) = 0;

    [[nodiscard]] virtual Result<void> save_progress() = 0;
    [[nodiscard]] virtual AudiobookPlaybackState state() const noexcept = 0;
};

class AudiobookTracker final : public IAudiobookTracker {
public:
    explicit AudiobookTracker(db::IProgressRepository& progress_repo) noexcept;

    [[nodiscard]] Result<AudiobookPlaybackState> load_book(
        std::int64_t item_id,
        const AudiobookMetadata& metadata) override;

    [[nodiscard]] Result<AudiobookPlaybackState> seek(double seconds) override;
    [[nodiscard]] Result<AudiobookPlaybackState> skip_forward(
        double delta_seconds = 15.0) override;
    [[nodiscard]] Result<AudiobookPlaybackState> skip_backward(
        double delta_seconds = 15.0) override;
    [[nodiscard]] Result<AudiobookPlaybackState> jump_to_chapter(
        std::size_t chapter_index) override;

    [[nodiscard]] Result<double> set_speed(double speed) override;
    void set_sleep_timer(std::optional<double> seconds) override;
    [[nodiscard]] Result<bool> advance_playback(double real_elapsed_seconds) override;
    [[nodiscard]] Result<void> save_progress() override;
    [[nodiscard]] AudiobookPlaybackState state() const noexcept override;

private:
    void sync_current_chapter() noexcept;

    db::IProgressRepository& progress_repo_;
    AudiobookMetadata metadata_;
    AudiobookPlaybackState state_;
};

}  // namespace wakaru::audio
