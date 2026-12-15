#include "wakaru/translation/plugin_hooks.hpp"

#include "wakaru/net/url_utils.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <sstream>

namespace wakaru::translation {

// -------------------- Local Stubs & Pipeline --------------------

Result<std::vector<OcrTextBlock>> StubLocalOcrEngine::recognize(const ImagePayload&,
                                                                std::string_view) const {
    return Result<std::vector<OcrTextBlock>>::err(
        ErrorCode::UnsupportedFormat,
        "Local OCR engine plugin is not installed; register an ILocalOcrEngine adapter");
}

Result<std::vector<ModelInfo>> StubLocalTranslator::list_local_models() const {
    return Result<std::vector<ModelInfo>>::ok({});
}

Result<TranslationResponse> StubLocalTranslator::translate_text(const TranslationRequest&,
                                                                std::string_view) const {
    return Result<TranslationResponse>::err(
        ErrorCode::UnsupportedFormat,
        "Local translation model plugin is not installed; register an ILocalTranslator adapter");
}

LocalPipelineTranslator::LocalPipelineTranslator(std::shared_ptr<ILocalOcrEngine> ocr_engine,
                                                 std::shared_ptr<ILocalTranslator> text_translator)
    : ocr_engine_(std::move(ocr_engine)), text_translator_(std::move(text_translator)) {}

TranslatorCapabilities LocalPipelineTranslator::capabilities() const noexcept {
    return TranslatorCapabilities{
        .supports_text = text_translator_ && text_translator_->is_available(),
        .supports_image = ocr_engine_ && ocr_engine_->is_available() && text_translator_ &&
                          text_translator_->is_available(),
        .supports_model_listing = text_translator_ != nullptr,
        .requires_api_key = false,
    };
}

Result<std::vector<ModelInfo>> LocalPipelineTranslator::list_models() const {
    if (!text_translator_) {
        return Result<std::vector<ModelInfo>>::err(ErrorCode::InvalidArgument,
                                                   "No local translator adapter configured");
    }
    return text_translator_->list_local_models();
}

Result<TranslationResponse> LocalPipelineTranslator::translate(
    const TranslationRequest& request) const {
    if (!text_translator_) {
        return Result<TranslationResponse>::err(ErrorCode::InvalidArgument,
                                                "No local translator adapter configured");
    }
    if (request.input_kind() == TranslationInputKind::Empty) {
        return Result<TranslationResponse>::err(ErrorCode::InvalidArgument,
                                                "Translation input is empty");
    }

    TranslationRequest effective = request;
    if (effective.text.empty() && effective.image.has_value()) {
        if (!ocr_engine_) {
            return Result<TranslationResponse>::err(
                ErrorCode::UnsupportedFormat,
                "Image translation in local mode requires an ILocalOcrEngine adapter");
        }
        auto ocr_res = ocr_engine_->recognize(*effective.image, effective.source_lang);
        if (!ocr_res) {
            return Result<TranslationResponse>::err(ocr_res.error());
        }
        std::ostringstream joined;
        for (std::size_t i = 0; i < ocr_res.value().size(); ++i) {
            if (i > 0) joined << '\n';
            joined << ocr_res.value()[i].text;
        }
        effective.text = joined.str();
        if (effective.text.empty()) {
            return Result<TranslationResponse>::err(ErrorCode::NotFound,
                                                    "Local OCR detected no text in image");
        }
    }

    const std::string system_prompt = build_translation_system_prompt(effective);
    auto translated = text_translator_->translate_text(effective, system_prompt);
    if (!translated) {
        return translated;
    }
    if (translated.value().original_text.empty()) {
        translated.value().original_text = effective.text;
    }
    if (translated.value().provider.empty()) {
        translated.value().provider = "local";
    }
    return translated;
}

// -------------------- Paired Node Hooks --------------------

std::string PairedNodeConfig::base_url() const {
    return std::string(use_tls ? "https://" : "http://") + host + ":" + std::to_string(port);
}

Result<PairedNodeStatus> StubPairedNodeClient::ping() const {
    return Result<PairedNodeStatus>::err(
        ErrorCode::UnsupportedFormat,
        "Paired Node client is not configured; bind a LAN HttpPairedNodeClient");
}

Result<std::vector<ModelInfo>> StubPairedNodeClient::list_models() const {
    return Result<std::vector<ModelInfo>>::ok({});
}

Result<TranslationResponse> StubPairedNodeClient::translate(const TranslationRequest&) const {
    return Result<TranslationResponse>::err(
        ErrorCode::UnsupportedFormat,
        "Paired Node client is not configured; bind a LAN HttpPairedNodeClient");
}

HttpPairedNodeClient::HttpPairedNodeClient(const net::IHttpClient& http_client,
                                           PairedNodeConfig config)
    : http_client_(http_client), config_(std::move(config)) {}

std::map<std::string, std::string> HttpPairedNodeClient::auth_headers() const {
    std::map<std::string, std::string> headers = {{"Accept", "application/json"}};
    if (!config_.shared_secret.empty()) {
        headers["X-Wakaru-Pair-Token"] = config_.shared_secret;
    }
    return headers;
}

Result<PairedNodeStatus> HttpPairedNodeClient::ping() const {
    auto resp = http_client_.get(config_.base_url() + "/api/v1/status", auth_headers(),
                                 config_.timeout_ms);
    if (!resp) {
        return Result<PairedNodeStatus>::err(resp.error());
    }
    if (!resp.value().is_success()) {
        return Result<PairedNodeStatus>::err(
            ErrorCode::IoError,
            "Paired node ping failed with HTTP " + std::to_string(resp.value().status_code));
    }

    nlohmann::json j;
    try {
        j = nlohmann::json::parse(resp.value().body_string());
    } catch (const std::exception& ex) {
        return Result<PairedNodeStatus>::err(ErrorCode::CorruptedData, ex.what());
    }

    PairedNodeStatus status;
    status.reachable = true;
    status.node_name = j.value("node_name", std::string{"wakaru-node"});
    status.version = j.value("version", std::string{"0.1"});
    if (j.contains("models") && j["models"].is_array()) {
        for (const auto& m : j["models"]) {
            if (m.is_string()) {
                status.available_models.push_back(m.get<std::string>());
            }
        }
    }
    return Result<PairedNodeStatus>::ok(std::move(status));
}

Result<std::vector<ModelInfo>> HttpPairedNodeClient::list_models() const {
    auto st = ping();
    if (!st) {
        return Result<std::vector<ModelInfo>>::err(st.error());
    }
    std::vector<ModelInfo> models;
    for (const auto& id : st.value().available_models) {
        models.push_back(ModelInfo{id, id, "paired_node", true});
    }
    return Result<std::vector<ModelInfo>>::ok(std::move(models));
}

Result<TranslationResponse> HttpPairedNodeClient::translate(
    const TranslationRequest& request) const {
    nlohmann::json payload = {
        {"text", request.text},
        {"source_lang", request.source_lang},
        {"target_lang", request.target_lang},
        {"model", request.model},
        {"include_explanation", request.include_explanation},
    };
    if (request.series_context.has_value()) {
        payload["series_context"] = build_series_context_block(*request.series_context);
    }
    if (request.image.has_value() && !request.image->bytes.empty()) {
        payload["image"] = {
            {"mime_type", request.image->mime_type},
            {"base64", net::base64_encode(request.image->bytes)},
        };
    }

    auto resp = http_client_.post_json(config_.base_url() + "/api/v1/translate", payload.dump(),
                                       auth_headers(), config_.timeout_ms);
    if (!resp) {
        return Result<TranslationResponse>::err(resp.error());
    }
    if (!resp.value().is_success()) {
        return Result<TranslationResponse>::err(
            ErrorCode::IoError,
            "Paired node translate failed with HTTP " + std::to_string(resp.value().status_code));
    }

    return Result<TranslationResponse>::ok(parse_llm_translation_output(
        resp.value().body_string(), request.text, "paired_node", request.model));
}

PairedNodeTranslator::PairedNodeTranslator(std::shared_ptr<IPairedNodeClient> client)
    : client_(std::move(client)) {}

TranslatorCapabilities PairedNodeTranslator::capabilities() const noexcept {
    return TranslatorCapabilities{
        .supports_text = client_ != nullptr,
        .supports_image = client_ != nullptr,
        .supports_model_listing = client_ != nullptr,
        .requires_api_key = false,
    };
}

Result<std::vector<ModelInfo>> PairedNodeTranslator::list_models() const {
    if (!client_) {
        return Result<std::vector<ModelInfo>>::err(ErrorCode::InvalidArgument,
                                                   "Paired node client is null");
    }
    return client_->list_models();
}

Result<TranslationResponse> PairedNodeTranslator::translate(
    const TranslationRequest& request) const {
    if (!client_) {
        return Result<TranslationResponse>::err(ErrorCode::InvalidArgument,
                                                "Paired node client is null");
    }
    return client_->translate(request);
}

// -------------------- TranslatorRegistry --------------------

void TranslatorRegistry::register_provider(std::string provider_id, FactoryFn factory) {
    factories_[std::move(provider_id)] = std::move(factory);
}

bool TranslatorRegistry::unregister_provider(std::string_view provider_id) {
    return factories_.erase(std::string(provider_id)) > 0;
}

bool TranslatorRegistry::has_provider(std::string_view provider_id) const {
    return factories_.find(std::string(provider_id)) != factories_.end();
}

std::vector<std::string> TranslatorRegistry::list_provider_ids() const {
    std::vector<std::string> ids;
    ids.reserve(factories_.size());
    for (const auto& [k, _] : factories_) {
        ids.push_back(k);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

Result<std::shared_ptr<ITranslator>> TranslatorRegistry::create(
    std::string_view provider_id) const {
    const auto it = factories_.find(std::string(provider_id));
    if (it == factories_.end()) {
        return Result<std::shared_ptr<ITranslator>>::err(
            ErrorCode::NotFound, "Unknown translation provider: " + std::string(provider_id));
    }
    return Result<std::shared_ptr<ITranslator>>::ok(it->second());
}

}  // namespace wakaru::translation
