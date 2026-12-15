#pragma once

#include "wakaru/net/http_client.hpp"
#include "wakaru/translation/translator_interface.hpp"

#include <string>

namespace wakaru::translation {

// Direct API-key-only configuration (no Firebase, no OAuth, no external cloud backend).
struct ApiProviderConfig {
    std::string api_key;
    std::string base_url;
    std::string default_model;
    std::string provider_name;
    long timeout_ms = 60000;
};

// OpenAI-compatible API provider (OpenAI, DeepSeek, OpenRouter, Groq, local OpenAI servers).
// Supports dynamic GET /models and POST /chat/completions with text + multimodal vision payloads.
class OpenAiCompatibleTranslator final : public ITranslator {
public:
    OpenAiCompatibleTranslator(const net::IHttpClient& http_client, ApiProviderConfig config);

    [[nodiscard]] std::string_view provider_id() const noexcept override;
    [[nodiscard]] TranslatorCapabilities capabilities() const noexcept override;

    [[nodiscard]] Result<std::vector<ModelInfo>> list_models() const override;
    [[nodiscard]] Result<TranslationResponse> translate(
        const TranslationRequest& request) const override;

private:
    const net::IHttpClient& http_client_;
    ApiProviderConfig config_;
};

// Google Gemini API provider (direct API key via x-goog-api-key header).
// Supports dynamic GET /models and POST /models/{model}:generateContent (text + inline_data image).
class GeminiTranslator final : public ITranslator {
public:
    GeminiTranslator(const net::IHttpClient& http_client, ApiProviderConfig config);

    [[nodiscard]] std::string_view provider_id() const noexcept override;
    [[nodiscard]] TranslatorCapabilities capabilities() const noexcept override;

    [[nodiscard]] Result<std::vector<ModelInfo>> list_models() const override;
    [[nodiscard]] Result<TranslationResponse> translate(
        const TranslationRequest& request) const override;

private:
    const net::IHttpClient& http_client_;
    ApiProviderConfig config_;
};

}  // namespace wakaru::translation
