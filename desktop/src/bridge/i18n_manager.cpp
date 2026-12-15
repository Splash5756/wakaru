#include "bridge/i18n_manager.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

static void ensure_wakaru_resources_for_i18n() {
    Q_INIT_RESOURCE(resources);
}

namespace wakaru::desktop {

I18nManager::I18nManager(QString external_dir, QObject* parent)
    : QObject(parent), external_dir_(std::move(external_dir)) {
    ensure_wakaru_resources_for_i18n();
    (void)loadJsonMap(QStringLiteral(":/wakaru/i18n/en.json"), fallback_en_);
    if (!external_dir_.isEmpty()) {
        const QString ext_en = external_dir_ + QStringLiteral("/en.json");
        if (QFileInfo::exists(ext_en)) {
            (void)loadJsonMap(ext_en, fallback_en_);
        }
    }
    reloadActiveLanguage();
}

bool I18nManager::loadJsonMap(const QString& path, QHash<QString, QString>& target) const {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const QJsonObject obj = doc.object();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it.value().isString()) {
            target.insert(it.key(), it.value().toString());
        }
    }
    return true;
}

void I18nManager::reloadActiveLanguage() {
    active_.clear();
    if (language_ == QStringLiteral("other")) {
        if (!custom_language_file_.isEmpty() && QFileInfo::exists(custom_language_file_)) {
            (void)loadJsonMap(custom_language_file_, active_);
        } else if (!external_dir_.isEmpty()) {
            const QString saved = external_dir_ + QStringLiteral("/other.json");
            if (QFileInfo::exists(saved)) {
                custom_language_file_ = saved;
                (void)loadJsonMap(saved, active_);
            }
        }
        return;
    }

    const QString res_path = QStringLiteral(":/wakaru/i18n/%1.json").arg(language_);
    (void)loadJsonMap(res_path, active_);

    if (!external_dir_.isEmpty()) {
        const QString ext_path = QStringLiteral("%1/%2.json").arg(external_dir_, language_);
        if (QFileInfo::exists(ext_path)) {
            (void)loadJsonMap(ext_path, active_);
        }
    }
}

void I18nManager::setLanguage(const QString& lang) {
    const QString normalized = lang.trimmed().toLower();
    if (normalized.isEmpty() || language_ == normalized) {
        return;
    }
    language_ = normalized;
    reloadActiveLanguage();
    ++revision_;
    emit languageChanged();
}

QString I18nManager::translate(const QString& key) const {
    if (const auto it = active_.constFind(key); it != active_.constEnd()) {
        return it.value();
    }
    if (const auto it = fallback_en_.constFind(key); it != fallback_en_.constEnd()) {
        return it.value();
    }
    return key;
}

bool I18nManager::loadExternalTranslation(const QString& lang, const QString& file_path) {
    QHash<QString, QString> loaded;
    if (!loadJsonMap(file_path, loaded)) {
        return false;
    }
    language_ = lang.trimmed().toLower();
    custom_language_file_ = QFileInfo(file_path).fileName();
    active_ = std::move(loaded);
    ++revision_;
    emit languageChanged();
    return true;
}

bool I18nManager::importCustomLanguageFile(const QUrl& file_url) {
    const QString local_path = file_url.isLocalFile() ? file_url.toLocalFile() : file_url.toString();
    if (local_path.trimmed().isEmpty()) {
        return false;
    }

    QHash<QString, QString> loaded;
    if (!loadJsonMap(local_path, loaded)) {
        return false;
    }

    if (!external_dir_.isEmpty()) {
        QDir().mkpath(external_dir_);
        const QString dest = external_dir_ + QStringLiteral("/other.json");
        QFile::remove(dest);
        (void)QFile::copy(local_path, dest);
    }

    language_ = QStringLiteral("other");
    custom_language_file_ = QFileInfo(local_path).fileName();
    active_ = std::move(loaded);
    ++revision_;
    emit languageChanged();
    return true;
}

}  // namespace wakaru::desktop
