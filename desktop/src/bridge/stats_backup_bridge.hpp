#pragma once

#include "wakaru/services/backup_service.hpp"
#include "wakaru/services/stats_tracker.hpp"

#include <QObject>
#include <QString>
#include <QVariantList>

namespace wakaru::desktop {

class StatsBackupBridge final : public QObject {
    Q_OBJECT

    Q_PROPERTY(qint64 totalSessions READ totalSessions NOTIFY statsChanged)
    Q_PROPERTY(qint64 totalDurationMinutes READ totalDurationMinutes NOTIFY statsChanged)
    Q_PROPERTY(qint64 totalPagesRead READ totalPagesRead NOTIFY statsChanged)
    Q_PROPERTY(qint64 totalWordsTranslated READ totalWordsTranslated NOTIFY statsChanged)
    Q_PROPERTY(int activeDays READ activeDays NOTIFY statsChanged)
    Q_PROPERTY(int currentStreakDays READ currentStreakDays NOTIFY statsChanged)
    Q_PROPERTY(QVariantList breakdown READ breakdown NOTIFY statsChanged)
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY lastStatusChanged)

public:
    StatsBackupBridge(services::IStatsTracker& stats_tracker,
                      services::IBackupService& backup_service,
                      QObject* parent = nullptr);

    [[nodiscard]] qint64 totalSessions() const noexcept { return total_sessions_; }
    [[nodiscard]] qint64 totalDurationMinutes() const noexcept { return total_duration_minutes_; }
    [[nodiscard]] qint64 totalPagesRead() const noexcept { return total_pages_read_; }
    [[nodiscard]] qint64 totalWordsTranslated() const noexcept { return total_words_translated_; }
    [[nodiscard]] int activeDays() const noexcept { return active_days_; }
    [[nodiscard]] int currentStreakDays() const noexcept { return current_streak_days_; }
    [[nodiscard]] QVariantList breakdown() const { return breakdown_; }
    [[nodiscard]] QString lastStatus() const { return last_status_; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool exportBackup(const QString& destination_path);
    Q_INVOKABLE bool verifyBackup(const QString& backup_path);
    Q_INVOKABLE bool importBackup(const QString& backup_path);

signals:
    void statsChanged();
    void lastStatusChanged();
    void databaseRestored();

private:
    void setLastStatus(const QString& status);

    services::IStatsTracker& stats_tracker_;
    services::IBackupService& backup_service_;

    qint64 total_sessions_ = 0;
    qint64 total_duration_minutes_ = 0;
    qint64 total_pages_read_ = 0;
    qint64 total_words_translated_ = 0;
    int active_days_ = 0;
    int current_streak_days_ = 0;
    QVariantList breakdown_;
    QString last_status_;
};

}  // namespace wakaru::desktop
