#pragma once

#include "wakaru/core/result.hpp"
#include "wakaru/net/http_client.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace wakaru::source {

struct ExtractedWebImage {
    std::string url;
    std::string alt;
    int width_hint = 0;
    int height_hint = 0;
};

struct WebPageImages {
    std::string page_url;
    std::string page_title;
    std::vector<ExtractedWebImage> images;
};

class IWebImageExtractor {
public:
    virtual ~IWebImageExtractor() = default;

    [[nodiscard]] virtual Result<WebPageImages> extract_from_html(
        std::string_view base_url,
        std::string_view html) const = 0;

    [[nodiscard]] virtual Result<WebPageImages> fetch_page_images(
        std::string_view page_url,
        const std::map<std::string, std::string>& extra_headers = {}) const = 0;

    [[nodiscard]] virtual Result<std::vector<std::uint8_t>> download_image(
        std::string_view image_url,
        std::string_view referer_url = {}) const = 0;
};

class WebImageExtractor final : public IWebImageExtractor {
public:
    explicit WebImageExtractor(const net::IHttpClient& http_client) noexcept
        : http_client_(http_client) {}

    [[nodiscard]] Result<WebPageImages> extract_from_html(
        std::string_view base_url,
        std::string_view html) const override;

    [[nodiscard]] Result<WebPageImages> fetch_page_images(
        std::string_view page_url,
        const std::map<std::string, std::string>& extra_headers = {}) const override;

    [[nodiscard]] Result<std::vector<std::uint8_t>> download_image(
        std::string_view image_url,
        std::string_view referer_url = {}) const override;

private:
    const net::IHttpClient& http_client_;
};

}  // namespace wakaru::source
