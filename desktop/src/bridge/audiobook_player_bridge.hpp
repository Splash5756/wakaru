#pragma once

#include "wakaru/audio/audiobook_reader.hpp"
#include "wakaru/audio/audiobook_tracker.hpp"
#include "wakaru/db/repositories.hpp"
#include "wakaru/services/stats_tracker.hpp"

#include <QAudioOutput>
#include <QMediaPlayer>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

#include <memory>

namespace wakaru::desktop {

class AudiobookPlayerBridge final : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool isOpen READ isOpen NOTIFY viewStateChanged)
    Q_PROPERTY(bool isLoaded READ isLoaded NOTIFY trackChanged)
    Q_PROPERTY(qint64 itemId READ itemId NOTIFY trackChanged)
    Q_PROPERTY(QString seriesKey READ seriesKey NOTIFY trackChanged)
    Q_PROPERTY(QString title READ title NOTIFY trackChanged)
    Q_PROPERTY(QString author READ author NOTIFY trackChanged)
    Q_PROPERTY(QString narrator READ narrator NOTIFY trackChanged)
    Q_PROPERTY(QString codec READ codec NOTIFY trackChanged)
    Q_PROPERTY(QString coverUrl READ coverUrl NOTIFY trackChanged)

    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playbackChanged)
    Q_PROPERTY(double positionSeconds READ positionSeconds NOTIFY positionChanged)
    Q_PROPERTY(double durationSeconds READ durationSeconds NOTIFY trackChanged)
    Q_PROPERTY(double playbackRate READ playbackRate WRITE setPlaybackRate NOTIFY playbackChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY playbackChanged)

    Q_PROPERTY(QVariantList chapters READ chapters NOTIFY trackChanged)
    Q_PROPERTY(int currentChapterIndex READ currentChapterIndex NOTIFY positionChanged)
    Q_PROPERTY(QString currentChapterTitle READ currentChapterTitle NOTIFY positionChanged)

    Q_PROPERTY(int sleepTimerRemainingSeconds READ sleepTimerRemainingSeconds NOTIFY sleepTimerChanged)
    Q_PROPERTY(bool sleepTimerActive READ sleepTimerActive NOTIFY sleepTimerChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    AudiobookPlayerBridge(db::ILibraryRepository& library_repo,
                          db::IProgressRepository& progress_repo,
                          services::IStatsTracker& stats_tracker,
                          QObject* parent = nullptr);
    ~AudiobookPlayerBridge() override;

    [[nodiscard]] bool isOpen() const noexcept { return is_open_; }
    [[nodiscard]] bool isLoaded() const noexcept { return is_loaded_; }
    [[nodiscard]] qint64 itemId() const noexcept { return item_id_; }
    [[nodiscard]] QString seriesKey() const { return series_key_; }
    [[nodiscard]] QString title() const { return title_; }
    [[nodiscard]] QString author() const { return author_; }
    [[nodiscard]] QString narrator() const { return narrator_; }
    [[nodiscard]] QString codec() const { return codec_; }
    [[nodiscard]] QString coverUrl() const { return cover_url_; }

    [[nodiscard]] bool isPlaying() const noexcept { return is_playing_; }
    [[nodiscard]] double positionSeconds() const noexcept { return position_seconds_; }
    [[nodiscard]] double durationSeconds() const noexcept { return duration_seconds_; }
    [[nodiscard]] double playbackRate() const noexcept { return playback_rate_; }
    [[nodiscard]] double volume() const noexcept { return volume_; }

    [[nodiscard]] QVariantList chapters() const { return chapters_; }
    [[nodiscard]] int currentChapterIndex() const noexcept { return current_chapter_index_; }
    [[nodiscard]] QString currentChapterTitle() const;

    [[nodiscard]] int sleepTimerRemainingSeconds() const noexcept {
        return sleep_timer_remaining_seconds_;
    }
    [[nodiscard]] bool sleepTimerActive() const noexcept {
        return sleep_timer_remaining_seconds_ > 0;
    }
    [[nodiscard]] QString lastError() const { return last_error_; }

    void setPlaybackRate(double rate);
    void setVolume(double vol);

    Q_INVOKABLE bool openItem(qint64 item_id, bool auto_play = true);
    Q_INVOKABLE void openView();
    Q_INVOKABLE void closeView(bool pause_if_not_concurrent = true);
    Q_INVOKABLE void stopAndUnload();

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlayPause();
    Q_INVOKABLE void seekSeconds(double seconds);
    Q_INVOKABLE void skipForward(double delta_seconds = 15.0);
    Q_INVOKABLE void skipBackward(double delta_seconds = 15.0);
    Q_INVOKABLE void jumpToChapter(int chapter_index);
    Q_INVOKABLE void setSleepTimerMinutes(int minutes);
    Q_INVOKABLE void cancelSleepTimer();
    Q_INVOKABLE QString formatTime(double seconds) const;

signals:
    void viewStateChanged();
    void trackChanged();
    void playbackChanged();
    void positionChanged();
    void sleepTimerChanged();
    void progressUpdated();
    void lastErrorChanged();

private:
    void ensureMediaPlayer();
    void syncStateFromTracker();
    void persistNow();
    void setLastError(const QString& err);
    void onTickTimer();

    db::ILibraryRepository& library_repo_;
    db::IProgressRepository& progress_repo_;
    services::IStatsTracker& stats_tracker_;

    audio::FfmpegAudiobookReader reader_;
    audio::AudiobookTracker tracker_;

    std::unique_ptr<QMediaPlayer> player_;
    std::unique_ptr<QAudioOutput> audio_output_;
    bool audio_backend_available_ = false;
    QTimer tick_timer_;
    int ticks_since_save_ = 0;

    bool is_open_ = false;
    bool is_loaded_ = false;
    qint64 item_id_ = 0;
    QString series_key_;
    QString title_;
    QString author_;
    QString narrator_;
    QString codec_;
    QString cover_url_;

    bool is_playing_ = false;
    double position_seconds_ = 0.0;
    double duration_seconds_ = 0.0;
    double playback_rate_ = 1.0;
    double volume_ = 0.9;
    QVariantList chapters_;
    int current_chapter_index_ = 0;
    int sleep_timer_remaining_seconds_ = 0;
    bool stats_session_owned_ = false;
    QString last_error_;
};

}  // namespace wakaru::desktop
