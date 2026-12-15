#include "bridge/chapter_page_provider.hpp"

#include "wakaru/media/image_decoder.hpp"

namespace wakaru::desktop {

ChapterPageProvider::ChapterPageProvider(db::ILibraryRepository& library_repo,
                                         archive::IArchiveFactory& archive_factory)
    : QQuickImageProvider(QQuickImageProvider::Image,
                          QQmlImageProviderBase::ForceAsynchronousImageLoading),
      library_repo_(library_repo),
      archive_factory_(archive_factory) {}

QImage ChapterPageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    const QStringList parts = id.split('/');
    QImage img;

    if (parts.size() >= 2) {
        bool ok_id = false;
        bool ok_idx = false;
        const qint64 item_id = parts[0].toLongLong(&ok_id);
        const int page_idx = parts[1].toInt(&ok_idx);
        if (ok_id && ok_idx && page_idx >= 0) {
            if (auto found = library_repo_.find_by_id(item_id);
                found.is_ok() && found.value().has_value()) {
                if (auto arch = archive_factory_.open(found.value()->source_path); arch.is_ok()) {
                    if (auto entries_res = arch.value()->list_image_entries(); entries_res.is_ok()) {
                        const auto& entries = entries_res.value();
                        if (static_cast<std::size_t>(page_idx) < entries.size()) {
                            if (auto bytes = arch.value()->read_entry(
                                    entries[static_cast<std::size_t>(page_idx)].path);
                                bytes.is_ok() && !bytes.value().empty()) {
                                if (!img.loadFromData(bytes.value().data(),
                                                      static_cast<int>(bytes.value().size())) ||
                                    img.isNull()) {
                                    media::NativeImageDecoder decoder;
                                    if (auto dec = decoder.decode(bytes.value());
                                        dec.is_ok() && !dec.value().empty()) {
                                        const auto& rgba = dec.value();
                                        QImage tmp(rgba.rgba_pixels.data(),
                                                   static_cast<int>(rgba.width),
                                                   static_cast<int>(rgba.height),
                                                   static_cast<int>(rgba.stride),
                                                   QImage::Format_RGBA8888);
                                        img = tmp.copy();
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    if (img.isNull()) {
        img = QImage(requestedSize.isValid() ? requestedSize : QSize(24, 24),
                     QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
    }

    if (size != nullptr) {
        *size = img.size();
    }
    return requestedSize.isValid()
               ? img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation)
               : img;
}

}  // namespace wakaru::desktop
