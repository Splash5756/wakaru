#include "wakaru/net/http_client.hpp"

#include "wakaru/core/natural_sort.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>

namespace wakaru::net {

namespace {

std::once_flag g_curl_init_flag;

void ensure_curl_initialized() {
    std::call_once(g_curl_init_flag, []() { curl_global_init(CURL_GLOBAL_DEFAULT); });
}

struct CurlEasyDeleter {
    void operator()(CURL* handle) const noexcept {
        if (handle != nullptr) {
            curl_easy_cleanup(handle);
        }
    }
};

struct CurlSlistDeleter {
    void operator()(curl_slist* list) const noexcept {
        if (list != nullptr) {
            curl_slist_free_all(list);
        }
    }
};

std::string trim_header_value(std::string_view v) {
    std::size_t start = 0;
    while (start < v.size() &&
           (v[start] == ' ' || v[start] == '\t' || v[start] == '\r' || v[start] == '\n')) {
        ++start;
    }
    std::size_t end = v.size();
    while (end > start &&
           (v[end - 1] == ' ' || v[end - 1] == '\t' || v[end - 1] == '\r' || v[end - 1] == '\n')) {
        --end;
    }
    return std::string(v.substr(start, end - start));
}

std::size_t write_body_callback(char* ptr, std::size_t size, std::size_t nmemb, void* userdata) {
    const std::size_t total = size * nmemb;
    auto* out = static_cast<std::vector<std::uint8_t>*>(userdata);
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(ptr);
    out->insert(out->end(), bytes, bytes + total);
    return total;
}

std::size_t write_header_callback(char* buffer,
                                  std::size_t size,
                                  std::size_t nitems,
                                  void* userdata) {
    const std::size_t total = size * nitems;
    auto* headers = static_cast<std::map<std::string, std::string>*>(userdata);
    const std::string_view line(buffer, total);
    const std::size_t colon = line.find(':');
    if (colon != std::string_view::npos) {
        const std::string key = to_lower_ascii(trim_header_value(line.substr(0, colon)));
        const std::string val = trim_header_value(line.substr(colon + 1));
        if (!key.empty()) {
            (*headers)[key] = val;
        }
    }
    return total;
}

bool is_retryable_curl_code(CURLcode rc) noexcept {
    switch (rc) {
        case CURLE_RECV_ERROR:
        case CURLE_SEND_ERROR:
        case CURLE_GOT_NOTHING:
        case CURLE_OPERATION_TIMEDOUT:
        case CURLE_COULDNT_CONNECT:
        case CURLE_SSL_CONNECT_ERROR:
#ifdef CURLE_HTTP2
        case CURLE_HTTP2:
#endif
#ifdef CURLE_HTTP2_STREAM
        case CURLE_HTTP2_STREAM:
#endif
            return true;
        default:
            return false;
    }
}

bool is_retryable_http_status(int status) noexcept {
    return status == 429 || status == 502 || status == 503 || status == 504;
}

bool has_header_case_insensitive(const std::map<std::string, std::string>& headers,
                                 std::string_view target_lower) {
    for (const auto& [k, _] : headers) {
        if (to_lower_ascii(k) == target_lower) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::optional<std::string> HttpResponse::header_value(std::string_view key) const {
    const std::string lower = to_lower_ascii(key);
    const auto it = headers.find(lower);
    if (it == headers.end()) {
        return std::nullopt;
    }
    return it->second;
}

Result<HttpResponse> IHttpClient::get(std::string url,
                                      std::map<std::string, std::string> headers,
                                      long timeout_ms) const {
    HttpRequest req;
    req.method = HttpMethod::Get;
    req.url = std::move(url);
    req.headers = std::move(headers);
    req.timeout_ms = timeout_ms;
    return send(req);
}

Result<HttpResponse> IHttpClient::post_json(std::string url,
                                            std::string_view json_body,
                                            std::map<std::string, std::string> headers,
                                            long timeout_ms) const {
    HttpRequest req;
    req.method = HttpMethod::Post;
    req.url = std::move(url);
    req.headers = std::move(headers);
    req.timeout_ms = timeout_ms;
    req.set_json_body(json_body);
    return send(req);
}

CurlHttpClient::CurlHttpClient() {
    ensure_curl_initialized();
}

Result<HttpResponse> CurlHttpClient::send(const HttpRequest& request) const {
    if (request.url.empty()) {
        return Result<HttpResponse>::err(ErrorCode::InvalidArgument, "HTTP request URL is empty");
    }

    ensure_curl_initialized();
    const int attempts = std::max(1, request.max_retries + 1);
    std::string last_error;

    for (int attempt = 0; attempt < attempts; ++attempt) {
        std::unique_ptr<CURL, CurlEasyDeleter> curl(curl_easy_init());
        if (!curl) {
            return Result<HttpResponse>::err(ErrorCode::InternalError,
                                             "Failed to initialize libcurl easy handle");
        }

        HttpResponse response;
        char err_buf[CURL_ERROR_SIZE]{};

        // Use HTTP/1.1 when explicitly preferred or on any retry fallback to prevent
        // HTTP/2 GOAWAY/RST_STREAM disconnects (e.g. Jikan/MAL/Cloudflare edge nodes).
        const bool force_http1 = request.prefer_http1 || (attempt > 0);
        curl_easy_setopt(curl.get(), CURLOPT_HTTP_VERSION,
                         force_http1 ? CURL_HTTP_VERSION_1_1 : CURL_HTTP_VERSION_2TLS);
        if (attempt > 0) {
            curl_easy_setopt(curl.get(), CURLOPT_FRESH_CONNECT, 1L);
            curl_easy_setopt(curl.get(), CURLOPT_FORBID_REUSE, 1L);
        }

        curl_easy_setopt(curl.get(), CURLOPT_URL, request.url.c_str());
        curl_easy_setopt(curl.get(), CURLOPT_ERRORBUFFER, err_buf);
        curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_TCP_KEEPALIVE, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT_MS, request.timeout_ms);
        curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT_MS, request.connect_timeout_ms);
        curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, request.follow_redirects ? 1L : 0L);
        curl_easy_setopt(curl.get(), CURLOPT_MAXREDIRS, static_cast<long>(request.max_redirects));
        curl_easy_setopt(curl.get(), CURLOPT_ACCEPT_ENCODING, "");

        if (!request.user_agent.empty()) {
            curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, request.user_agent.c_str());
        }

        switch (request.method) {
            case HttpMethod::Get:
                curl_easy_setopt(curl.get(), CURLOPT_HTTPGET, 1L);
                break;
            case HttpMethod::Post:
                curl_easy_setopt(curl.get(), CURLOPT_POST, 1L);
                break;
            case HttpMethod::Put:
                curl_easy_setopt(curl.get(), CURLOPT_CUSTOMREQUEST, "PUT");
                break;
            case HttpMethod::Delete:
                curl_easy_setopt(curl.get(), CURLOPT_CUSTOMREQUEST, "DELETE");
                break;
            case HttpMethod::Head:
                curl_easy_setopt(curl.get(), CURLOPT_NOBODY, 1L);
                break;
        }

        if (!request.body.empty() || request.method == HttpMethod::Post ||
            request.method == HttpMethod::Put) {
            curl_easy_setopt(
                curl.get(), CURLOPT_POSTFIELDS,
                request.body.empty() ? "" : reinterpret_cast<const char*>(request.body.data()));
            curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE_LARGE,
                             static_cast<curl_off_t>(request.body.size()));
        }

        std::unique_ptr<curl_slist, CurlSlistDeleter> header_list;
        for (const auto& [k, v] : request.headers) {
            const std::string line = k + ": " + v;
            header_list.reset(curl_slist_append(header_list.release(), line.c_str()));
        }
        if (!has_header_case_insensitive(request.headers, "accept-language")) {
            header_list.reset(
                curl_slist_append(header_list.release(), "Accept-Language: en-US,en;q=0.9,tr;q=0.8"));
        }
        if (force_http1 && !has_header_case_insensitive(request.headers, "connection")) {
            header_list.reset(curl_slist_append(header_list.release(), "Connection: close"));
        }
        if (header_list) {
            curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, header_list.get());
        }

        curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, write_body_callback);
        curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response.body);
        curl_easy_setopt(curl.get(), CURLOPT_HEADERFUNCTION, write_header_callback);
        curl_easy_setopt(curl.get(), CURLOPT_HEADERDATA, &response.headers);

        const CURLcode rc = curl_easy_perform(curl.get());
        if (rc != CURLE_OK) {
            last_error = (err_buf[0] != '\0') ? std::string(err_buf) : curl_easy_strerror(rc);
            if (attempt + 1 < attempts && is_retryable_curl_code(rc)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(200 * (attempt + 1)));
                continue;
            }
            return Result<HttpResponse>::err(ErrorCode::IoError,
                                             "HTTP request failed: " + last_error);
        }

        long status = 0;
        curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
        response.status_code = static_cast<int>(status);

        char* eff_url = nullptr;
        curl_easy_getinfo(curl.get(), CURLINFO_EFFECTIVE_URL, &eff_url);
        if (eff_url != nullptr) {
            response.effective_url = eff_url;
        }

        if (attempt + 1 < attempts && is_retryable_http_status(response.status_code)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(300 * (attempt + 1)));
            continue;
        }

        return Result<HttpResponse>::ok(std::move(response));
    }

    return Result<HttpResponse>::err(ErrorCode::IoError, "HTTP request failed: " + last_error);
}

}  // namespace wakaru::net
