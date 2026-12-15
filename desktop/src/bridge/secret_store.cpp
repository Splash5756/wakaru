#include "bridge/secret_store.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSysInfo>

#include <openssl/evp.h>
#include <openssl/rand.h>

#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <array>
#include <cstring>

namespace wakaru::desktop {

namespace {

constexpr char kVaultMagic[4] = {'W', 'K', 'S', '1'};
constexpr int kSaltLen = 32;
constexpr int kIvLen = 12;
constexpr int kTagLen = 16;
constexpr int kKeyLen = 32;
constexpr int kPbkdf2Iterations = 200000;

QByteArray read_machine_identity() {
    QByteArray id;
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    for (const char* path : {"/etc/machine-id", "/var/lib/dbus/machine-id"}) {
        QFile f(QString::fromLatin1(path));
        if (f.open(QIODevice::ReadOnly)) {
            id = f.readAll().trimmed();
            if (!id.isEmpty()) break;
        }
    }
    if (id.isEmpty()) {
        id = QSysInfo::machineUniqueId();
    }
    if (id.isEmpty()) {
        id = QByteArrayLiteral("wakaru-local-host");
    }
    id.append(':');
    id.append(QByteArray::number(static_cast<qulonglong>(::getuid())));
#else
    id = QSysInfo::machineUniqueId();
    if (id.isEmpty()) {
        id = QSysInfo::machineHostName().toUtf8();
    }
    if (id.isEmpty()) {
        id = QByteArrayLiteral("wakaru-local-host");
    }
    const QByteArray user = qgetenv("USERNAME");
    if (!user.isEmpty()) {
        id.append(':');
        id.append(user);
    }
#endif
    id.append(":wakaru-vault-v1");
    return id;
}

}  // namespace

SecretStore::SecretStore(QString vault_path) : vault_path_(std::move(vault_path)) {
    QMutexLocker lk(&mutex_);
    (void)loadLocked();
}

QByteArray SecretStore::deriveKey(const QByteArray& salt) const {
    QByteArray passphrase = read_machine_identity();
    passphrase.append(':');
    passphrase.append(QFileInfo(vault_path_).fileName().toUtf8());

    QByteArray key(kKeyLen, '\0');
    PKCS5_PBKDF2_HMAC(passphrase.constData(), passphrase.size(),
                      reinterpret_cast<const unsigned char*>(salt.constData()), salt.size(),
                      kPbkdf2Iterations, EVP_sha256(), kKeyLen,
                      reinterpret_cast<unsigned char*>(key.data()));
    return key;
}

bool SecretStore::loadLocked() {
    secrets_.clear();
    if (vault_path_.isEmpty() || !QFileInfo::exists(vault_path_)) {
        return false;
    }

    QFile file(vault_path_);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray blob = file.readAll();
    const int header_len = 4 + kSaltLen + kIvLen + kTagLen;
    if (blob.size() < header_len || std::memcmp(blob.constData(), kVaultMagic, 4) != 0) {
        return false;
    }

    const QByteArray salt = blob.mid(4, kSaltLen);
    const QByteArray iv = blob.mid(4 + kSaltLen, kIvLen);
    const QByteArray tag = blob.mid(4 + kSaltLen + kIvLen, kTagLen);
    const QByteArray ciphertext = blob.mid(header_len);
    const QByteArray key = deriveKey(salt);

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;

    QByteArray plaintext(ciphertext.size() + 16, '\0');
    int len = 0;
    int total_len = 0;
    bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
              EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kIvLen, nullptr) == 1 &&
              EVP_DecryptInit_ex(ctx, nullptr, nullptr,
                                 reinterpret_cast<const unsigned char*>(key.constData()),
                                 reinterpret_cast<const unsigned char*>(iv.constData())) == 1 &&
              EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char*>(plaintext.data()), &len,
                                reinterpret_cast<const unsigned char*>(ciphertext.constData()),
                                ciphertext.size()) == 1;
    if (ok) {
        total_len = len;
        ok = EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, kTagLen,
                                 const_cast<char*>(tag.constData())) == 1 &&
             EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(plaintext.data()) + len,
                                 &len) == 1;
        total_len += len;
    }
    EVP_CIPHER_CTX_free(ctx);

    if (!ok) {
        return false;
    }
    plaintext.resize(total_len);

    const QJsonDocument doc = QJsonDocument::fromJson(plaintext);
    if (!doc.isObject()) return false;
    const QJsonObject obj = doc.object();
    for (auto it = obj.begin(); it != obj.end(); ++it) {
        if (it.value().isString()) {
            secrets_.insert(it.key(), it.value().toString());
        }
    }
    return true;
}

bool SecretStore::saveLocked() const {
    if (vault_path_.isEmpty()) return false;

    QJsonObject obj;
    for (auto it = secrets_.constBegin(); it != secrets_.constEnd(); ++it) {
        obj.insert(it.key(), it.value());
    }
    const QByteArray plaintext = QJsonDocument(obj).toJson(QJsonDocument::Compact);

    QByteArray salt(kSaltLen, '\0');
    QByteArray iv(kIvLen, '\0');
    if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), kSaltLen) != 1 ||
        RAND_bytes(reinterpret_cast<unsigned char*>(iv.data()), kIvLen) != 1) {
        return false;
    }

    const QByteArray key = deriveKey(salt);
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;

    QByteArray ciphertext(plaintext.size() + 16, '\0');
    QByteArray tag(kTagLen, '\0');
    int len = 0;
    int total_len = 0;

    bool ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1 &&
              EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kIvLen, nullptr) == 1 &&
              EVP_EncryptInit_ex(ctx, nullptr, nullptr,
                                 reinterpret_cast<const unsigned char*>(key.constData()),
                                 reinterpret_cast<const unsigned char*>(iv.constData())) == 1 &&
              EVP_EncryptUpdate(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()), &len,
                                reinterpret_cast<const unsigned char*>(plaintext.constData()),
                                plaintext.size()) == 1;
    if (ok) {
        total_len = len;
        ok = EVP_EncryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(ciphertext.data()) + len,
                                 &len) == 1 &&
             EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, kTagLen, tag.data()) == 1;
        total_len += len;
    }
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) return false;
    ciphertext.resize(total_len);

    QDir().mkpath(QFileInfo(vault_path_).absolutePath());
    const QString tmp_path = vault_path_ + QStringLiteral(".tmp");
    QFile file(tmp_path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    file.write(kVaultMagic, 4);
    file.write(salt);
    file.write(iv);
    file.write(tag);
    file.write(ciphertext);
    file.flush();
    file.close();

    // Enforce owner-only permissions before atomic rename (POSIX 0600 / Windows owner-only)
#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
    (void)::chmod(tmp_path.toLocal8Bit().constData(), S_IRUSR | S_IWUSR);
#else
    QFile::setPermissions(tmp_path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    QFile::remove(vault_path_);
    if (!QFile::rename(tmp_path, vault_path_)) {
        QFile::remove(tmp_path);
        return false;
    }
#if defined(Q_OS_UNIX) && !defined(Q_OS_ANDROID)
    (void)::chmod(vault_path_.toLocal8Bit().constData(), S_IRUSR | S_IWUSR);
#else
    QFile::setPermissions(vault_path_, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
    return true;
}

QString SecretStore::get(const QString& key) const {
    QMutexLocker lk(&mutex_);
    return secrets_.value(key);
}

bool SecretStore::set(const QString& key, const QString& value) {
    QMutexLocker lk(&mutex_);
    if (value.isEmpty()) {
        secrets_.remove(key);
    } else {
        secrets_.insert(key, value);
    }
    return saveLocked();
}

bool SecretStore::remove(const QString& key) {
    QMutexLocker lk(&mutex_);
    secrets_.remove(key);
    return saveLocked();
}

bool SecretStore::has(const QString& key) const {
    QMutexLocker lk(&mutex_);
    return secrets_.contains(key) && !secrets_.value(key).isEmpty();
}

}  // namespace wakaru::desktop
