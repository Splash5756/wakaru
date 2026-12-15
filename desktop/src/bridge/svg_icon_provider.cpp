#include "bridge/svg_icon_provider.hpp"

#include <QFile>
#include <QPainter>
#include <QSvgRenderer>

static void ensure_wakaru_resources_for_icons() {
    Q_INIT_RESOURCE(resources);
}

namespace wakaru::desktop {

SvgIconProvider::SvgIconProvider() : QQuickImageProvider(QQuickImageProvider::Image) {
    ensure_wakaru_resources_for_icons();
}

QImage SvgIconProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    const QStringList parts = id.split('/');
    const QString icon_name = parts.isEmpty() ? QString() : parts[0];
    const QString color_token = (parts.size() >= 2) ? parts[1] : QStringLiteral("orig");

    QFile file(QStringLiteral(":/wakaru/icons/%1.svg").arg(icon_name));
    if (!file.open(QIODevice::ReadOnly)) {
        const QSize fallback_sz = requestedSize.isValid() ? requestedSize : QSize(24, 24);
        if (size != nullptr) *size = fallback_sz;
        QImage blank(fallback_sz, QImage::Format_ARGB32_Premultiplied);
        blank.fill(Qt::transparent);
        return blank;
    }

    QByteArray svg_data = file.readAll();
    if (color_token != QStringLiteral("orig") && !color_token.isEmpty()) {
        QString hex = color_token;
        if (!hex.startsWith('#')) {
            hex.prepend('#');
        }
        svg_data.replace("currentColor", hex.toUtf8());
    }

    QSvgRenderer renderer(svg_data);
    const QSize target_size =
        (requestedSize.width() > 0 && requestedSize.height() > 0) ? requestedSize : QSize(32, 32);
    if (size != nullptr) {
        *size = target_size;
    }

    QImage img(target_size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter painter(&img);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    renderer.render(&painter, QRectF(0, 0, target_size.width(), target_size.height()));
    return img;
}

}  // namespace wakaru::desktop
