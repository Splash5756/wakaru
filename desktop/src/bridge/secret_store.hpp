#pragma once

#include <QHash>
#include <QMutex>
#include <QString>

namespace wakaru::desktop {

// Local-first encrypted credential vault (AES-256-GCM + PBKDF2-HMAC-SHA256 + 0600 permissions).
// Binds the derived encryption key to local machine identity (/etc/machine-id + UID) + random salt,
// ensuring API keys and OAuth tokens are never written to disk in plaintext.
class SecretStore final {
public:
    explicit SecretStore(QString vault_path);

    [[nodiscard]] QString get(const QString& key) const;
    bool set(const QString& key, const QString& value);
    bool remove(const QString& key);
    [[nodiscard]] bool has(const QString& key) const;
    [[nodiscard]] QString vaultPath() const { return vault_path_; }

private:
    bool loadLocked();
    bool saveLocked() const;
    [[nodiscard]] QByteArray deriveKey(const QByteArray& salt) const;

    QString vault_path_;
    mutable QMutex mutex_;
    QHash<QString, QString> secrets_;
};

}  // namespace wakaru::desktop
