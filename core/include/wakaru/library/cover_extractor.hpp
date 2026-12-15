#pragma once

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/core/result.hpp"

#include <filesystem>
#include <optional>
#include <string_view>

namespace wakaru::library {

class ICoverExtractor {
public:
    virtual ~ICoverExtractor() = default;

    // Extracts the first naturally-sorted image from an archive, image directory,
    // or multi-chapter series folder into the cover cache directory.
    [[nodiscard]] virtual Result<std::filesystem::path> extract_cover(
        const std::filesystem::path& item_path,
        std::string_view item_key,
        bool force = false) = 0;

    // Overrides the cached cover with a user-chosen image file.
    [[nodiscard]] virtual Result<std::filesystem::path> set_custom_cover(
        std::string_view item_key,
        const std::filesystem::path& image_path) = 0;

    [[nodiscard]] virtual std::optional<std::filesystem::path> find_cached_cover(
        std::string_view item_key) const = 0;
};

class CoverExtractor final : public ICoverExtractor {
public:
    CoverExtractor(const archive::IArchiveFactory& archive_factory,
                   std::filesystem::path cover_cache_dir);

    [[nodiscard]] Result<std::filesystem::path> extract_cover(
        const std::filesystem::path& item_path,
        std::string_view item_key,
        bool force = false) override;

    [[nodiscard]] Result<std::filesystem::path> set_custom_cover(
        std::string_view item_key,
        const std::filesystem::path& image_path) override;

    [[nodiscard]] std::optional<std::filesystem::path> find_cached_cover(
        std::string_view item_key) const override;

private:
    [[nodiscard]] std::string cache_stem(std::string_view item_key) const;
    void remove_existing_covers(std::string_view stem) const;

    const archive::IArchiveFactory& archive_factory_;
    std::filesystem::path cover_cache_dir_;
};

}  // namespace wakaru::library
