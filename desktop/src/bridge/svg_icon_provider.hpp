#pragma once

#include <QQuickImageProvider>

namespace wakaru::desktop {

// Renders bundled vector SVG icons dynamically tinted to any Theme color token.
// Request ID format: "<icon_name>/<hex_without_hash>" or "<icon_name>/orig".
class SvgIconProvider final : public QQuickImageProvider {
public:
    SvgIconProvider();

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;
};

}  // namespace wakaru::desktop
