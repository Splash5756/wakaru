#include "wakaru/translation/api_translators.hpp"

#include "wakaru/core/natural_sort.hpp"
#include "wakaru/net/url_utils.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace wakaru::translation {

namespace {

std::string strip_trailing_slash(std::string url) {
    while (!url.empty() && url.back() == '/') {
        url.pop_back();
    }
    return url;
}

bool model_id_likely_vision(std::string_view id) {
    const std::string lower = to_lower_ascii(id);
    return lower.find("vision") != std::string::npos || lower.find("gpt-4o") != std::string::npos ||
           lower.find("gpt-4.1") != std::string::npos || lower.find("gpt-5") != std::string::npos ||
           lower.find("gemini") != std::string::npos || lower.find("claude-3") != std::string::npos ||
           lower.find("claude-4") != std::string::npos || lower.find("vl") != std::string::npos;
}

}  // namespace

// -------------------- OpenAiCompatibleTranslator --------------------

OpenAiCompatibleTranslator::OpenAiCompatibleTranslator(const net::IHttpClient& http_client,
                                                       ApiProviderConfig config)
    : http_client_(http_client), config_(std::move(config)) {
    if (config_.base_url.empty()) {
        config_.base_url = "https://api.openai.com/v1";
    }
    config_.base_url = strip_trailing_slash(std::move(config_.base_url));
    if (config_.provider_name.empty()) {
        config_.provider_name = "openai";
    }
}

std::string_view OpenAiCompatibleTranslator::provider_id() const noexcept {
    return config_.provider_name;
}

TranslatorCapabilities OpenAiCompatibleTranslator::capabilities() const noexcept {
    return TranslatorCapabilities{
        .supports_text = true,
        .supports_image = true,
        .supports_model_listing = true,
        .requires_api_key = true,
    };
}

Result<std::vector<ModelInfo>> OpenAiCompatibleTranslator::list_models() const {
    if (config_.api_key.empty()) {
        return Result<std::vector<ModelInfo>>::err(ErrorCode::InvalidArgument,
                                                   "API key is required to list models");
    }

    const std::string url = config_.base_url + "/models";
    std::map<std::string, std::string> headers = {
        {"Authorization", "Bearer " + config_.api_key},
        {"Accept", "application/json"},
    };

    auto resp = http_client_.get(url, std::move(headers), config_.timeout_ms);
    if (!resp) {
        return Result<std::vector<ModelInfo>>::err(resp.error());
    }
    if (!resp.value().is_success()) {
        return Result<std::vector<ModelInfo>>::err(
            ErrorCode::IoError,
            "OpenAI-compatible /models failed with HTTP " +
                std::to_string(resp.value().status_code) + ": " + resp.value().body_string());
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(resp.value().body_string());
    } catch (const std::exception& ex) {
        return Result<std::vector<ModelInfo>>::err(
            ErrorCode::CorruptedData, std::string("Invalid /models JSON: ") + ex.what());
    }

    std::vector<ModelInfo> models;
    if (j.contains("data") && j["data"].is_array()) {
        for (const auto& item : j["data"]) {
            if (!item.is_object() || !item.contains("id") || !item["id"].is_string()) {
                continue;
            }
            ModelInfo info;
            info.id = item["id"].get<std::string>();
            info.display_name = info.id;
            info.provider = config_.provider_name;
            info.supports_vision = model_id_likely_vision(info.id);
            models.push_back(std::move(info));
        }
    }

    std::sort(models.begin(), models.end(),
              [](const ModelInfo& a, const ModelInfo& b) { return a.id < b.id; });
    return Result<std::vector<ModelInfo>>::ok(std::move(models));
}

Result<TranslationResponse> OpenAiCompatibleTranslator::translate(
    const TranslationRequest& request) const {
    if (config_.api_key.empty()) {
        return Result<TranslationResponse>::err(ErrorCode::InvalidArgument,
                                                "API key is required for translation");
    }
    if (request.input_kind() == TranslationInputKind::Empty) {
        return Result<TranslationResponse>::err(ErrorCode::InvalidArgument,
                                                "Translation input is empty");
    }

    const std::string model = request.model.empty() ? config_.default_model : request.model;
    if (model.empty()) {
        return Result<TranslationResponse>::err(
            ErrorCode::InvalidArgument,
            "No model specified (set request.model or ApiProviderConfig.default_model)");
    }

    const std::string system_prompt = build_translation_system_prompt(request);

    nlohmann::json user_content;
    if (request.image.has_value() && !request.image->bytes.empty()) {
        nlohmann::json parts = nlohmann::json::array();
        const std::string text_prompt =
            request.text.empty() ? "Extract and translate the text in this image." : request.text;
        parts.push_back({{"type", "text"}, {"text", text_prompt}});
        const std::string data_uri = "data:" + request.image->mime_type + ";base64," +
                                     net::base64_encode(request.image->bytes);
        parts.push_back({{"type", "image_url"}, {"image_url", {{"url", data_uri}}}});
        user_content = std::move(parts);
    } else {
        user_content = request.text;
    }

    nlohmann::json payload = {
        {"model", model},
        {"temperature", 0.2},
        {"messages",
         nlohmann::json::array({
             {{"role", "system"}, {"content", system_prompt}},
             {{"role", "user"}, {"content", user_content}},
         })},
    };

    const std::string url = config_.base_url + "/chat/completions";
    std::map<std::string, std::string> headers = {
        {"Authorization", "Bearer " + config_.api_key},
        {"Accept", "application/json"},
    };

    auto resp = http_client_.post_json(url, payload.dump(), std::move(headers), config_.timeout_ms);
    if (!resp) {
        return Result<TranslationResponse>::err(resp.error());
    }
    if (!resp.value().is_success()) {
        return Result<TranslationResponse>::err(
            ErrorCode::IoError,
            "OpenAI-compatible /chat/completions failed with HTTP " +
                std::to_string(resp.value().status_code) + ": " + resp.value().body_string());
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(resp.value().body_string());
    } catch (const std::exception& ex) {
        return Result<TranslationResponse>::err(
            ErrorCode::CorruptedData,
            std::string("Invalid chat completion JSON: ") + ex.what());
    }

    if (!j.contains("choices") || !j["choices"].is_array() || j["choices"].empty()) {
        return Result<TranslationResponse>::err(ErrorCode::CorruptedData,
                                                "Chat completion response has no choices");
    }

    const auto& msg = j["choices"][0]["message"];
    if (!msg.is_object() || !msg.contains("content") || !msg["content"].is_string()) {
        return Result<TranslationResponse>::err(ErrorCode::CorruptedData,
                                                "Chat completion response missing content string");
    }

    return Result<TranslationResponse>::ok(parse_llm_translation_output(
        msg["content"].get<std::string>(), request.text, config_.provider_name, model));
}

// -------------------- GeminiTranslator --------------------

GeminiTranslator::GeminiTranslator(const net::IHttpClient& http_client, ApiProviderConfig config)
    : http_client_(http_client), config_(std::move(config)) {
    if (config_.base_url.empty()) {
        config_.base_url = "https://generativelanguage.googleapis.com/v1beta";
    }
    config_.base_url = strip_trailing_slash(std::move(config_.base_url));
    if (config_.provider_name.empty()) {
        config_.provider_name = "gemini";
    }
}

std::string_view GeminiTranslator::provider_id() const noexcept {
    return config_.provider_name;
}

TranslatorCapabilities GeminiTranslator::capabilities() const noexcept {
    return TranslatorCapabilities{
        .supports_text = true,
        .supports_image = true,
        .supports_model_listing = true,
        .requires_api_key = true,
    };
}

Result<std::vector<ModelInfo>> GeminiTranslator::list_models() const {
    if (config_.api_key.empty()) {
        return Result<std::vector<ModelInfo>>::err(ErrorCode::InvalidArgument,
                                                   "Gemini API key is required to list models");
    }

    const std::string url = config_.base_url + "/models";
    std::map<std::string, std::string> headers = {
        {"x-goog-api-key", config_.api_key},
        {"Accept", "application/json"},
    };

    auto resp = http_client_.get(url, std::move(headers), config_.timeout_ms);
    if (!resp) {
        return Result<std::vector<ModelInfo>>::err(resp.error());
    }
    if (!resp.value().is_success()) {
        return Result<std::vector<ModelInfo>>::err(
            ErrorCode::IoError,
            "Gemini /models failed with HTTP " + std::to_string(resp.value().status_code) + ": " +
                resp.value().body_string());
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(resp.value().body_string());
    } catch (const std::exception& ex) {
        return Result<std::vector<ModelInfo>>::err(
            ErrorCode::CorruptedData, std::string("Invalid Gemini /models JSON: ") + ex.what());
    }

    std::vector<ModelInfo> models;
    if (j.contains("models") && j["models"].is_array()) {
        for (const auto& item : j["models"]) {
            if (!item.is_object() || !item.contains("name") || !item["name"].is_string()) {
                continue;
            }

            // Include only models supporting generateContent when method list is present.
            if (item.contains("supportedGenerationMethods") &&
                item["supportedGenerationMethods"].is_array()) {
                bool can_generate = false;
                for (const auto& m : item["supportedGenerationMethods"]) {
                    if (m.is_string() && m.get<std::string>() == "generateContent") {
                        can_generate = true;
                        break;
                    }
                }
                if (!can_generate) {
                    continue;
                }
            }

            std::string id = item["name"].get<std::string>();
            if (id.rfind("models/", 0) == 0) {
                id.erase(0, 7);
            }

            ModelInfo info;
            info.id = id;
            info.display_name = item.value("displayName", id);
            info.provider = config_.provider_name;
            info.supports_vision = model_id_likely_vision(id);
            models.push_back(std::move(info));
        }
    }

    std::sort(models.begin(), models.end(),
              [](const ModelInfo& a, const ModelInfo& b) { return a.id < b.id; });
    return Result<std::vector<ModelInfo>>::ok(std::move(models));
}

Result<TranslationResponse> GeminiTranslator::translate(const TranslationRequest& request) const {
    if (config_.api_key.empty()) {
        return Result<TranslationResponse>::err(ErrorCode::InvalidArgument,
                                                "Gemini API key is required for translation");
    }
    if (request.input_kind() == TranslationInputKind::Empty) {
        return Result<TranslationResponse>::err(ErrorCode::InvalidArgument,
                                                "Translation input is empty");
    }

    std::string model = request.model.empty() ? config_.default_model : request.model;
    if (model.empty()) {
        return Result<TranslationResponse>::err(
            ErrorCode::InvalidArgument,
            "No Gemini model specified (set request.model or ApiProviderConfig.default_model)");
    }
    if (model.rfind("models/", 0) == 0) {
        model.erase(0, 7);
    }

    const std::string system_prompt = build_translation_system_prompt(request);

    nlohmann::json parts = nlohmann::json::array();
    if (!request.text.empty()) {
        parts.push_back({{"text", request.text}});
    } else if (request.image.has_value()) {
        parts.push_back({{"text", "Extract and translate the text in this image."}});
    }

    if (request.image.has_value() && !request.image->bytes.empty()) {
        parts.push_back({
            {"inline_data",
             {
                 {"mime_type", request.image->mime_type},
                 {"data", net::base64_encode(request.image->bytes)},
             }},
        });
    }

    nlohmann::json payload = {
        {"system_instruction", {{"parts", nlohmann::json::array({{{"text", system_prompt}}})}}},
        {"contents", nlohmann::json::array({{{"role", "user"}, {"parts", parts}}})},
        {"generationConfig", {{"temperature", 0.2}}},
    };

    const std::string url = config_.base_url + "/models/" + net::url_encode(model) + ":generateContent";
    std::map<std::string, std::string> headers = {
        {"x-goog-api-key", config_.api_key},
        {"Accept", "application/json"},
    };

    auto resp = http_client_.post_json(url, payload.dump(), std::move(headers), config_.timeout_ms);
    if (!resp) {
        return Result<TranslationResponse>::err(resp.error());
    }
    if (!resp.value().is_success()) {
        return Result<TranslationResponse>::err(
            ErrorCode::IoError,
            "Gemini generateContent failed with HTTP " + std::to_string(resp.value().status_code) +
                ": " + resp.value().body_string());
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(resp.value().body_string());
    } catch (const std::exception& ex) {
        return Result<TranslationResponse>::err(
            ErrorCode::CorruptedData, std::string("Invalid Gemini response JSON: ") + ex.what());
    }

    if (!j.contains("candidates") || !j["candidates"].is_array() || j["candidates"].empty()) {
        return Result<TranslationResponse>::err(ErrorCode::CorruptedData,
                                                "Gemini response has no candidates");
    }

    std::string combined_text;
    const auto& content = j["candidates"][0]["content"];
    if (content.is_object() && content.contains("parts") && content["parts"].is_array()) {
        for (const auto& p : content["parts"]) {
            if (p.is_object() && p.contains("text") && p["text"].is_string()) {
                combined_text += p["text"].get<std::string>();
            }
        }
    }

    if (combined_text.empty()) {
        return Result<TranslationResponse>::err(ErrorCode::CorruptedData,
                                                "Gemini response contained no text parts");
    }

    return Result<TranslationResponse>::ok(
        parse_llm_translation_output(combined_text, request.text, config_.provider_name, model));
}

}  // namespace wakaru::translation
