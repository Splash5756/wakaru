#pragma once

#include "wakaru/core/result.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wakaru::net {

enum class HttpMethod {
    Get,
    Post,
    Put,
    Delete,
    Head,
};

struct HttpRequest {
    HttpMethod method = HttpMethod::Get;
    std::string url;
    std::map<std::string, std::string> headers;
    std::vector<std::uint8_t> body;
    std::string user_agent =
        "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) "
        "Chrome/131.0.0.0 Safari/537.36";
    long timeout_ms = 30000;
    long connect_timeout_ms = 12000;
    bool follow_redirects = true;
    int max_redirects = 5;
    int max_retries = 2;
    bool prefer_http1 = false;

    void set_body_text(std::string_view text) {
        body.assign(reinterpret_cast<const std::uint8_t*>(text.data()),
                    reinterpret_cast<const std::uint8_t*>(text.data()) + text.size());
    }

    void set_json_body(std::string_view json_text) {
        headers["Content-Type"] = "application/json";
        set_body_text(json_text);
    }
};

struct HttpResponse {
    int status_code = 0;
    std::map<std::string, std::string> headers;  // Normalized lowercase header names
    std::vector<std::uint8_t> body;
    std::string effective_url;

    [[nodiscard]] bool is_success() const noexcept {
        return status_code >= 200 && status_code < 300;
    }

    [[nodiscard]] std::string body_string() const {
        return std::string(reinterpret_cast<const char*>(body.data()), body.size());
    }

    [[nodiscard]] std::optional<std::string> header_value(std::string_view key) const;
};

class IHttpClient {
public:
    virtual ~IHttpClient() = default;

    [[nodiscard]] virtual Result<HttpResponse> send(const HttpRequest& request) const = 0;

    [[nodiscard]] Result<HttpResponse> get(
        std::string url,
        std::map<std::string, std::string> headers = {},
        long timeout_ms = 30000) const;

    [[nodiscard]] Result<HttpResponse> post_json(
        std::string url,
        std::string_view json_body,
        std::map<std::string, std::string> headers = {},
        long timeout_ms = 30000) const;
};

class CurlHttpClient final : public IHttpClient {
public:
    CurlHttpClient();
    ~CurlHttpClient() override = default;

    // Configures an explicit CA bundle PEM file (e.g. bundled Mozilla root CAs extracted
    // to app data dir on Android/Windows/Linux) for 100% reliable cross-platform TLS.
    static void set_ca_bundle_path(std::string path);
    [[nodiscard]] static std::string ca_bundle_path();

    [[nodiscard]] Result<HttpResponse> send(const HttpRequest& request) const override;
};

}  // namespace wakaru::net
