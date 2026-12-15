#include "wakaru/archive/directory_archive_reader.hpp"

#include "wakaru/core/natural_sort.hpp"

#include <algorithm>
#include <fstream>

namespace wakaru::archive {

DirectoryArchiveReader::DirectoryArchiveReader(std::size_t max_entry_bytes) noexcept
    : max_entry_bytes_(max_entry_bytes) {}

Result<void> DirectoryArchiveReader::open(const std::filesystem::path& path) {
    std::scoped_lock lock(mutex_);
    entries_.clear();
    path_to_index_.clear();
    root_path_.clear();
    open_ = false;

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return Result<void>::err(ErrorCode::NotFound, "Directory not found: " + path.string());
    }
    if (!std::filesystem::is_directory(path, ec)) {
        return Result<void>::err(ErrorCode::InvalidArgument,
                                 "Path is not a directory: " + path.string());
    }

    const auto canonical_root = std::filesystem::weakly_canonical(path, ec);
    if (ec) {
        return Result<void>::err(ErrorCode::IoError,
                                 "Failed to resolve directory path: " + ec.message());
    }

    auto opts = std::filesystem::directory_options::skip_permission_denied;
    for (std::filesystem::recursive_directory_iterator it(canonical_root, opts, ec), end;
         !ec && it != end; it.increment(ec)) {
        const auto& dir_entry = *it;
        std::error_code stat_ec;
        if (!dir_entry.is_regular_file(stat_ec) || stat_ec) {
            continue;
        }

        const auto rel = std::filesystem::relative(dir_entry.path(), canonical_root, stat_ec);
        if (stat_ec) {
            continue;
        }

        auto norm_res = normalize_archive_entry_path(rel.generic_string());
        if (!norm_res) {
            continue;
        }
        const std::string& norm_path = norm_res.value();
        if (norm_path.empty() || is_ignored_archive_path(norm_path)) {
            continue;
        }

        IndexedFile item;
        item.meta.path = norm_path;
        item.meta.name = dir_entry.path().filename().string();
        item.meta.is_directory = false;
        item.meta.is_image = is_supported_image_extension(extension_lower(dir_entry.path()));
        item.meta.uncompressed_size = dir_entry.file_size(stat_ec);
        item.full_path = dir_entry.path();
        entries_.push_back(std::move(item));
    }

    std::sort(entries_.begin(), entries_.end(),
              [](const IndexedFile& lhs, const IndexedFile& rhs) {
                  return natural_less(lhs.meta.path, rhs.meta.path);
              });

    for (std::size_t i = 0; i < entries_.size(); ++i) {
        entries_[i].meta.index = i;
        path_to_index_[entries_[i].meta.path] = i;
    }

    root_path_ = canonical_root;
    open_ = true;
    return Result<void>::ok();
}

void DirectoryArchiveReader::close() {
    std::scoped_lock lock(mutex_);
    entries_.clear();
    path_to_index_.clear();
    root_path_.clear();
    open_ = false;
}

bool DirectoryArchiveReader::is_open() const noexcept {
    std::scoped_lock lock(mutex_);
    return open_;
}

const std::filesystem::path& DirectoryArchiveReader::source_path() const noexcept {
    return root_path_;
}

Result<std::vector<ArchiveEntry>> DirectoryArchiveReader::list_entries() const {
    std::scoped_lock lock(mutex_);
    if (!open_) {
        return Result<std::vector<ArchiveEntry>>::err(ErrorCode::ArchiveError,
                                                      "Directory archive is not open");
    }
    std::vector<ArchiveEntry> out;
    out.reserve(entries_.size());
    for (const auto& e : entries_) {
        out.push_back(e.meta);
    }
    return Result<std::vector<ArchiveEntry>>::ok(std::move(out));
}

Result<std::vector<ArchiveEntry>> DirectoryArchiveReader::list_image_entries() const {
    std::scoped_lock lock(mutex_);
    if (!open_) {
        return Result<std::vector<ArchiveEntry>>::err(ErrorCode::ArchiveError,
                                                      "Directory archive is not open");
    }
    std::vector<ArchiveEntry> out;
    for (const auto& e : entries_) {
        if (e.meta.is_image) {
            out.push_back(e.meta);
        }
    }
    return Result<std::vector<ArchiveEntry>>::ok(std::move(out));
}

Result<std::vector<std::uint8_t>> DirectoryArchiveReader::read_entry(
    std::string_view entry_path) const {
    auto norm_res = normalize_archive_entry_path(entry_path);
    if (!norm_res) {
        return Result<std::vector<std::uint8_t>>::err(norm_res.error());
    }

    std::size_t idx = 0;
    {
        std::scoped_lock lock(mutex_);
        if (!open_) {
            return Result<std::vector<std::uint8_t>>::err(ErrorCode::ArchiveError,
                                                          "Directory archive is not open");
        }
        const auto it = path_to_index_.find(norm_res.value());
        if (it == path_to_index_.end()) {
            return Result<std::vector<std::uint8_t>>::err(
                ErrorCode::NotFound, "Directory entry not found: " + norm_res.value());
        }
        idx = it->second;
    }

    return read_entry_by_index(idx);
}

Result<std::vector<std::uint8_t>> DirectoryArchiveReader::read_entry_by_index(
    std::size_t index) const {
    std::filesystem::path target;
    {
        std::scoped_lock lock(mutex_);
        if (!open_) {
            return Result<std::vector<std::uint8_t>>::err(ErrorCode::ArchiveError,
                                                          "Directory archive is not open");
        }
        if (index >= entries_.size()) {
            return Result<std::vector<std::uint8_t>>::err(ErrorCode::NotFound,
                                                          "Directory entry index out of range");
        }
        target = entries_[index].full_path;
    }

    std::error_code ec;
    const std::uint64_t size = std::filesystem::file_size(target, ec);
    if (ec) {
        return Result<std::vector<std::uint8_t>>::err(ErrorCode::IoError,
                                                      "Failed to stat file: " + ec.message());
    }
    if (size > max_entry_bytes_) {
        return Result<std::vector<std::uint8_t>>::err(ErrorCode::ArchiveError,
                                                      "File exceeds maximum allowed entry size");
    }

    std::ifstream file(target, std::ios::binary);
    if (!file) {
        return Result<std::vector<std::uint8_t>>::err(ErrorCode::IoError,
                                                      "Failed to open file: " + target.string());
    }

    std::vector<std::uint8_t> data(static_cast<std::size_t>(size));
    if (size > 0) {
        file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(size));
        if (!file) {
            return Result<std::vector<std::uint8_t>>::err(
                ErrorCode::IoError, "Failed to read file: " + target.string());
        }
    }
    return Result<std::vector<std::uint8_t>>::ok(std::move(data));
}

}  // namespace wakaru::archive
