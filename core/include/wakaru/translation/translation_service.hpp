#pragma once

#include "wakaru/db/repositories.hpp"
#include "wakaru/translation/translator_interface.hpp"

#include <memory>

namespace wakaru::translation {

// Decorates any ITranslator with SQLite translation_cache lookup/write and
// automatic SeriesContext injection from series_contexts.
class TranslationService final : public ITranslator {
public:
    TranslationService(std::shared_ptr<ITranslator> backend,
                       db::ITranslationCacheRepository& cache_repo,
                       db::ISeriesContextRepository& context_repo);

    void set_backend(std::shared_ptr<ITranslator> backend);
    [[nodiscard]] std::shared_ptr<ITranslator> backend() const noexcept { return backend_; }

    [[nodiscard]] std::string_view provider_id() const noexcept override;
    [[nodiscard]] TranslatorCapabilities capabilities() const noexcept override;

    [[nodiscard]] Result<std::vector<ModelInfo>> list_models() const override;
    [[nodiscard]] Result<TranslationResponse> translate(
        const TranslationRequest& request) const override;

private:
    std::shared_ptr<ITranslator> backend_;
    db::ITranslationCacheRepository& cache_repo_;
    db::ISeriesContextRepository& context_repo_;
};

}  // namespace wakaru::translation
