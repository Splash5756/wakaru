#include "wakaru/translation/translation_service.hpp"

#include "wakaru/core/hash_utils.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace wakaru::translation {

namespace {

std::string strip_markdown_code_fences(std::string_view raw) {
    std::string s(raw);
    auto trim = [](std::string& str) {
        std::size_t a = 0;
        while (a < str.size() && std::isspace(static_cast<unsigned char>(str[a]))) ++a;
        std::size_t b = str.size();
        while (b > a && std::isspace(static_cast<unsigned char>(str[b - 1]))) --b;
        str = str.substr(a, b - a);
    };

    trim(s);
    if (s.rfind("```", 0) == 0) {
        const std::size_t first_nl = s.find('\n');
        if (first_nl != std::string::npos) {
            s = s.substr(first_nl + 1);
            if (const std::size_t end_fence = s.rfind("```"); end_fence != std::string::npos) {
                s = s.substr(0, end_fence);
            }
            trim(s);
        }
    }
    return s;
}

}  // namespace

std::string TranslationRequest::compute_content_hash() const {
    std::ostringstream oss;
    oss << "text:" << sha256_hex(text) << '\n';
    if (image.has_value() && !image->bytes.empty()) {
        oss << "img:" << image->mime_type << ':' << sha256_hex(image->bytes) << '\n';
        if (image->region_norm.has_value()) {
            const auto& r = *image->region_norm;
            oss << std::fixed << std::setprecision(4) << "rect:" << r[0] << ',' << r[1] << ','
                << r[2] << ',' << r[3] << '\n';
        }
    }
    return sha256_hex(oss.str());
}

std::string build_series_context_block(const SeriesContext& context) {
    std::ostringstream oss;
    oss << "Series Context:\n";
    if (!context.title.empty()) {
        oss << "- Title: " << context.title << '\n';
    }
    if (!context.synopsis.empty()) {
        oss << "- Synopsis: " << context.synopsis << '\n';
    }
    if (!context.characters.empty()) {
        oss << "- Characters: " << context.characters << '\n';
    }
    if (!context.tone.empty()) {
        oss << "- Tone: " << context.tone << '\n';
    }
    if (!context.glossary_json.empty() && context.glossary_json != "{}") {
        oss << "- Glossary: " << context.glossary_json << '\n';
    }
    return oss.str();
}

std::string compute_context_hash(const std::optional<SeriesContext>& context,
                                 bool include_explanation) {
    std::ostringstream oss;
    oss << "explain:" << (include_explanation ? "1" : "0") << '\n';
    if (context.has_value()) {
        oss << context->series_key << '|' << context->title << '|' << context->synopsis << '|'
            << context->characters << '|' << context->tone << '|' << context->glossary_json;
    }
    return sha256_hex(oss.str());
}

std::string build_translation_system_prompt(const TranslationRequest& request) {
    std::ostringstream oss;
    oss << "You are a precise translator for manga, books, and documents.\n"
        << "Translate from " << (request.source_lang.empty() ? "auto" : request.source_lang)
        << " to " << (request.target_lang.empty() ? "tr" : request.target_lang) << ".\n";

    if (request.series_context.has_value()) {
        oss << "\n" << build_series_context_block(*request.series_context) << "\n";
    }

    if (request.image.has_value() && !request.image->bytes.empty()) {
        oss << "Detect every speech bubble and readable text block in the provided image carefully.\n";
        if (request.image->region_norm.has_value()) {
            const auto& r = *request.image->region_norm;
            oss << std::fixed << std::setprecision(3)
                << "The image is cropped from normalized page region [x=" << r[0] << ", y=" << r[1]
                << ", w=" << r[2] << ", h=" << r[3] << "].\n";
        }
        oss << "Return strictly a JSON object with a single key \"bubbles\" containing an array of objects, "
            << "one per speech bubble or text block in reading order. Each object MUST have:\n"
            << "- \"original\": exact source text in that bubble,\n"
            << "- \"translation\": natural translation in the target language,\n"
            << "- \"explanation\": "
            << (request.include_explanation
                    ? "brief grammar/cultural note in the target language,\n"
                    : "empty string \"\",\n")
            << "- \"box_2d\": [ymin, xmin, ymax, xmax] as integers on a 0 to 1000 normalized scale "
            << "(0=top/left edge, 1000=bottom/right edge) tightly enclosing the speech bubble text area.";
        return oss.str();
    }

    oss << "Return strictly a JSON object with keys: "
        << "\"original\" (source text), \"translation\" (natural target translation)";
    if (request.include_explanation) {
        oss << ", and \"explanation\" (brief grammar/cultural note in target language).";
    } else {
        oss << ", and \"explanation\" (empty string).";
    }
    return oss.str();
}

namespace {

bool extract_box_norm(const nlohmann::json& item, std::array<double, 4>& out_box) {
    auto normalize_coord = [](double v) { return v > 1.01 ? (v / 1000.0) : v; };

    auto parse_ymin_xmin_ymax_xmax = [&](const nlohmann::json& arr) -> bool {
        if (!arr.is_array() || arr.size() != 4) return false;
        if (!arr[0].is_number() || !arr[1].is_number() || !arr[2].is_number() ||
            !arr[3].is_number()) {
            return false;
        }
        double y0 = normalize_coord(arr[0].get<double>());
        double x0 = normalize_coord(arr[1].get<double>());
        double y1 = normalize_coord(arr[2].get<double>());
        double x1 = normalize_coord(arr[3].get<double>());
        if (y1 < y0) std::swap(y0, y1);
        if (x1 < x0) std::swap(x0, x1);
        x0 = std::clamp(x0, 0.0, 0.98);
        y0 = std::clamp(y0, 0.0, 0.98);
        const double w = std::clamp(x1 - x0, 0.03, 1.0 - x0);
        const double h = std::clamp(y1 - y0, 0.025, 1.0 - y0);
        out_box = {x0, y0, w, h};
        return true;
    };

    auto parse_xywh_array = [&](const nlohmann::json& arr) -> bool {
        if (!arr.is_array() || arr.size() != 4) return false;
        if (!arr[0].is_number() || !arr[1].is_number() || !arr[2].is_number() ||
            !arr[3].is_number()) {
            return false;
        }
        const double x = std::clamp(normalize_coord(arr[0].get<double>()), 0.0, 0.98);
        const double y = std::clamp(normalize_coord(arr[1].get<double>()), 0.0, 0.98);
        const double w = std::clamp(normalize_coord(arr[2].get<double>()), 0.03, 1.0 - x);
        const double h = std::clamp(normalize_coord(arr[3].get<double>()), 0.025, 1.0 - y);
        out_box = {x, y, w, h};
        return true;
    };

    auto parse_obj = [&](const nlohmann::json& obj) -> bool {
        if (!obj.is_object()) return false;
        if (obj.contains("ymin") && obj.contains("xmin") && obj.contains("ymax") &&
            obj.contains("xmax")) {
            double y0 = normalize_coord(obj["ymin"].get<double>());
            double x0 = normalize_coord(obj["xmin"].get<double>());
            double y1 = normalize_coord(obj["ymax"].get<double>());
            double x1 = normalize_coord(obj["xmax"].get<double>());
            if (y1 < y0) std::swap(y0, y1);
            if (x1 < x0) std::swap(x0, x1);
            x0 = std::clamp(x0, 0.0, 0.98);
            y0 = std::clamp(y0, 0.0, 0.98);
            out_box = {x0, y0, std::clamp(x1 - x0, 0.03, 1.0 - x0),
                       std::clamp(y1 - y0, 0.025, 1.0 - y0)};
            return true;
        }
        if (obj.contains("x") && obj.contains("y") &&
            (obj.contains("w") || obj.contains("width")) &&
            (obj.contains("h") || obj.contains("height"))) {
            const double x = std::clamp(normalize_coord(obj["x"].get<double>()), 0.0, 0.98);
            const double y = std::clamp(normalize_coord(obj["y"].get<double>()), 0.0, 0.98);
            const double rw =
                normalize_coord((obj.contains("w") ? obj["w"] : obj["width"]).get<double>());
            const double rh =
                normalize_coord((obj.contains("h") ? obj["h"] : obj["height"]).get<double>());
            out_box = {x, y, std::clamp(rw, 0.03, 1.0 - x), std::clamp(rh, 0.025, 1.0 - y)};
            return true;
        }
        return false;
    };

    if (item.contains("box_2d")) {
        if (parse_ymin_xmin_ymax_xmax(item["box_2d"]) || parse_obj(item["box_2d"])) return true;
    }
    if (item.contains("box")) {
        if (parse_ymin_xmin_ymax_xmax(item["box"]) || parse_obj(item["box"])) return true;
    }
    for (const char* key : {"bbox", "bounds", "rect"}) {
        if (item.contains(key)) {
            if (parse_obj(item[key]) || parse_xywh_array(item[key])) return true;
        }
    }
    return false;
}

bool parse_bubble_item(const nlohmann::json& item, TranslatedRegion& out) {
    if (!item.is_object() || !item.contains("translation") || !item["translation"].is_string()) {
        return false;
    }
    if (item.contains("original") && item["original"].is_string()) {
        out.original_text = item["original"].get<std::string>();
    }
    out.translated_text = item["translation"].get<std::string>();
    if (item.contains("explanation") && item["explanation"].is_string()) {
        out.explanation = item["explanation"].get<std::string>();
    }
    out.has_box = extract_box_norm(item, out.box_norm);
    return !out.translated_text.empty() || !out.original_text.empty();
}

void populate_from_bubble_array(const nlohmann::json& arr, TranslationResponse& resp) {
    std::ostringstream orig_ss;
    std::ostringstream trans_ss;
    std::ostringstream exp_ss;

    for (const auto& item : arr) {
        TranslatedRegion reg;
        if (!parse_bubble_item(item, reg)) continue;
        if (!reg.original_text.empty()) {
            if (orig_ss.tellp() > 0) orig_ss << '\n';
            orig_ss << reg.original_text;
        }
        if (!reg.translated_text.empty()) {
            if (trans_ss.tellp() > 0) trans_ss << '\n';
            trans_ss << reg.translated_text;
        }
        if (!reg.explanation.empty()) {
            if (exp_ss.tellp() > 0) exp_ss << '\n';
            exp_ss << reg.explanation;
        }
        resp.regions.push_back(std::move(reg));
    }

    if (!orig_ss.str().empty()) resp.original_text = orig_ss.str();
    resp.translated_text = trans_ss.str();
    resp.explanation = exp_ss.str();
}

}  // namespace

TranslationResponse parse_llm_translation_output(std::string_view raw_output,
                                                 std::string_view fallback_original,
                                                 std::string_view provider,
                                                 std::string_view model) {
    TranslationResponse resp;
    resp.original_text = std::string(fallback_original);
    resp.provider = std::string(provider);
    resp.model = std::string(model);

    const std::string cleaned = strip_markdown_code_fences(raw_output);
    auto try_parse_json = [&](const std::string& candidate) -> bool {
        try {
            const auto j = nlohmann::json::parse(candidate);
            if (j.is_array()) {
                populate_from_bubble_array(j, resp);
                return !resp.regions.empty();
            }
            if (j.is_object()) {
                for (const char* arr_key : {"bubbles", "regions", "items", "translations"}) {
                    if (j.contains(arr_key) && j[arr_key].is_array()) {
                        populate_from_bubble_array(j[arr_key], resp);
                        if (!resp.regions.empty()) return true;
                    }
                }
                if (j.contains("translation") && j["translation"].is_string()) {
                    TranslatedRegion reg;
                    if (parse_bubble_item(j, reg)) {
                        if (!reg.original_text.empty()) resp.original_text = reg.original_text;
                        resp.translated_text = reg.translated_text;
                        resp.explanation = reg.explanation;
                        if (reg.has_box) {
                            resp.regions.push_back(std::move(reg));
                        }
                        return true;
                    }
                }
            }
        } catch (...) {
        }
        return false;
    };

    if (try_parse_json(cleaned)) {
        return resp;
    }

    // Fallback: locate outermost [...] or {...} if the model added prose around JSON
    const std::size_t first_obj = cleaned.find('{');
    const std::size_t first_arr = cleaned.find('[');
    if (first_arr != std::string::npos && (first_obj == std::string::npos || first_arr < first_obj)) {
        const std::size_t last_arr = cleaned.rfind(']');
        if (last_arr != std::string::npos && last_arr > first_arr) {
            if (try_parse_json(cleaned.substr(first_arr, last_arr - first_arr + 1))) {
                return resp;
            }
        }
    }
    if (first_obj != std::string::npos) {
        const std::size_t last_obj = cleaned.rfind('}');
        if (last_obj != std::string::npos && last_obj > first_obj) {
            if (try_parse_json(cleaned.substr(first_obj, last_obj - first_obj + 1))) {
                return resp;
            }
        }
    }

    resp.translated_text = cleaned;
    return resp;
}

TranslationService::TranslationService(std::shared_ptr<ITranslator> backend,
                                       db::ITranslationCacheRepository& cache_repo,
                                       db::ISeriesContextRepository& context_repo)
    : backend_(std::move(backend)), cache_repo_(cache_repo), context_repo_(context_repo) {}

void TranslationService::set_backend(std::shared_ptr<ITranslator> backend) {
    backend_ = std::move(backend);
}

std::string_view TranslationService::provider_id() const noexcept {
    return backend_ ? backend_->provider_id() : std::string_view{"none"};
}

TranslatorCapabilities TranslationService::capabilities() const noexcept {
    return backend_ ? backend_->capabilities() : TranslatorCapabilities{};
}

Result<std::vector<ModelInfo>> TranslationService::list_models() const {
    if (!backend_) {
        return Result<std::vector<ModelInfo>>::err(ErrorCode::InvalidArgument,
                                                   "No translator backend configured");
    }
    return backend_->list_models();
}

Result<TranslationResponse> TranslationService::translate(const TranslationRequest& request) const {
    if (!backend_) {
        return Result<TranslationResponse>::err(ErrorCode::InvalidArgument,
                                                "No translator backend configured");
    }
    if (request.input_kind() == TranslationInputKind::Empty) {
        return Result<TranslationResponse>::err(
            ErrorCode::InvalidArgument, "Translation request must include text or image payload");
    }
    if (request.target_lang.empty()) {
        return Result<TranslationResponse>::err(ErrorCode::InvalidArgument,
                                                "target_lang cannot be empty");
    }

    // Resolve SeriesContext: explicit override wins, else load from series_contexts table.
    TranslationRequest enriched = request;
    if (enriched.source_lang.empty()) {
        enriched.source_lang = "auto";
    }
    if (!enriched.series_context.has_value() && !enriched.series_key.empty()) {
        auto ctx_res = context_repo_.find(enriched.series_key);
        if (ctx_res.is_ok() && ctx_res.value().has_value()) {
            enriched.series_context = *ctx_res.value();
        }
    }

    const std::string content_hash = enriched.compute_content_hash();
    const std::string ctx_hash =
        compute_context_hash(enriched.series_context, enriched.include_explanation);

    // 1. SQLite cache lookup (cost-saving: avoid duplicate API/LLM requests).
    if (!enriched.bypass_cache) {
        auto cached_res =
            cache_repo_.find(content_hash, enriched.source_lang, enriched.target_lang, ctx_hash);
        if (cached_res.is_ok() && cached_res.value().has_value()) {
            const auto& entry = *cached_res.value();
            TranslationResponse hit;
            hit.original_text = entry.source_text;
            hit.translated_text = entry.translated_text;
            hit.explanation = entry.explanation;
            hit.provider = entry.provider;
            hit.model = entry.model;
            hit.from_cache = true;
            return Result<TranslationResponse>::ok(std::move(hit));
        }
    }

    // 2. Delegate to active backend with injected series context.
    auto translated = backend_->translate(enriched);
    if (!translated) {
        return translated;
    }

    // 3. Persist result to SQLite translation_cache.
    TranslationCacheEntry cache_entry;
    cache_entry.source_hash = content_hash;
    cache_entry.source_text = translated.value().original_text.empty()
                                  ? enriched.text
                                  : translated.value().original_text;
    cache_entry.translated_text = translated.value().translated_text;
    cache_entry.explanation = translated.value().explanation;
    cache_entry.source_lang = enriched.source_lang;
    cache_entry.target_lang = enriched.target_lang;
    cache_entry.provider = translated.value().provider;
    cache_entry.model = translated.value().model;
    cache_entry.context_hash = ctx_hash;
    (void)cache_repo_.put(std::move(cache_entry));

    translated.value().from_cache = false;
    return translated;
}

}  // namespace wakaru::translation
