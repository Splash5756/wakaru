#include "wakaru/net/http_client.hpp"

#include "wakaru/core/natural_sort.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace wakaru::net {

namespace {

std::once_flag g_curl_init_flag;
std::once_flag g_ca_bundle_flag;
std::mutex g_ca_path_mutex;
std::string g_explicit_ca_bundle_path;
std::string g_ca_bundle_pem;
std::string g_ca_path_dir;
bool g_curl_supports_http2 = false;
bool g_curl_supports_libz = false;

void append_pem_blocks_from_text(std::string_view text, std::string& out) {
    constexpr std::string_view kBegin = "-----BEGIN CERTIFICATE-----";
    constexpr std::string_view kEnd = "-----END CERTIFICATE-----";
    std::size_t pos = 0;
    while (pos < text.size()) {
        const std::size_t start = text.find(kBegin, pos);
        if (start == std::string_view::npos) break;
        const std::size_t end = text.find(kEnd, start + kBegin.size());
        if (end == std::string_view::npos) break;
        const std::size_t block_end = end + kEnd.size();
        out.append(text.data() + start, block_end - start);
        out.push_back('\n');
        pos = block_end;
    }
}

[[maybe_unused]] void collect_pem_certs_from_directory(const std::filesystem::path& dir,
                                                       std::string& out) {
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
        return;
    }
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (ec) break;
        std::error_code f_ec;
        if (!entry.is_regular_file(f_ec)) continue;
        std::ifstream in(entry.path(), std::ios::binary);
        if (!in) continue;
        std::ostringstream ss;
        ss << in.rdbuf();
        append_pem_blocks_from_text(ss.str(), out);
    }
}

void ensure_curl_initialized() {
    std::call_once(g_curl_init_flag, []() {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        if (const curl_version_info_data* info = curl_version_info(CURLVERSION_NOW)) {
            g_curl_supports_http2 = (info->features & CURL_VERSION_HTTP2) != 0;
            g_curl_supports_libz = (info->features & CURL_VERSION_LIBZ) != 0;
        }
    });
}

void ensure_ca_bundle_loaded() {
    std::call_once(g_ca_bundle_flag, []() {
#ifdef __ANDROID__
        // Android 14+ (Conscrypt APEX) and Android <= 13 system CA stores + optional user-added CAs.
        // Static vcpkg curl/OpenSSL on Android defaults to non-existent Linux /etc/ssl paths, so we
        // extract all PEM blocks once into memory and feed them via CURLOPT_CAINFO_BLOB!
        const std::vector<std::filesystem::path> ca_dirs = {
            "/apex/com.android.conscrypt/cacerts",
            "/system/etc/security/cacerts",
            "/data/misc/user/0/cacerts-added",
        };
        for (const auto& dir : ca_dirs) {
            std::error_code ec;
            if (g_ca_path_dir.empty() && std::filesystem::is_directory(dir, ec)) {
                g_ca_path_dir = dir.string();
            }
            collect_pem_certs_from_directory(dir, g_ca_bundle_pem);
        }
#endif
        if (g_ca_bundle_pem.empty()) {
            const char* env_bundle = std::getenv("WAKARU_CA_BUNDLE");
            if (env_bundle == nullptr || env_bundle[0] == '\0') {
                env_bundle = std::getenv("SSL_CERT_FILE");
            }
            if (env_bundle != nullptr && env_bundle[0] != '\0') {
                std::ifstream in(env_bundle, std::ios::binary);
                if (in) {
                    std::ostringstream ss;
                    ss << in.rdbuf();
                    append_pem_blocks_from_text(ss.str(), g_ca_bundle_pem);
                }
            }
        }
    });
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

void CurlHttpClient::set_ca_bundle_path(std::string path) {
    std::scoped_lock lock(g_ca_path_mutex);
    g_explicit_ca_bundle_path = std::move(path);
}

std::string CurlHttpClient::ca_bundle_path() {
    std::scoped_lock lock(g_ca_path_mutex);
    return g_explicit_ca_bundle_path;
}

Result<HttpResponse> CurlHttpClient::send(const HttpRequest& request) const {
    if (request.url.empty()) {
        return Result<HttpResponse>::err(ErrorCode::InvalidArgument, "HTTP request URL is empty");
    }

    ensure_curl_initialized();
    ensure_ca_bundle_loaded();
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

        // Use HTTP/1.1 when explicitly preferred, when libcurl lacks HTTP/2 (e.g. Android static build),
        // or on any retry fallback to prevent HTTP/2 GOAWAY/RST_STREAM disconnects.
        const bool force_http1 = !g_curl_supports_http2 || request.prefer_http1 || (attempt > 0);
        curl_easy_setopt(curl.get(), CURLOPT_HTTP_VERSION,
                         force_http1 ? CURL_HTTP_VERSION_1_1 : CURL_HTTP_VERSION_2TLS);
        if (attempt > 0) {
            curl_easy_setopt(curl.get(), CURLOPT_FRESH_CONNECT, 1L);
            curl_easy_setopt(curl.get(), CURLOPT_FORBID_REUSE, 1L);
        }

        // Configure TLS trust roots cleanly across Android, Windows, and Linux.
        // Priority 1: Explicit bundled Mozilla CA file (extracted to app data_dir).
        // Priority 2: Runtime-collected PEM bundle blob (Android system cacerts / env).
        // Priority 3: System CA directory / Windows Native CA store.
        curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYPEER, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_SSL_VERIFYHOST, 2L);
        const std::string configured_ca_file = ca_bundle_path();
        std::error_code ca_ec;
        if (!configured_ca_file.empty() && std::filesystem::is_regular_file(configured_ca_file, ca_ec)) {
            curl_easy_setopt(curl.get(), CURLOPT_CAINFO, configured_ca_file.c_str());
            curl_easy_setopt(curl.get(), CURLOPT_CAPATH, nullptr);
        } else if (!g_ca_bundle_pem.empty()) {
            curl_easy_setopt(curl.get(), CURLOPT_CAINFO, nullptr);
            curl_easy_setopt(curl.get(), CURLOPT_CAPATH, nullptr);
#ifdef CURLOPT_CAINFO_BLOB
            curl_blob ca_blob{};
            ca_blob.data = const_cast<char*>(g_ca_bundle_pem.data());
            ca_blob.len = g_ca_bundle_pem.size();
            ca_blob.flags = CURL_BLOB_NOCOPY;
            curl_easy_setopt(curl.get(), CURLOPT_CAINFO_BLOB, &ca_blob);
#endif
        } else if (!g_ca_path_dir.empty()) {
            curl_easy_setopt(curl.get(), CURLOPT_CAINFO, nullptr);
            curl_easy_setopt(curl.get(), CURLOPT_CAPATH, g_ca_path_dir.c_str());
        }
#if defined(_WIN32) && defined(CURLSSLOPT_NATIVE_CA)
        else {
            curl_easy_setopt(curl.get(), CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_NATIVE_CA));
        }
#endif

        curl_easy_setopt(curl.get(), CURLOPT_URL, request.url.c_str());
        curl_easy_setopt(curl.get(), CURLOPT_ERRORBUFFER, err_buf);
        curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_TCP_KEEPALIVE, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT_MS, request.timeout_ms);
        curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT_MS, request.connect_timeout_ms);
        curl_easy_setopt(curl.get(), CURLOPT_FOLLOWLOCATION, request.follow_redirects ? 1L : 0L);
        curl_easy_setopt(curl.get(), CURLOPT_MAXREDIRS, static_cast<long>(request.max_redirects));
        if (g_curl_supports_libz) {
            curl_easy_setopt(curl.get(), CURLOPT_ACCEPT_ENCODING, "");
        }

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
