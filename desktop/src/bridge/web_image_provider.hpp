#pragma once

#include "wakaru/net/http_client.hpp"

#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

#include <memory>
#include <unordered_map>

namespace wakaru::desktop {

// Serves Web tab image thumbnails via the injected CORS-free IHttpClient (with Referer),
// avoiding hotlink blocks in production and DNS calls in offline unit tests.
class WebImageProvider final : public QQuickImageProvider {
public:
    explicit WebImageProvider(std::shared_ptr<net::IHttpClient> http_client);

    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    std::shared_ptr<net::IHttpClient> http_client_;
    QMutex cache_mutex_;
    std::unordered_map<std::string, QImage> cache_;
};

}  // namespace wakaru::desktop
