#pragma once

#include "wakaru/archive/archive_interface.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>

namespace wakaru::archive {

class IArchiveFactory {
public:
    virtual ~IArchiveFactory() = default;

    [[nodiscard]] virtual bool supports(const std::filesystem::path& path) const = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<IArchive>> open(
        const std::filesystem::path& path) const = 0;
};

class ArchiveFactory final : public IArchiveFactory {
public:
    using CreatorFn = std::function<std::unique_ptr<IArchive>()>;

    ArchiveFactory() = default;

    static std::unique_ptr<ArchiveFactory> create_default();

    void register_extension(std::string ext, CreatorFn creator);
    void set_directory_creator(CreatorFn creator);

    [[nodiscard]] bool supports(const std::filesystem::path& path) const override;
    [[nodiscard]] Result<std::unique_ptr<IArchive>> open(
        const std::filesystem::path& path) const override;

private:
    std::unordered_map<std::string, CreatorFn> creators_;
    CreatorFn directory_creator_;
};

}  // namespace wakaru::archive
