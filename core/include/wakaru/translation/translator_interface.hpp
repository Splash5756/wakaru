#pragma once

#include "wakaru/core/result.hpp"
#include "wakaru/core/types.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wakaru::translation {

enum class TranslationInputKind {
    Empty = 0,
    Text,
    Image,
    TextAndImage,
};

struct ImagePayload {
    std::vector<std::uint8_t> bytes;
    std::string mime_type = "image/png";
    // Optional normalized [x, y, width, height] crop hint for full-page vision translation.
    std::optional<std::array<double, 4>> region_norm;
};

struct TranslationRequest {
    std::string text;
    std::optional<ImagePayload> image;

    std::string source_lang = "auto";
    std::string target_lang = "tr";
    std::string model;

    // If set, TranslationService loads SeriesContext from SQLite automatically.
    std::string series_key;
    // Explicit override or injected context for the underlying translator.
    std::optional<SeriesContext> series_context;

    bool include_explanation = false;
    bool bypass_cache = false;

    [[nodiscard]] TranslationInputKind input_kind() const noexcept {
        const bool has_text = !text.empty();
        const bool has_image = image.has_value() && !image->bytes.empty();
        if (has_text && has_image) return TranslationInputKind::TextAndImage;
        if (has_image) return TranslationInputKind::Image;
        if (has_text) return TranslationInputKind::Text;
        return TranslationInputKind::Empty;
    }

    // Deterministic content hash spanning text + image bytes + optional region.
    [[nodiscard]] std::string compute_content_hash() const;
};

struct TranslatedRegion {
    std::string original_text;
    std::string translated_text;
    std::string explanation;
    // Normalized [x, y, width, height] in [0.0, 1.0] relative to the submitted image.
    std::array<double, 4> box_norm{0.0, 0.0, 0.0, 0.0};
    bool has_box = false;
};

struct TranslationResponse {
    std::string original_text;
    std::string translated_text;
    std::string explanation;
    std::string provider;
    std::string model;
    bool from_cache = false;
    std::vector<TranslatedRegion> regions;
};

struct ModelInfo {
    std::string id;
    std::string display_name;
    std::string provider;
    bool supports_vision = false;
};

struct TranslatorCapabilities {
    bool supports_text = true;
    bool supports_image = false;
    bool supports_model_listing = false;
    bool requires_api_key = false;
};

// Shared prompt & context helpers so API, Local, and Paired Node translators stay consistent.
[[nodiscard]] std::string build_series_context_block(const SeriesContext& context);
[[nodiscard]] std::string compute_context_hash(const std::optional<SeriesContext>& context,
                                               bool include_explanation);
[[nodiscard]] std::string build_translation_system_prompt(const TranslationRequest& request);

// Parses structured JSON output {"original", "translation", "explanation"} if returned by a model,
// falling back gracefully to raw translated text.
[[nodiscard]] TranslationResponse parse_llm_translation_output(std::string_view raw_output,
                                                               std::string_view fallback_original,
                                                               std::string_view provider,
                                                               std::string_view model);

class ITranslator {
public:
    virtual ~ITranslator() = default;

    [[nodiscard]] virtual std::string_view provider_id() const noexcept = 0;
    [[nodiscard]] virtual TranslatorCapabilities capabilities() const noexcept = 0;

    [[nodiscard]] virtual Result<std::vector<ModelInfo>> list_models() const = 0;
    [[nodiscard]] virtual Result<TranslationResponse> translate(
        const TranslationRequest& request) const = 0;
};

}  // namespace wakaru::translation
