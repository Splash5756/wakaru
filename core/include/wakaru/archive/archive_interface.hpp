#pragma once

#include "wakaru/core/result.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace wakaru::archive {

struct ArchiveEntry {
    std::size_t index = 0;
    std::string path;  // Normalized forward-slash relative path
    std::string name;  // Basename
    std::uint64_t uncompressed_size = 0;
    bool is_directory = false;
    bool is_image = false;
};

[[nodiscard]] bool is_supported_image_extension(std::string_view ext) noexcept;
[[nodiscard]] bool is_supported_archive_extension(std::string_view ext) noexcept;
[[nodiscard]] bool is_ignored_archive_path(std::string_view normalized_path) noexcept;
[[nodiscard]] Result<std::string> normalize_archive_entry_path(std::string_view raw_path);

class IArchive {
public:
    virtual ~IArchive() = default;

    [[nodiscard]] virtual Result<void> open(const std::filesystem::path& path) = 0;
    virtual void close() = 0;
    [[nodiscard]] virtual bool is_open() const noexcept = 0;
    [[nodiscard]] virtual const std::filesystem::path& source_path() const noexcept = 0;

    [[nodiscard]] virtual Result<std::vector<ArchiveEntry>> list_entries() const = 0;
    [[nodiscard]] virtual Result<std::vector<ArchiveEntry>> list_image_entries() const = 0;

    [[nodiscard]] virtual Result<std::vector<std::uint8_t>> read_entry(
        std::string_view entry_path) const = 0;
    [[nodiscard]] virtual Result<std::vector<std::uint8_t>> read_entry_by_index(
        std::size_t index) const = 0;
};

}  // namespace wakaru::archive
