#include "wakaru/source/web_image_extractor.hpp"

#include "wakaru/archive/archive_interface.hpp"
#include "wakaru/core/natural_sort.hpp"
#include "wakaru/net/url_utils.hpp"

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>

namespace wakaru::source {

namespace {

std::string trim_ws(std::string_view s) {
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return std::string(s.substr(a, b - a));
}

std::string normalize_input_url(std::string_view raw) {
    std::string trimmed = trim_ws(raw);
    if (trimmed.empty()) return {};
    if (trimmed.find("://") == std::string::npos) {
        if (trimmed.rfind("//", 0) == 0) {
            return "https:" + trimmed;
        }
        return "https://" + trimmed;
    }
    return trimmed;
}

bool url_looks_like_image(std::string_view url) {
    const std::size_t qf = url.find_first_of("?#");
    const std::string_view clean = (qf == std::string_view::npos) ? url : url.substr(0, qf);
    const std::string ext = extension_lower(std::filesystem::path(clean));
    return archive::is_supported_image_extension(ext);
}

std::string decode_basic_html_entities(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '&') {
            if (in.substr(i, 5) == "&amp;") {
                out.push_back('&');
                i += 4;
                continue;
            }
            if (in.substr(i, 6) == "&quot;") {
                out.push_back('"');
                i += 5;
                continue;
            }
            if (in.substr(i, 5) == "&#39;" || in.substr(i, 6) == "&apos;") {
                out.push_back('\'');
                i += (in[i + 1] == '#') ? 4 : 5;
                continue;
            }
            if (in.substr(i, 4) == "&lt;") {
                out.push_back('<');
                i += 3;
                continue;
            }
            if (in.substr(i, 4) == "&gt;") {
                out.push_back('>');
                i += 3;
                continue;
            }
        }
        out.push_back(in[i]);
    }
    return out;
}

std::string pick_best_from_srcset(std::string_view srcset) {
    std::string best_url;
    double best_score = -1.0;

    std::size_t pos = 0;
    while (pos < srcset.size()) {
        while (pos < srcset.size() &&
               (srcset[pos] == ',' || std::isspace(static_cast<unsigned char>(srcset[pos])))) {
            ++pos;
        }
        if (pos >= srcset.size()) break;

        const std::size_t url_start = pos;
        while (pos < srcset.size() && !std::isspace(static_cast<unsigned char>(srcset[pos])) &&
               srcset[pos] != ',') {
            ++pos;
        }
        const std::string candidate =
            decode_basic_html_entities(srcset.substr(url_start, pos - url_start));

        const std::size_t desc_start = pos;
        const std::size_t comma = srcset.find(',', pos);
        const std::string desc = trim_ws(
            comma == std::string_view::npos ? srcset.substr(desc_start)
                                            : srcset.substr(desc_start, comma - desc_start));
        pos = (comma == std::string_view::npos) ? srcset.size() : comma + 1;

        double score = 1.0;
        if (!desc.empty()) {
            char* end_ptr = nullptr;
            const double val = std::strtod(desc.c_str(), &end_ptr);
            if (end_ptr != desc.c_str() && val > 0.0) {
                if (end_ptr[0] == 'w' || end_ptr[0] == 'W') {
                    score = val;
                } else if (end_ptr[0] == 'x' || end_ptr[0] == 'X') {
                    score = val * 1000.0;
                }
            }
        }

        if (!candidate.empty() && candidate.rfind("data:", 0) != 0 && score > best_score) {
            best_score = score;
            best_url = candidate;
        }
    }

    return best_url;
}

std::unordered_map<std::string, std::string> parse_tag_attributes(std::string_view attrs) {
    std::unordered_map<std::string, std::string> out;
    std::size_t i = 0;
    while (i < attrs.size()) {
        while (i < attrs.size() &&
               (std::isspace(static_cast<unsigned char>(attrs[i])) || attrs[i] == '/')) {
            ++i;
        }
        if (i >= attrs.size()) break;

        const std::size_t name_start = i;
        while (i < attrs.size() && !std::isspace(static_cast<unsigned char>(attrs[i])) &&
               attrs[i] != '=' && attrs[i] != '/' && attrs[i] != '>') {
            ++i;
        }
        const std::string name = to_lower_ascii(attrs.substr(name_start, i - name_start));
        while (i < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[i]))) ++i;

        std::string val;
        if (i < attrs.size() && attrs[i] == '=') {
            ++i;
            while (i < attrs.size() && std::isspace(static_cast<unsigned char>(attrs[i]))) ++i;
            if (i < attrs.size() && (attrs[i] == '"' || attrs[i] == '\'')) {
                const char quote = attrs[i++];
                const std::size_t v_start = i;
                while (i < attrs.size() && attrs[i] != quote) ++i;
                val = decode_basic_html_entities(attrs.substr(v_start, i - v_start));
                if (i < attrs.size() && attrs[i] == quote) ++i;
            } else {
                const std::size_t v_start = i;
                while (i < attrs.size() && !std::isspace(static_cast<unsigned char>(attrs[i])) &&
                       attrs[i] != '>') {
                    ++i;
                }
                val = decode_basic_html_entities(attrs.substr(v_start, i - v_start));
            }
        }
        if (!name.empty()) {
            out[name] = std::move(val);
        }
    }
    return out;
}

std::string extract_page_title(std::string_view html) {
    const std::string lower = to_lower_ascii(html);
    const std::size_t open = lower.find("<title");
    if (open == std::string::npos) return {};
    const std::size_t gt = lower.find('>', open);
    if (gt == std::string::npos) return {};
    const std::size_t close = lower.find("</title>", gt + 1);
    if (close == std::string::npos) return {};
    return trim_ws(decode_basic_html_entities(html.substr(gt + 1, close - (gt + 1))));
}

bool is_valid_image_candidate(std::string_view url) {
    if (url.empty()) return false;
    const std::string lower = to_lower_ascii(url);
    if (lower.rfind("data:", 0) == 0 || lower.rfind("javascript:", 0) == 0 ||
        lower.rfind("about:", 0) == 0 || lower.rfind("blob:", 0) == 0) {
        return false;
    }
    return true;
}

int parse_int_safe(const std::unordered_map<std::string, std::string>& attrs, const char* key) {
    const auto it = attrs.find(key);
    if (it == attrs.end() || it->second.empty()) return 0;
    return std::atoi(it->second.c_str());
}

std::string extract_css_bg_url(std::string_view style) {
    const std::string lower = to_lower_ascii(style);
    const std::size_t pos = lower.find("url(");
    if (pos == std::string::npos) return {};
    std::size_t start = pos + 4;
    while (start < style.size() && std::isspace(static_cast<unsigned char>(style[start]))) ++start;
    char quote = 0;
    if (start < style.size() && (style[start] == '"' || style[start] == '\'')) {
        quote = style[start++];
    }
    std::size_t end = start;
    while (end < style.size() && ((quote != 0 && style[end] != quote) ||
                                  (quote == 0 && style[end] != ')' &&
                                   !std::isspace(static_cast<unsigned char>(style[end]))))) {
        ++end;
    }
    return decode_basic_html_entities(style.substr(start, end - start));
}

// Fallback scanner for JS/JSON-embedded image URLs in SPA manga/gallery pages.
void scan_embedded_image_urls(std::string_view html,
                              std::string_view base_url,
                              std::unordered_set<std::string>& seen,
                              std::vector<ExtractedWebImage>& out) {
    std::size_t pos = 0;
    while (pos < html.size()) {
        std::size_t start = std::string_view::npos;
        for (std::string_view prefix : {"https://", "http://", "https:\\/\\/", "http:\\/\\/"}) {
            const std::size_t found = html.find(prefix, pos);
            if (found < start) {
                start = found;
            }
        }
        if (start == std::string_view::npos) break;

        std::size_t end = start;
        while (end < html.size()) {
            const char c = html[end];
            if (c == '"' || c == '\'' || c == '<' || c == '>' || c == ')' || c == ']' ||
                c == '}' || std::isspace(static_cast<unsigned char>(c))) {
                break;
            }
            ++end;
        }

        // Unescape JSON forward slashes ("https:\/\/cdn...") if present.
        std::string raw;
        raw.reserve(end - start);
        for (std::size_t i = start; i < end; ++i) {
            if (html[i] == '\\' && i + 1 < end && html[i + 1] == '/') {
                raw.push_back('/');
                ++i;
            } else {
                raw.push_back(html[i]);
            }
        }

        if (url_looks_like_image(raw)) {
            const std::string resolved = net::resolve_relative_url(base_url, raw);
            if (!resolved.empty() && seen.insert(resolved).second) {
                out.push_back(ExtractedWebImage{resolved, {}, 0, 0});
            }
        }

        pos = end + 1;
    }
}

}  // namespace

Result<WebPageImages> WebImageExtractor::extract_from_html(std::string_view base_url,
                                                           std::string_view html) const {
    WebPageImages result;
    result.page_url = std::string(base_url);
    result.page_title = extract_page_title(html);

    std::unordered_set<std::string> seen;

    auto add_candidate = [&](std::string_view raw_url,
                             const std::unordered_map<std::string, std::string>& attrs) {
        const std::string trimmed = trim_ws(raw_url);
        if (!is_valid_image_candidate(trimmed)) return;

        const std::string resolved = net::resolve_relative_url(base_url, trimmed);
        if (resolved.empty() || !is_valid_image_candidate(resolved)) return;
        if (!seen.insert(resolved).second) return;

        ExtractedWebImage img;
        img.url = resolved;
        if (const auto it = attrs.find("alt"); it != attrs.end()) {
            img.alt = it->second;
        }
        img.width_hint = parse_int_safe(attrs, "width");
        img.height_hint = parse_int_safe(attrs, "height");
        result.images.push_back(std::move(img));
    };

    std::vector<std::string> og_fallback_urls;

    std::size_t pos = 0;
    while (pos < html.size()) {
        const std::size_t lt = html.find('<', pos);
        if (lt == std::string_view::npos) break;

        if (html.substr(lt, 4) == "<!--") {
            const std::size_t comment_end = html.find("-->", lt + 4);
            pos = (comment_end == std::string_view::npos) ? html.size() : comment_end + 3;
            continue;
        }

        std::size_t gt = lt + 1;
        char in_quote = 0;
        while (gt < html.size()) {
            const char c = html[gt];
            if (in_quote != 0) {
                if (c == in_quote) in_quote = 0;
            } else if (c == '"' || c == '\'') {
                in_quote = c;
            } else if (c == '>') {
                break;
            }
            ++gt;
        }
        if (gt >= html.size()) break;

        const std::string_view tag_content = html.substr(lt + 1, gt - (lt + 1));
        pos = gt + 1;

        if (tag_content.empty() || tag_content.front() == '/' || tag_content.front() == '!') {
            continue;
        }

        std::size_t name_end = 0;
        while (name_end < tag_content.size() &&
               !std::isspace(static_cast<unsigned char>(tag_content[name_end])) &&
               tag_content[name_end] != '/') {
            ++name_end;
        }
        const std::string tag_name = to_lower_ascii(tag_content.substr(0, name_end));

        if (tag_name == "img" || tag_name == "source") {
            const auto attrs = parse_tag_attributes(tag_content.substr(name_end));

            std::string chosen;
            for (const char* lazy_attr : {"data-src", "data-original", "data-lazy-src", "data-url",
                                          "data-full-url", "data-cfsrc", "data-echo", "data-image"}) {
                if (const auto it = attrs.find(lazy_attr);
                    it != attrs.end() && is_valid_image_candidate(trim_ws(it->second))) {
                    chosen = it->second;
                    break;
                }
            }

            if (chosen.empty()) {
                for (const char* ss_attr : {"data-srcset", "srcset"}) {
                    if (const auto it = attrs.find(ss_attr); it != attrs.end()) {
                        const std::string best = pick_best_from_srcset(it->second);
                        if (is_valid_image_candidate(best)) {
                            chosen = best;
                            break;
                        }
                    }
                }
            }

            if (chosen.empty()) {
                if (const auto it = attrs.find("src");
                    it != attrs.end() && is_valid_image_candidate(trim_ws(it->second))) {
                    chosen = it->second;
                }
            }

            if (!chosen.empty()) {
                add_candidate(chosen, attrs);
            }
        } else if (tag_name == "a") {
            const auto attrs = parse_tag_attributes(tag_content.substr(name_end));
            if (const auto it = attrs.find("href");
                it != attrs.end() && url_looks_like_image(it->second)) {
                add_candidate(it->second, attrs);
            }
        } else if (tag_name == "meta") {
            const auto attrs = parse_tag_attributes(tag_content.substr(name_end));
            const auto prop = attrs.find("property");
            const auto name = attrs.find("name");
            const auto content = attrs.find("content");
            if (content != attrs.end() && is_valid_image_candidate(content->second)) {
                const bool is_og = (prop != attrs.end() &&
                                    (prop->second == "og:image" || prop->second == "og:image:secure_url"));
                const bool is_tw = (name != attrs.end() && name->second == "twitter:image");
                if (is_og || is_tw) {
                    og_fallback_urls.push_back(content->second);
                }
            }
        } else if (tag_name == "div" || tag_name == "figure" || tag_name == "span") {
            const auto attrs = parse_tag_attributes(tag_content.substr(name_end));
            if (const auto it = attrs.find("style"); it != attrs.end()) {
                const std::string bg = extract_css_bg_url(it->second);
                if (url_looks_like_image(bg)) {
                    add_candidate(bg, attrs);
                }
            }
        }
    }

    // Fallback for JS/SPA pages where images are embedded in JSON/scripts or og:image meta tags.
    if (result.images.empty()) {
        scan_embedded_image_urls(html, base_url, seen, result.images);
    }
    if (result.images.empty()) {
        const std::unordered_map<std::string, std::string> empty_attrs;
        for (const auto& u : og_fallback_urls) {
            add_candidate(u, empty_attrs);
        }
    }

    return Result<WebPageImages>::ok(std::move(result));
}

Result<WebPageImages> WebImageExtractor::fetch_page_images(
    std::string_view page_url,
    const std::map<std::string, std::string>& extra_headers) const {
    const std::string normalized_url = normalize_input_url(page_url);
    if (normalized_url.empty()) {
        return Result<WebPageImages>::err(ErrorCode::InvalidArgument, "page_url cannot be empty");
    }

    std::map<std::string, std::string> headers = extra_headers;
    if (headers.find("Accept") == headers.end()) {
        headers["Accept"] =
            "text/html,application/xhtml+xml,application/xml;q=0.9,image/avif,image/webp,*/*;q=0.8";
    }

    auto resp = http_client_.get(normalized_url, std::move(headers));
    if (!resp) {
        return Result<WebPageImages>::err(resp.error());
    }
    if (!resp.value().is_success()) {
        return Result<WebPageImages>::err(
            ErrorCode::IoError,
            "Failed to fetch web page (HTTP " + std::to_string(resp.value().status_code) + ")");
    }

    const std::string effective =
        resp.value().effective_url.empty() ? normalized_url : resp.value().effective_url;

    // Handle direct image URLs cleanly without attempting HTML parsing.
    const auto ctype = resp.value().header_value("content-type");
    if ((ctype.has_value() && to_lower_ascii(*ctype).rfind("image/", 0) == 0) ||
        url_looks_like_image(effective)) {
        WebPageImages direct;
        direct.page_url = effective;
        direct.page_title = std::filesystem::path(effective).filename().string();
        direct.images.push_back(ExtractedWebImage{effective, direct.page_title, 0, 0});
        return Result<WebPageImages>::ok(std::move(direct));
    }

    return extract_from_html(effective, resp.value().body_string());
}

Result<std::vector<std::uint8_t>> WebImageExtractor::download_image(
    std::string_view image_url,
    std::string_view referer_url) const {
    const std::string normalized_url = normalize_input_url(image_url);
    if (normalized_url.empty()) {
        return Result<std::vector<std::uint8_t>>::err(ErrorCode::InvalidArgument,
                                                      "image_url cannot be empty");
    }

    std::map<std::string, std::string> headers = {
        {"Accept", "image/avif,image/webp,image/png,image/jpeg,*/*;q=0.8"},
    };
    if (!referer_url.empty()) {
        headers["Referer"] = std::string(referer_url);
    }

    auto resp = http_client_.get(normalized_url, std::move(headers));
    if (!resp) {
        return Result<std::vector<std::uint8_t>>::err(resp.error());
    }
    if (!resp.value().is_success()) {
        return Result<std::vector<std::uint8_t>>::err(
            ErrorCode::IoError,
            "Image download failed (HTTP " + std::to_string(resp.value().status_code) + ")");
    }
    if (resp.value().body.empty()) {
        return Result<std::vector<std::uint8_t>>::err(ErrorCode::CorruptedData,
                                                      "Downloaded image payload is empty");
    }
    return Result<std::vector<std::uint8_t>>::ok(std::move(resp.value().body));
}

}  // namespace wakaru::source
