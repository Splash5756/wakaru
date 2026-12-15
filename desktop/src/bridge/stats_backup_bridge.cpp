#include "bridge/stats_backup_bridge.hpp"

#include "bridge/android_uri_helper.hpp"

#include <QDir>
#include <QVariantMap>

#include <filesystem>

namespace wakaru::desktop {

StatsBackupBridge::StatsBackupBridge(services::IStatsTracker& stats_tracker,
                                     services::IBackupService& backup_service,
                                     QObject* parent)
    : QObject(parent), stats_tracker_(stats_tracker), backup_service_(backup_service) {
    refresh();
}

void StatsBackupBridge::setLastStatus(const QString& status) {
    if (last_status_ != status) {
        last_status_ = status;
        emit lastStatusChanged();
    }
}

void StatsBackupBridge::refresh() {
    auto report_res = stats_tracker_.get_report();
    if (!report_res) {
        setLastStatus(QString::fromStdString(report_res.error().message));
        return;
    }

    const auto& r = report_res.value();
    total_sessions_ = r.overall.total_sessions;
    total_duration_minutes_ = r.overall.total_duration_seconds / 60;
    total_pages_read_ = r.overall.total_pages_read;
    total_words_translated_ = r.overall.total_words_translated;
    active_days_ = r.active_days;
    current_streak_days_ = r.current_streak_days;

    breakdown_.clear();
    for (const auto& [media_type, summary] : r.by_media_type) {
        QVariantMap row;
        const auto mt = to_string(media_type);
        row[QStringLiteral("mediaType")] =
            QString::fromUtf8(mt.data(), static_cast<qsizetype>(mt.size()));
        row[QStringLiteral("sessions")] = static_cast<qint64>(summary.total_sessions);
        row[QStringLiteral("minutes")] = static_cast<qint64>(summary.total_duration_seconds / 60);
        row[QStringLiteral("pages")] = static_cast<qint64>(summary.total_pages_read);
        row[QStringLiteral("words")] = static_cast<qint64>(summary.total_words_translated);
        breakdown_.append(row);
    }

    emit statsChanged();
}

bool StatsBackupBridge::exportBackup(const QString& destination_path) {
    const QString cleaned = destination_path.trimmed();
    if (cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("Backup path is empty"));
        return false;
    }
    const bool is_content_uri = cleaned.startsWith(QStringLiteral("content://"), Qt::CaseInsensitive);
    const std::filesystem::path target_local =
        is_content_uri
            ? (std::filesystem::path(QDir::tempPath().toStdString()) / "wakaru_backup_export.db")
            : std::filesystem::path(cleaned.toStdString());

    auto res = backup_service_.export_database(target_local);
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    if (is_content_uri) {
        const bool copied = copyLocalFileToTarget(target_local, cleaned);
        std::error_code ec;
        std::filesystem::remove(target_local, ec);
        if (!copied) {
            setLastStatus(QStringLiteral("Failed to write backup to selected destination"));
            return false;
        }
    }
    setLastStatus(QStringLiteral("Backup exported (%1 bytes, v%2)")
                      .arg(res.value().file_size_bytes)
                      .arg(res.value().schema_version));
    return true;
}

bool StatsBackupBridge::verifyBackup(const QString& backup_path) {
    const std::filesystem::path tmp_dir =
        std::filesystem::path(QDir::tempPath().toStdString()) / "wakaru_backup_import";
    const QString resolved = materializeReadableFile(backup_path.trimmed(), tmp_dir);
    auto res = backup_service_.verify_backup(resolved.toStdString());
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    setLastStatus(QStringLiteral("Backup valid (schema v%1)").arg(res.value().schema_version));
    return true;
}

bool StatsBackupBridge::importBackup(const QString& backup_path) {
    const QString cleaned = backup_path.trimmed();
    if (cleaned.isEmpty()) {
        setLastStatus(QStringLiteral("Backup path is empty"));
        return false;
    }
    const std::filesystem::path tmp_dir =
        std::filesystem::path(QDir::tempPath().toStdString()) / "wakaru_backup_import";
    const QString resolved = materializeReadableFile(cleaned, tmp_dir);
    auto res = backup_service_.import_database(resolved.toStdString());
    if (!res) {
        setLastStatus(QString::fromStdString(res.error().message));
        return false;
    }
    refresh();
    emit databaseRestored();
    setLastStatus(QStringLiteral("Database restored from backup"));
    return true;
}

}  // namespace wakaru::desktop
