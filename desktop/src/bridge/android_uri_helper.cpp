#include "bridge/android_uri_helper.hpp"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUrl>

#include <array>
#include <set>

namespace wakaru::desktop {

namespace {

QString sanitize_filename(QString name) {
    name = name.trimmed();
    // Strip any colon-prefixed Android document ID segments (e.g. "primary:Download/ch1.cbz")
    const int last_slash = name.lastIndexOf(QLatin1Char('/'));
    if (last_slash >= 0) name = name.mid(last_slash + 1);
    const int last_backslash = name.lastIndexOf(QLatin1Char('\\'));
    if (last_backslash >= 0) name = name.mid(last_backslash + 1);
    const int last_colon = name.lastIndexOf(QLatin1Char(':'));
    if (last_colon >= 0) name = name.mid(last_colon + 1);

    QString out;
    out.reserve(name.size());
    for (QChar ch : name) {
        if (ch == QLatin1Char('/') || ch == QLatin1Char('\\') || ch == QLatin1Char(':') ||
            ch == QLatin1Char('*') || ch == QLatin1Char('?') || ch == QLatin1Char('"') ||
            ch == QLatin1Char('<') || ch == QLatin1Char('>') || ch == QLatin1Char('|') ||
            ch.unicode() < 32) {
            out.append(QLatin1Char('_'));
        } else {
            out.append(ch);
        }
    }
    out = out.trimmed();
    while (out.startsWith(QLatin1Char('.'))) out.remove(0, 1);
    return out;
}

QString sniff_extension_from_header(const QByteArray& head) {
    if (head.size() >= 4 && head.startsWith("PK\x03\x04")) {
        // ZIP container (CBZ/EPUB/DOCX — default to .cbz when name has no extension)
        return QStringLiteral(".cbz");
    }
    if (head.size() >= 5 && head.startsWith("%PDF-")) return QStringLiteral(".pdf");
    if (head.size() >= 8 &&
        static_cast<unsigned char>(head[0]) == 0x89 && head[1] == 'P' && head[2] == 'N' &&
        head[3] == 'G') {
        return QStringLiteral(".png");
    }
    if (head.size() >= 3 &&
        static_cast<unsigned char>(head[0]) == 0xFF &&
        static_cast<unsigned char>(head[1]) == 0xD8 &&
        static_cast<unsigned char>(head[2]) == 0xFF) {
        return QStringLiteral(".jpg");
    }
    if (head.size() >= 12 && head.mid(0, 4) == "RIFF" && head.mid(8, 4) == "WEBP") {
        return QStringLiteral(".webp");
    }
    if (head.size() >= 4 && head.startsWith("Rar!")) return QStringLiteral(".cbr");
    if (head.size() >= 6 &&
        static_cast<unsigned char>(head[0]) == 0x37 &&
        static_cast<unsigned char>(head[1]) == 0x7A &&
        static_cast<unsigned char>(head[2]) == 0xBC &&
        static_cast<unsigned char>(head[3]) == 0xAF) {
        return QStringLiteral(".cb7");
    }
    if (head.size() >= 4 && head.startsWith("fLaC")) return QStringLiteral(".flac");
    if (head.size() >= 4 && head.startsWith("OggS")) return QStringLiteral(".ogg");
    if (head.size() >= 3 && head.startsWith("ID3")) return QStringLiteral(".mp3");
    if (head.size() >= 2 &&
        static_cast<unsigned char>(head[0]) == 0xFF &&
        (static_cast<unsigned char>(head[1]) & 0xE0) == 0xE0) {
        return QStringLiteral(".mp3");
    }
    if (head.size() >= 12 && head.mid(4, 4) == "ftyp") return QStringLiteral(".m4b");
    if (head.size() >= 16 && head.startsWith("SQLite format 3")) return QStringLiteral(".db");
    return {};
}

bool is_importable_folder_extension(const QString& ext_lower) {
    static const std::set<QString> kSupported = {
        QStringLiteral("cbz"),  QStringLiteral("zip"),  QStringLiteral("cbr"),
        QStringLiteral("rar"),  QStringLiteral("cb7"),  QStringLiteral("7z"),
        QStringLiteral("cbt"),  QStringLiteral("tar"),  QStringLiteral("pdf"),
        QStringLiteral("epub"), QStringLiteral("docx"), QStringLiteral("txt"),
        QStringLiteral("md"),   QStringLiteral("mp3"),  QStringLiteral("m4b"),
        QStringLiteral("flac"), QStringLiteral("ogg"),  QStringLiteral("opus"),
        QStringLiteral("png"),  QStringLiteral("jpg"),  QStringLiteral("jpeg"),
        QStringLiteral("webp"), QStringLiteral("avif"), QStringLiteral("bmp"),
        QStringLiteral("gif"),
    };
    return kSupported.contains(ext_lower);
}

QString short_hash_hex(const QString& s) {
    const QByteArray digest =
        QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Sha256).toHex();
    return QString::fromLatin1(digest.left(10));
}

bool stream_copy_qfile(QFile& src, QFile& dst) {
    std::array<char, 256 * 1024> buf{};
    while (!src.atEnd()) {
        const qint64 n = src.read(buf.data(), static_cast<qint64>(buf.size()));
        if (n < 0) return false;
        if (n == 0) break;
        qint64 written_total = 0;
        while (written_total < n) {
            const qint64 w = dst.write(buf.data() + written_total, n - written_total);
            if (w <= 0) return false;
            written_total += w;
        }
    }
    return dst.flush();
}

int mirror_qdir_recursive(const QDir& src_dir,
                          const std::filesystem::path& dst_root,
                          int depth) {
    if (depth > 6) return 0;
    std::error_code ec;
    std::filesystem::create_directories(dst_root, ec);

    int copied = 0;
    const QFileInfoList entries =
        src_dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QFileInfo& fi : entries) {
        const QString safe_name = sanitize_filename(fi.fileName());
        if (safe_name.isEmpty()) continue;

        if (fi.isDir()) {
            copied += mirror_qdir_recursive(QDir(fi.filePath()),
                                            dst_root / safe_name.toStdString(),
                                            depth + 1);
            continue;
        }

        const QString ext = fi.suffix().toLower();
        if (!is_importable_folder_extension(ext)) continue;

        const std::filesystem::path dest_file = dst_root / safe_name.toStdString();
        const qint64 src_size = fi.size();
        if (src_size > 0 && std::filesystem::exists(dest_file, ec) &&
            static_cast<qint64>(std::filesystem::file_size(dest_file, ec)) == src_size) {
            ++copied;
            continue;
        }

        QFile in(fi.filePath());
        if (!in.open(QIODevice::ReadOnly)) continue;

        const std::filesystem::path tmp_file = dest_file.string() + ".tmp";
        QFile out(QString::fromStdString(tmp_file.string()));
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) continue;

        if (stream_copy_qfile(in, out)) {
            out.close();
            std::filesystem::rename(tmp_file, dest_file, ec);
            if (!ec) ++copied;
        } else {
            out.close();
            std::filesystem::remove(tmp_file, ec);
        }
    }
    return copied;
}

}  // namespace

QString normalizeDialogUrl(const QUrl& url) {
    if (url.isLocalFile()) {
        return url.toLocalFile();
    }
    return url.toString();
}

QString materializeReadableFile(const QString& path_or_uri,
                                const std::filesystem::path& imports_dir,
                                const QString& subdir) {
    QString raw = path_or_uri.trimmed();
    if (raw.isEmpty()) return {};

    if (raw.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        const QString local = QUrl(raw).toLocalFile();
        if (!local.isEmpty()) raw = local;
    }

    // Fast path: regular existing POSIX file or directory (Desktop / already-local Android path)
    std::error_code ec;
    const std::filesystem::path fs_path(raw.toStdString());
    if (!raw.startsWith(QStringLiteral("content://"), Qt::CaseInsensitive) &&
        !raw.startsWith(QStringLiteral(":/")) &&
        std::filesystem::exists(fs_path, ec)) {
        return raw;
    }

    // Android SAF content:// URI (or Qt virtual path): read through Qt's QFile engine and copy
    // into persistent app-private storage under imports_dir so C++20 core always gets a real path.
    QFile src(raw);
    if (!src.open(QIODevice::ReadOnly)) {
        return raw;
    }

    const QByteArray head = src.peek(32);

    QString name = sanitize_filename(QFileInfo(raw).fileName());
    if (name.isEmpty() || !name.contains(QLatin1Char('.'))) {
        const QString decoded = QUrl::fromPercentEncoding(raw.toUtf8());
        const QString fallback_name = sanitize_filename(decoded);
        if (!fallback_name.isEmpty() && fallback_name.contains(QLatin1Char('.'))) {
            name = fallback_name;
        }
    }
    if (name.isEmpty()) {
        name = QStringLiteral("imported_media");
    }
    if (!name.contains(QLatin1Char('.'))) {
        const QString sniffed = sniff_extension_from_header(head);
        if (!sniffed.isEmpty()) {
            name += sniffed;
        }
    }

    std::filesystem::path target_dir = imports_dir;
    if (!subdir.trimmed().isEmpty()) {
        target_dir /= sanitize_filename(subdir).toStdString();
    }
    std::filesystem::create_directories(target_dir, ec);

    const QString unique_name = short_hash_hex(raw) + QLatin1Char('_') + name;
    const std::filesystem::path dest_path = target_dir / unique_name.toStdString();
    const std::filesystem::path tmp_path = dest_path.string() + ".tmp";

    QFile dst(QString::fromStdString(tmp_path.string()));
    if (!dst.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return raw;
    }

    const bool ok = stream_copy_qfile(src, dst);
    dst.close();
    src.close();
    if (!ok) {
        std::filesystem::remove(tmp_path, ec);
        return raw;
    }

    std::filesystem::rename(tmp_path, dest_path, ec);
    if (ec) {
        std::filesystem::remove(tmp_path, ec);
        return raw;
    }
    return QString::fromStdString(dest_path.string());
}

QString materializeReadableFolder(const QString& folder_or_uri,
                                  const std::filesystem::path& imports_dir) {
    QString raw = folder_or_uri.trimmed();
    if (raw.isEmpty()) return {};

    if (raw.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        const QString local = QUrl(raw).toLocalFile();
        if (!local.isEmpty()) raw = local;
    }

    std::error_code ec;
    const std::filesystem::path fs_path(raw.toStdString());
    if (!raw.startsWith(QStringLiteral("content://"), Qt::CaseInsensitive) &&
        std::filesystem::is_directory(fs_path, ec)) {
        return raw;
    }

    QDir src_dir(raw);
    if (!src_dir.exists()) {
        return raw;
    }

    const std::filesystem::path dest_dir =
        imports_dir / "folders" / short_hash_hex(raw).toStdString();
    const int copied = mirror_qdir_recursive(src_dir, dest_dir, 0);
    if (copied > 0 || std::filesystem::is_directory(dest_dir, ec)) {
        return QString::fromStdString(dest_dir.string());
    }
    return raw;
}

bool copyLocalFileToTarget(const std::filesystem::path& local_src,
                           const QString& dest_path_or_uri) {
    QString raw = dest_path_or_uri.trimmed();
    if (raw.isEmpty()) return false;

    if (raw.startsWith(QStringLiteral("file://"), Qt::CaseInsensitive)) {
        const QString local = QUrl(raw).toLocalFile();
        if (!local.isEmpty()) raw = local;
    }

    QFile src(QString::fromStdString(local_src.string()));
    if (!src.open(QIODevice::ReadOnly)) {
        return false;
    }

    if (!raw.startsWith(QStringLiteral("content://"), Qt::CaseInsensitive)) {
        const QFileInfo fi(raw);
        QDir().mkpath(fi.absolutePath());
    }

    QFile dst(raw);
    if (!dst.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }

    const bool ok = stream_copy_qfile(src, dst);
    dst.close();
    src.close();
    return ok;
}

}  // namespace wakaru::desktop
