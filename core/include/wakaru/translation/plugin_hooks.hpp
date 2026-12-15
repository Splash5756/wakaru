#pragma once

#include "wakaru/core/result.hpp"
#include "wakaru/net/http_client.hpp"
#include "wakaru/translation/translator_interface.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace wakaru::translation {

// -------------------- Local On-Device OCR & LLM Plugin Hooks --------------------

struct OcrTextBlock {
    std::string text;
    std::array<double, 4> bbox_norm{0.0, 0.0, 1.0, 1.0};  // [x, y, width, height] in [0, 1]
    double confidence = 1.0;
};

class ILocalOcrEngine {
public:
    virtual ~ILocalOcrEngine() = default;

    [[nodiscard]] virtual std::string_view engine_id() const noexcept = 0;
    [[nodiscard]] virtual bool is_available() const noexcept = 0;
    [[nodiscard]] virtual Result<std::vector<OcrTextBlock>> recognize(
        const ImagePayload& image,
        std::string_view language_hint = "auto") const = 0;
};

class ILocalTranslator {
public:
    virtual ~ILocalTranslator() = default;

    [[nodiscard]] virtual std::string_view engine_id() const noexcept = 0;
    [[nodiscard]] virtual bool is_available() const noexcept = 0;
    [[nodiscard]] virtual Result<std::vector<ModelInfo>> list_local_models() const = 0;
    [[nodiscard]] virtual Result<TranslationResponse> translate_text(
        const TranslationRequest& request,
        std::string_view system_prompt) const = 0;
};

// Documented default stubs used until a concrete on-device OCR/LLM runtime is registered.
class StubLocalOcrEngine final : public ILocalOcrEngine {
public:
    [[nodiscard]] std::string_view engine_id() const noexcept override { return "stub_local_ocr"; }
    [[nodiscard]] bool is_available() const noexcept override { return false; }
    [[nodiscard]] Result<std::vector<OcrTextBlock>> recognize(
        const ImagePayload& image,
        std::string_view language_hint = "auto") const override;
};

class StubLocalTranslator final : public ILocalTranslator {
public:
    [[nodiscard]] std::string_view engine_id() const noexcept override {
        return "stub_local_translator";
    }
    [[nodiscard]] bool is_available() const noexcept override { return false; }
    [[nodiscard]] Result<std::vector<ModelInfo>> list_local_models() const override;
    [[nodiscard]] Result<TranslationResponse> translate_text(
        const TranslationRequest& request,
        std::string_view system_prompt) const override;
};

// Composes an ILocalOcrEngine (optional for text-only, invoked when image is provided)
// with an ILocalTranslator into a standard ITranslator.
class LocalPipelineTranslator final : public ITranslator {
public:
    LocalPipelineTranslator(std::shared_ptr<ILocalOcrEngine> ocr_engine,
                            std::shared_ptr<ILocalTranslator> text_translator);

    [[nodiscard]] std::string_view provider_id() const noexcept override { return "local"; }
    [[nodiscard]] TranslatorCapabilities capabilities() const noexcept override;
    [[nodiscard]] Result<std::vector<ModelInfo>> list_models() const override;
    [[nodiscard]] Result<TranslationResponse> translate(
        const TranslationRequest& request) const override;

private:
    std::shared_ptr<ILocalOcrEngine> ocr_engine_;
    std::shared_ptr<ILocalTranslator> text_translator_;
};

// -------------------- Paired Node (LAN Offloading) Plugin Hooks --------------------

struct PairedNodeConfig {
    std::string host = "127.0.0.1";
    std::uint16_t port = 8765;
    std::string shared_secret;
    bool use_tls = false;
    long timeout_ms = 30000;

    [[nodiscard]] std::string base_url() const;
};

struct PairedNodeStatus {
    bool reachable = false;
    std::string node_name;
    std::string version;
    std::vector<std::string> available_models;
};

class IPairedNodeClient {
public:
    virtual ~IPairedNodeClient() = default;

    [[nodiscard]] virtual Result<PairedNodeStatus> ping() const = 0;
    [[nodiscard]] virtual Result<std::vector<ModelInfo>> list_models() const = 0;
    [[nodiscard]] virtual Result<TranslationResponse> translate(
        const TranslationRequest& request) const = 0;
};

class StubPairedNodeClient final : public IPairedNodeClient {
public:
    [[nodiscard]] Result<PairedNodeStatus> ping() const override;
    [[nodiscard]] Result<std::vector<ModelInfo>> list_models() const override;
    [[nodiscard]] Result<TranslationResponse> translate(
        const TranslationRequest& request) const override;
};

class HttpPairedNodeClient final : public IPairedNodeClient {
public:
    HttpPairedNodeClient(const net::IHttpClient& http_client, PairedNodeConfig config);

    [[nodiscard]] Result<PairedNodeStatus> ping() const override;
    [[nodiscard]] Result<std::vector<ModelInfo>> list_models() const override;
    [[nodiscard]] Result<TranslationResponse> translate(
        const TranslationRequest& request) const override;

private:
    [[nodiscard]] std::map<std::string, std::string> auth_headers() const;

    const net::IHttpClient& http_client_;
    PairedNodeConfig config_;
};

class PairedNodeTranslator final : public ITranslator {
public:
    explicit PairedNodeTranslator(std::shared_ptr<IPairedNodeClient> client);

    [[nodiscard]] std::string_view provider_id() const noexcept override { return "paired_node"; }
    [[nodiscard]] TranslatorCapabilities capabilities() const noexcept override;
    [[nodiscard]] Result<std::vector<ModelInfo>> list_models() const override;
    [[nodiscard]] Result<TranslationResponse> translate(
        const TranslationRequest& request) const override;

private:
    std::shared_ptr<IPairedNodeClient> client_;
};

// -------------------- Open/Closed Translator Registry --------------------

class TranslatorRegistry {
public:
    using FactoryFn = std::function<std::shared_ptr<ITranslator>()>;

    void register_provider(std::string provider_id, FactoryFn factory);
    bool unregister_provider(std::string_view provider_id);
    [[nodiscard]] bool has_provider(std::string_view provider_id) const;
    [[nodiscard]] std::vector<std::string> list_provider_ids() const;
    [[nodiscard]] Result<std::shared_ptr<ITranslator>> create(std::string_view provider_id) const;

private:
    std::unordered_map<std::string, FactoryFn> factories_;
};

}  // namespace wakaru::translation
