#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace wakaru::desktop {

class I18nManager final : public QObject {
    Q_OBJECT

    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(QString customLanguageFile READ customLanguageFile NOTIFY languageChanged)
    Q_PROPERTY(QStringList availableLanguages READ availableLanguages CONSTANT)
    Q_PROPERTY(int revision READ revision NOTIFY languageChanged)

public:
    explicit I18nManager(QString external_dir = {}, QObject* parent = nullptr);

    [[nodiscard]] QString language() const { return language_; }
    [[nodiscard]] QString customLanguageFile() const { return custom_language_file_; }
    [[nodiscard]] QStringList availableLanguages() const {
        return {QStringLiteral("en"), QStringLiteral("tr"), QStringLiteral("other")};
    }
    [[nodiscard]] int revision() const noexcept { return revision_; }

    Q_INVOKABLE void setLanguage(const QString& lang);
    Q_INVOKABLE QString translate(const QString& key) const;
    Q_INVOKABLE bool loadExternalTranslation(const QString& lang, const QString& file_path);
    Q_INVOKABLE bool importCustomLanguageFile(const QUrl& file_url);

signals:
    void languageChanged();

private:
    bool loadJsonMap(const QString& path, QHash<QString, QString>& target) const;
    void reloadActiveLanguage();

    QString external_dir_;
    QString language_ = QStringLiteral("en");
    QString custom_language_file_;
    int revision_ = 0;
    QHash<QString, QString> fallback_en_;
    QHash<QString, QString> active_;
};

}  // namespace wakaru::desktop
