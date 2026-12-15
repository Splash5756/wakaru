#pragma once

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/db/repositories.hpp"

#include <QQuickImageProvider>

namespace wakaru::desktop {

// Serves thumbnail images of individual pages inside local chapter archives/folders.
// URL format: image://chapterpage/<itemId>/<pageIndex>/<revision>
class ChapterPageProvider final : public QQuickImageProvider {
public:
    ChapterPageProvider(db::ILibraryRepository& library_repo,
                        archive::IArchiveFactory& archive_factory);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    db::ILibraryRepository& library_repo_;
    archive::IArchiveFactory& archive_factory_;
};

}  // namespace wakaru::desktop
