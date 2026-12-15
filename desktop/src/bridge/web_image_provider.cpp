#include "bridge/web_image_provider.hpp"

#include "wakaru/media/image_decoder.hpp"
#include "wakaru/source/web_image_extractor.hpp"

#include <QByteArray>
#include <QUrl>

namespace wakaru::desktop {

namespace {

QImage decode_bytes_to_qimage(const std::vector<std::uint8_t>& bytes) {
    if (bytes.empty()) return {};

    QImage img;
    if (img.loadFromData(bytes.data(), static_cast<int>(bytes.size())) && !img.isNull()) {
        return img;
    }

    // Native C++20 fallback for WebP, AVIF, PNG, JPEG even when Qt imageformat plugins are absent!
    media::NativeImageDecoder decoder;
    auto decoded = decoder.decode(bytes);
    if (decoded.is_ok() && !decoded.value().empty()) {
        const auto& rgba = decoded.value();
        QImage native_img(rgba.rgba_pixels.data(), static_cast<int>(rgba.width),
                          static_cast<int>(rgba.height), static_cast<int>(rgba.stride),
                          QImage::Format_RGBA8888);
        return native_img.copy();
    }
    return {};
}

QString decode_b64url(const QString& encoded) {
    if (encoded.isEmpty()) return {};
    return QString::fromUtf8(
        QByteArray::fromBase64(encoded.toUtf8(), QByteArray::Base64UrlEncoding));
}

}  // namespace

WebImageProvider::WebImageProvider(std::shared_ptr<net::IHttpClient> http_client)
    : QQuickImageProvider(QQuickImageProvider::Image,
                          QQmlImageProviderBase::ForceAsynchronousImageLoading),
      http_client_(std::move(http_client)) {}

QImage WebImageProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    QString url;
    QString referer;

    // Preferred Base64URL format: "<b64url>.<b64ref>" (immune to QUrl path/query mangling!)
    if (const int dot = id.indexOf('.'); dot >= 0) {
        url = decode_b64url(id.left(dot));
        referer = decode_b64url(id.mid(dot + 1));
    } else if (const int sep = id.indexOf('|'); sep >= 0) {
        url = QUrl::fromPercentEncoding(id.left(sep).toUtf8());
        referer = QUrl::fromPercentEncoding(id.mid(sep + 1).toUtf8());
    } else {
        const QString b64_try = decode_b64url(id);
        url = (b64_try.startsWith(QStringLiteral("http://")) ||
               b64_try.startsWith(QStringLiteral("https://")))
                  ? b64_try
                  : QUrl::fromPercentEncoding(id.toUtf8());
    }

    const std::string key = url.toStdString();

    {
        QMutexLocker lk(&cache_mutex_);
        if (const auto it = cache_.find(key); it != cache_.end()) {
            const QImage& cached = it->second;
            if (size != nullptr) *size = cached.size();
            return requestedSize.isValid()
                       ? cached.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                       : cached;
        }
    }

    QImage img;
    if (http_client_ && !url.isEmpty()) {
        source::WebImageExtractor extractor(*http_client_);
        auto bytes = extractor.download_image(key, referer.toStdString());
        if (bytes.is_ok() && !bytes.value().empty()) {
            img = decode_bytes_to_qimage(bytes.value());
        }
    }

    if (img.isNull()) {
        img = QImage(requestedSize.isValid() ? requestedSize : QSize(16, 16),
                     QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
    } else {
        QMutexLocker lk(&cache_mutex_);
        if (cache_.size() >= 128) {
            cache_.clear();
        }
        cache_[key] = img;
    }

    if (size != nullptr) {
        *size = img.size();
    }
    return requestedSize.isValid()
               ? img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation)
               : img;
}

}  // namespace wakaru::desktop
