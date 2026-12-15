#pragma once

#include "wakaru/archive/archive_interface.hpp"

#include <cstddef>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace wakaru::archive {

class LibArchiveReader final : public IArchive {
public:
    explicit LibArchiveReader(std::size_t max_entry_bytes = 128u * 1024u * 1024u) noexcept;
    ~LibArchiveReader() override = default;

    [[nodiscard]] Result<void> open(const std::filesystem::path& path) override;
    void close() override;
    [[nodiscard]] bool is_open() const noexcept override;
    [[nodiscard]] const std::filesystem::path& source_path() const noexcept override;

    [[nodiscard]] Result<std::vector<ArchiveEntry>> list_entries() const override;
    [[nodiscard]] Result<std::vector<ArchiveEntry>> list_image_entries() const override;

    [[nodiscard]] Result<std::vector<std::uint8_t>> read_entry(
        std::string_view entry_path) const override;
    [[nodiscard]] Result<std::vector<std::uint8_t>> read_entry_by_index(
        std::size_t index) const override;

private:
    struct IndexedEntry {
        ArchiveEntry meta;
        std::string raw_archive_path;
    };

    [[nodiscard]] Result<std::vector<std::uint8_t>> extract_raw_path(
        std::string_view raw_archive_path) const;

    mutable std::mutex mutex_;
    std::filesystem::path path_;
    bool open_ = false;
    std::size_t max_entry_bytes_;
    std::vector<IndexedEntry> entries_;
    std::unordered_map<std::string, std::size_t> path_to_index_;
};

}  // namespace wakaru::archive
