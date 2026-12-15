#pragma once

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/document/document_interface.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

namespace wakaru::document {

class IDocumentFactory {
public:
    virtual ~IDocumentFactory() = default;

    [[nodiscard]] virtual bool supports(const std::filesystem::path& path) const = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<IDocument>> open(
        const std::filesystem::path& path) const = 0;
};

class DocumentFactory final : public IDocumentFactory {
public:
    using CreatorFn = std::function<std::unique_ptr<IDocument>()>;

    DocumentFactory() = default;

    static std::unique_ptr<DocumentFactory> create_default(
        std::shared_ptr<const archive::IArchiveFactory> archive_factory);

    void register_extension(std::string ext, CreatorFn creator);

    [[nodiscard]] bool supports(const std::filesystem::path& path) const override;
    [[nodiscard]] Result<std::unique_ptr<IDocument>> open(
        const std::filesystem::path& path) const override;

private:
    std::shared_ptr<const archive::IArchiveFactory> archive_factory_;
    std::unordered_map<std::string, CreatorFn> creators_;
};

}  // namespace wakaru::document
