#pragma once

#include <QString>
#include <QUrl>

#include <filesystem>

namespace wakaru::desktop {

// Converts file:// URLs to local paths, passes existing POSIX paths straight through,
// and materializes Android SAF content:// URIs (or Qt VFS paths) into persistent local
// storage under `imports_dir` so C++20 core engines (libarchive, SQLite, CoverExtractor,
// DocumentFactory, Qt Multimedia) can always open them reliably.
[[nodiscard]] QString materializeReadableFile(const QString& path_or_uri,
                                              const std::filesystem::path& imports_dir,
                                              const QString& subdir = {});

// Passes existing local directories straight through, and mirrors Android SAF content://
// tree URIs into a local directory under `imports_dir/folders/...` via Qt's QDir SAF bridge.
[[nodiscard]] QString materializeReadableFolder(const QString& folder_or_uri,
                                                const std::filesystem::path& imports_dir);

// Copies a local file to either a local path or an Android SAF content:// SaveFile URI.
[[nodiscard]] bool copyLocalFileToTarget(const std::filesystem::path& local_src,
                                         const QString& dest_path_or_uri);

// Normalizes a QUrl from QML FileDialog/FolderDialog (keeps content:// intact for SAF).
[[nodiscard]] QString normalizeDialogUrl(const QUrl& url);

}  // namespace wakaru::desktop
