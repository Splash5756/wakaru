#include "bridge/audiobook_player_bridge.hpp"

#include <QAudioDevice>
#include <QFileInfo>
#include <QMediaDevices>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace wakaru::desktop {

AudiobookPlayerBridge::AudiobookPlayerBridge(db::ILibraryRepository& library_repo,
                                             db::IProgressRepository& progress_repo,
                                             services::IStatsTracker& stats_tracker,
                                             QObject* parent)
    : QObject(parent),
      library_repo_(library_repo),
      progress_repo_(progress_repo),
      stats_tracker_(stats_tracker),
      tracker_(progress_repo_) {
    tick_timer_.setInterval(1000);
    QObject::connect(&tick_timer_, &QTimer::timeout, this, &AudiobookPlayerBridge::onTickTimer);
}

AudiobookPlayerBridge::~AudiobookPlayerBridge() {
    stopAndUnload();
}

void AudiobookPlayerBridge::setLastError(const QString& err) {
    if (last_error_ != err) {
        last_error_ = err;
        emit lastErrorChanged();
    }
}

void AudiobookPlayerBridge::ensureMediaPlayer() {
    if (player_) return;

    const QAudioDevice default_out = QMediaDevices::defaultAudioOutput();
    audio_backend_available_ = !default_out.isNull();
    if (!audio_backend_available_) {
        return;
    }

    audio_output_ = std::make_unique<QAudioOutput>(default_out, this);
    audio_output_->setVolume(static_cast<float>(volume_));

    player_ = std::make_unique<QMediaPlayer>(this);
    player_->setAudioOutput(audio_output_.get());

    QObject::connect(player_.get(), &QMediaPlayer::positionChanged, this, [this](qint64 pos_ms) {
        if (!is_loaded_) return;
        const double sec = static_cast<double>(pos_ms) / 1000.0;
        (void)tracker_.seek(sec);
        syncStateFromTracker();
    });

    QObject::connect(player_.get(), &QMediaPlayer::durationChanged, this, [this](qint64 dur_ms) {
        if (dur_ms > 0 && duration_seconds_ <= 0.1) {
            duration_seconds_ = static_cast<double>(dur_ms) / 1000.0;
            emit trackChanged();
        }
    });

    QObject::connect(player_.get(), &QMediaPlayer::playbackStateChanged, this,
                     [this](QMediaPlayer::PlaybackState st) {
                         const bool now_playing = (st == QMediaPlayer::PlayingState);
                         if (is_playing_ != now_playing) {
                             is_playing_ = now_playing;
                             if (is_playing_) {
                                 tick_timer_.start();
                             } else {
                                 tick_timer_.stop();
                                 persistNow();
                             }
                             emit playbackChanged();
                         }
                     });

    QObject::connect(player_.get(), &QMediaPlayer::errorOccurred, this,
                     [this](QMediaPlayer::Error, const QString& err_str) {
                         if (!err_str.isEmpty()) {
                             setLastError(err_str);
                         }
                     });
}

QString AudiobookPlayerBridge::currentChapterTitle() const {
    if (current_chapter_index_ >= 0 && current_chapter_index_ < chapters_.size()) {
        return chapters_[current_chapter_index_].toMap().value(QStringLiteral("title")).toString();
    }
    return {};
}

bool AudiobookPlayerBridge::openItem(qint64 item_id, bool auto_play) {
    setLastError({});

    auto found = library_repo_.find_by_id(item_id);
    if (!found || !found.value().has_value()) {
        setLastError(QStringLiteral("Audiobook not found in library"));
        return false;
    }
    const LibraryItem& item = *found.value();
    const std::string path =
        !item.managed_path.empty() && std::filesystem::exists(item.managed_path)
            ? item.managed_path
            : item.source_path;

    auto meta_res = reader_.read_metadata(path);
    audio::AudiobookMetadata meta;
    if (meta_res.is_ok()) {
        meta = std::move(meta_res.value());
    } else {
        setLastError(QString::fromStdString(meta_res.error().message));
        return false;
    }

    if (is_loaded_ && item_id_ != item.id) {
        persistNow();
        if (stats_session_owned_ && stats_tracker_.has_active_session()) {
            (void)stats_tracker_.end_session();
            stats_session_owned_ = false;
        }
    }

    auto loaded = tracker_.load_book(item.id, meta);
    if (!loaded) {
        setLastError(QString::fromStdString(loaded.error().message));
        return false;
    }

    is_loaded_ = true;
    is_open_ = true;
    item_id_ = item.id;
    series_key_ = QString::fromStdString(item.series_key);
    title_ = !item.title.empty() ? QString::fromStdString(item.title)
                                 : QString::fromStdString(meta.title);
    author_ = QString::fromStdString(meta.author);
    narrator_ = QString::fromStdString(meta.narrator);
    codec_ = QString::fromStdString(meta.codec).toUpper();
    cover_url_ = !item.cover_path.empty() && QFileInfo::exists(QString::fromStdString(item.cover_path))
                     ? QUrl::fromLocalFile(QString::fromStdString(item.cover_path)).toString()
                     : QString{};
    duration_seconds_ = meta.duration_seconds;

    chapters_.clear();
    for (const auto& ch : meta.chapters) {
        QVariantMap row;
        row[QStringLiteral("index")] = static_cast<int>(ch.index);
        row[QStringLiteral("title")] = QString::fromStdString(ch.title);
        row[QStringLiteral("startSeconds")] = ch.start_seconds;
        row[QStringLiteral("endSeconds")] = ch.end_seconds;
        chapters_.append(row);
    }

    syncStateFromTracker();

    if (!stats_tracker_.has_active_session()) {
        (void)stats_tracker_.start_session(item.id, MediaType::Audiobook);
        stats_session_owned_ = true;
    }

    ensureMediaPlayer();
    if (player_) {
        player_->setSource(QUrl::fromLocalFile(QString::fromStdString(path)));
        player_->setPlaybackRate(playback_rate_);
        if (position_seconds_ > 0.1) {
            player_->setPosition(static_cast<qint64>(std::llround(position_seconds_ * 1000.0)));
        }
    }

    emit trackChanged();
    emit viewStateChanged();
    emit positionChanged();
    emit sleepTimerChanged();

    if (auto_play) {
        play();
    } else {
        pause();
    }
    return true;
}

void AudiobookPlayerBridge::openView() {
    if (!is_loaded_) return;
    if (!is_open_) {
        is_open_ = true;
        emit viewStateChanged();
    }
}

void AudiobookPlayerBridge::closeView(bool pause_if_not_concurrent) {
    if (pause_if_not_concurrent) {
        pause();
    }
    if (is_open_) {
        is_open_ = false;
        emit viewStateChanged();
    }
}

void AudiobookPlayerBridge::stopAndUnload() {
    tick_timer_.stop();
    if (player_) {
        player_->stop();
    }
    if (is_loaded_) {
        persistNow();
    }
    if (stats_session_owned_ && stats_tracker_.has_active_session()) {
        (void)stats_tracker_.end_session();
        stats_session_owned_ = false;
    }

    const bool was_open = is_open_;
    const bool was_loaded = is_loaded_;
    is_open_ = false;
    is_loaded_ = false;
    is_playing_ = false;
    item_id_ = 0;
    series_key_.clear();
    title_.clear();
    author_.clear();
    narrator_.clear();
    codec_.clear();
    cover_url_.clear();
    position_seconds_ = 0.0;
    duration_seconds_ = 0.0;
    chapters_.clear();
    current_chapter_index_ = 0;
    sleep_timer_remaining_seconds_ = 0;
    tracker_.set_sleep_timer(std::nullopt);

    if (was_open) emit viewStateChanged();
    if (was_loaded) {
        emit trackChanged();
        emit playbackChanged();
        emit positionChanged();
        emit sleepTimerChanged();
    }
}

void AudiobookPlayerBridge::play() {
    if (!is_loaded_) return;
    if (player_) {
        player_->play();
    }
    if (!is_playing_) {
        is_playing_ = true;
        tick_timer_.start();
        emit playbackChanged();
    }
}

void AudiobookPlayerBridge::pause() {
    if (player_) {
        player_->pause();
    }
    tick_timer_.stop();
    if (is_playing_) {
        is_playing_ = false;
        emit playbackChanged();
    }
    if (is_loaded_) {
        persistNow();
    }
}

void AudiobookPlayerBridge::togglePlayPause() {
    if (is_playing_) {
        pause();
    } else {
        play();
    }
}

void AudiobookPlayerBridge::seekSeconds(double seconds) {
    if (!is_loaded_) return;
    auto res = tracker_.seek(seconds);
    if (!res) return;
    syncStateFromTracker();
    if (player_) {
        player_->setPosition(static_cast<qint64>(std::llround(position_seconds_ * 1000.0)));
    }
    persistNow();
}

void AudiobookPlayerBridge::skipForward(double delta_seconds) {
    if (!is_loaded_) return;
    auto res = tracker_.skip_forward(delta_seconds);
    if (!res) return;
    syncStateFromTracker();
    if (player_) {
        player_->setPosition(static_cast<qint64>(std::llround(position_seconds_ * 1000.0)));
    }
    persistNow();
}

void AudiobookPlayerBridge::skipBackward(double delta_seconds) {
    if (!is_loaded_) return;
    auto res = tracker_.skip_backward(delta_seconds);
    if (!res) return;
    syncStateFromTracker();
    if (player_) {
        player_->setPosition(static_cast<qint64>(std::llround(position_seconds_ * 1000.0)));
    }
    persistNow();
}

void AudiobookPlayerBridge::setPlaybackRate(double rate) {
    const double clamped = std::clamp(rate, 0.5, 3.0);
    if (std::abs(playback_rate_ - clamped) < 0.005) return;
    if (auto res = tracker_.set_speed(clamped); !res) {
        return;
    }
    playback_rate_ = clamped;
    if (player_) {
        player_->setPlaybackRate(playback_rate_);
    }
    emit playbackChanged();
}

void AudiobookPlayerBridge::setVolume(double vol) {
    const double clamped = std::clamp(vol, 0.0, 1.0);
    if (std::abs(volume_ - clamped) < 0.005) return;
    volume_ = clamped;
    if (audio_output_) {
        audio_output_->setVolume(static_cast<float>(volume_));
    }
    emit playbackChanged();
}

void AudiobookPlayerBridge::jumpToChapter(int chapter_index) {
    if (!is_loaded_ || chapter_index < 0 || chapter_index >= chapters_.size()) return;
    auto res = tracker_.jump_to_chapter(static_cast<std::size_t>(chapter_index));
    if (!res) return;
    syncStateFromTracker();
    if (player_) {
        player_->setPosition(static_cast<qint64>(std::llround(position_seconds_ * 1000.0)));
    }
    persistNow();
}

void AudiobookPlayerBridge::setSleepTimerMinutes(int minutes) {
    if (minutes <= 0) {
        cancelSleepTimer();
        return;
    }
    const int secs = std::clamp(minutes, 1, 240) * 60;
    tracker_.set_sleep_timer(static_cast<double>(secs));
    sleep_timer_remaining_seconds_ = secs;
    emit sleepTimerChanged();
}

void AudiobookPlayerBridge::cancelSleepTimer() {
    tracker_.set_sleep_timer(std::nullopt);
    if (sleep_timer_remaining_seconds_ != 0) {
        sleep_timer_remaining_seconds_ = 0;
        emit sleepTimerChanged();
    }
}

QString AudiobookPlayerBridge::formatTime(double seconds) const {
    const int total = std::max(0, static_cast<int>(std::floor(seconds)));
    const int hrs = total / 3600;
    const int mins = (total % 3600) / 60;
    const int secs = total % 60;
    if (hrs > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hrs)
            .arg(mins, 2, 10, QLatin1Char('0'))
            .arg(secs, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(mins, 2, 10, QLatin1Char('0'))
        .arg(secs, 2, 10, QLatin1Char('0'));
}

void AudiobookPlayerBridge::syncStateFromTracker() {
    const auto st = tracker_.state();
    const bool pos_changed = std::abs(position_seconds_ - st.position_seconds) > 0.05 ||
                             current_chapter_index_ != static_cast<int>(st.current_chapter_index);
    position_seconds_ = st.position_seconds;
    if (st.duration_seconds > 0.0) {
        duration_seconds_ = st.duration_seconds;
    }
    current_chapter_index_ = static_cast<int>(st.current_chapter_index);
    if (pos_changed) {
        emit positionChanged();
    }
}

void AudiobookPlayerBridge::persistNow() {
    if (!is_loaded_) return;
    (void)tracker_.save_progress();
    emit progressUpdated();
}

void AudiobookPlayerBridge::onTickTimer() {
    if (!is_loaded_ || !is_playing_) return;

    // When QMediaPlayer isn't driving position (e.g., headless/no audio output), advance tracker smoothly.
    if (!player_ || player_->playbackState() != QMediaPlayer::PlayingState) {
        auto expired = tracker_.advance_playback(1.0);
        syncStateFromTracker();
        if (expired.is_ok() && expired.value()) {
            sleep_timer_remaining_seconds_ = 0;
            emit sleepTimerChanged();
            pause();
            return;
        }
        if (duration_seconds_ > 0.0 && position_seconds_ >= duration_seconds_) {
            pause();
            return;
        }
    }

    if (sleep_timer_remaining_seconds_ > 0) {
        --sleep_timer_remaining_seconds_;
        emit sleepTimerChanged();
        if (sleep_timer_remaining_seconds_ <= 0) {
            tracker_.set_sleep_timer(std::nullopt);
            pause();
            return;
        }
    }

    ++ticks_since_save_;
    if (ticks_since_save_ >= 5) {
        ticks_since_save_ = 0;
        persistNow();
    }
}

}  // namespace wakaru::desktop
