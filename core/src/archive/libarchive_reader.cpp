#include "wakaru/archive/libarchive_reader.hpp"

#include "wakaru/core/natural_sort.hpp"

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <memory>

namespace wakaru::archive {

namespace {

struct ArchiveDeleter {
    void operator()(struct archive* a) const noexcept {
        if (a != nullptr) {
            archive_read_close(a);
            archive_read_free(a);
        }
    }
};

using ArchivePtr = std::unique_ptr<struct archive, ArchiveDeleter>;

Result<ArchivePtr> open_libarchive_handle(const std::filesystem::path& path) {
    ArchivePtr a(archive_read_new());
    if (!a) {
        return Result<ArchivePtr>::err(ErrorCode::ArchiveError,
                                       "Failed to allocate libarchive handle");
    }

    archive_read_support_filter_all(a.get());
    archive_read_support_format_all(a.get());

    const int rc = archive_read_open_filename(a.get(), path.string().c_str(), 65536);
    if (rc != ARCHIVE_OK) {
        const char* msg = archive_error_string(a.get());
        return Result<ArchivePtr>::err(
            ErrorCode::ArchiveError,
            "Failed to open archive '" + path.string() +
                "': " + (msg != nullptr ? std::string(msg) : "unknown error"));
    }

    return Result<ArchivePtr>::ok(std::move(a));
}

}  // namespace

LibArchiveReader::LibArchiveReader(std::size_t max_entry_bytes) noexcept
    : max_entry_bytes_(max_entry_bytes) {}

Result<void> LibArchiveReader::open(const std::filesystem::path& path) {
    std::scoped_lock lock(mutex_);
    entries_.clear();
    path_to_index_.clear();
    path_.clear();
    open_ = false;

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return Result<void>::err(ErrorCode::NotFound, "Archive not found: " + path.string());
    }
    if (!std::filesystem::is_regular_file(path, ec)) {
        return Result<void>::err(ErrorCode::InvalidArgument,
                                 "Archive path is not a regular file: " + path.string());
    }

    auto handle_res = open_libarchive_handle(path);
    if (!handle_res) {
        return Result<void>::err(handle_res.error());
    }
    ArchivePtr a = std::move(handle_res.value());

    struct archive_entry* entry = nullptr;
    int rc = ARCHIVE_OK;
    while ((rc = archive_read_next_header(a.get(), &entry)) == ARCHIVE_OK) {
        const char* raw_path_c = archive_entry_pathname(entry);
        if (raw_path_c == nullptr) {
            archive_read_data_skip(a.get());
            continue;
        }
        const std::string raw_path(raw_path_c);

        auto norm_res = normalize_archive_entry_path(raw_path);
        if (!norm_res) {
            return Result<void>::err(norm_res.error());
        }
        const std::string& norm_path = norm_res.value();
        if (norm_path.empty() || is_ignored_archive_path(norm_path)) {
            archive_read_data_skip(a.get());
            continue;
        }

        const mode_t ftype = archive_entry_filetype(entry);
        const bool is_dir = (ftype == AE_IFDIR);
        const std::filesystem::path p(norm_path);
        const std::string ext = extension_lower(p);

        IndexedEntry indexed;
        indexed.meta.path = norm_path;
        indexed.meta.name = p.filename().string();
        indexed.meta.is_directory = is_dir;
        indexed.meta.is_image = !is_dir && is_supported_image_extension(ext);
        if (archive_entry_size_is_set(entry)) {
            const la_int64_t sz = archive_entry_size(entry);
            indexed.meta.uncompressed_size = sz > 0 ? static_cast<std::uint64_t>(sz) : 0u;
        }
        indexed.raw_archive_path = raw_path;

        entries_.push_back(std::move(indexed));
        archive_read_data_skip(a.get());
    }

    if (rc != ARCHIVE_EOF) {
        const char* msg = archive_error_string(a.get());
        entries_.clear();
        return Result<void>::err(
            ErrorCode::CorruptedData,
            "Failed while reading archive headers: " +
                (msg != nullptr ? std::string(msg) : "unknown error"));
    }

    std::sort(entries_.begin(), entries_.end(),
              [](const IndexedEntry& lhs, const IndexedEntry& rhs) {
                  return natural_less(lhs.meta.path, rhs.meta.path);
              });

    for (std::size_t i = 0; i < entries_.size(); ++i) {
        entries_[i].meta.index = i;
        path_to_index_[entries_[i].meta.path] = i;
    }

    path_ = path;
    open_ = true;
    return Result<void>::ok();
}

void LibArchiveReader::close() {
    std::scoped_lock lock(mutex_);
    entries_.clear();
    path_to_index_.clear();
    path_.clear();
    open_ = false;
}

bool LibArchiveReader::is_open() const noexcept {
    std::scoped_lock lock(mutex_);
    return open_;
}

const std::filesystem::path& LibArchiveReader::source_path() const noexcept {
    return path_;
}

Result<std::vector<ArchiveEntry>> LibArchiveReader::list_entries() const {
    std::scoped_lock lock(mutex_);
    if (!open_) {
        return Result<std::vector<ArchiveEntry>>::err(ErrorCode::ArchiveError,
                                                      "Archive is not open");
    }
    std::vector<ArchiveEntry> out;
    out.reserve(entries_.size());
    for (const auto& e : entries_) {
        out.push_back(e.meta);
    }
    return Result<std::vector<ArchiveEntry>>::ok(std::move(out));
}

Result<std::vector<ArchiveEntry>> LibArchiveReader::list_image_entries() const {
    std::scoped_lock lock(mutex_);
    if (!open_) {
        return Result<std::vector<ArchiveEntry>>::err(ErrorCode::ArchiveError,
                                                      "Archive is not open");
    }
    std::vector<ArchiveEntry> out;
    for (const auto& e : entries_) {
        if (e.meta.is_image) {
            out.push_back(e.meta);
        }
    }
    return Result<std::vector<ArchiveEntry>>::ok(std::move(out));
}

Result<std::vector<std::uint8_t>> LibArchiveReader::read_entry(std::string_view entry_path) const {
    auto norm_res = normalize_archive_entry_path(entry_path);
    if (!norm_res) {
        return Result<std::vector<std::uint8_t>>::err(norm_res.error());
    }

    std::string raw_path;
    {
        std::scoped_lock lock(mutex_);
        if (!open_) {
            return Result<std::vector<std::uint8_t>>::err(ErrorCode::ArchiveError,
                                                          "Archive is not open");
        }
        const auto it = path_to_index_.find(norm_res.value());
        if (it == path_to_index_.end()) {
            return Result<std::vector<std::uint8_t>>::err(
                ErrorCode::NotFound, "Archive entry not found: " + norm_res.value());
        }
        const auto& indexed = entries_[it->second];
        if (indexed.meta.is_directory) {
            return Result<std::vector<std::uint8_t>>::err(
                ErrorCode::InvalidArgument, "Cannot read directory entry: " + norm_res.value());
        }
        raw_path = indexed.raw_archive_path;
    }

    return extract_raw_path(raw_path);
}

Result<std::vector<std::uint8_t>> LibArchiveReader::read_entry_by_index(std::size_t index) const {
    std::string raw_path;
    {
        std::scoped_lock lock(mutex_);
        if (!open_) {
            return Result<std::vector<std::uint8_t>>::err(ErrorCode::ArchiveError,
                                                          "Archive is not open");
        }
        if (index >= entries_.size()) {
            return Result<std::vector<std::uint8_t>>::err(ErrorCode::NotFound,
                                                          "Archive entry index out of range");
        }
        const auto& indexed = entries_[index];
        if (indexed.meta.is_directory) {
            return Result<std::vector<std::uint8_t>>::err(ErrorCode::InvalidArgument,
                                                          "Cannot read directory entry");
        }
        raw_path = indexed.raw_archive_path;
    }

    return extract_raw_path(raw_path);
}

Result<std::vector<std::uint8_t>> LibArchiveReader::extract_raw_path(
    std::string_view raw_archive_path) const {
    std::scoped_lock lock(mutex_);
    if (!open_) {
        return Result<std::vector<std::uint8_t>>::err(ErrorCode::ArchiveError,
                                                      "Archive is not open");
    }

    auto handle_res = open_libarchive_handle(path_);
    if (!handle_res) {
        return Result<std::vector<std::uint8_t>>::err(handle_res.error());
    }
    ArchivePtr a = std::move(handle_res.value());

    struct archive_entry* entry = nullptr;
    int rc = ARCHIVE_OK;
    while ((rc = archive_read_next_header(a.get(), &entry)) == ARCHIVE_OK) {
        const char* cur_path = archive_entry_pathname(entry);
        if (cur_path != nullptr && raw_archive_path == cur_path) {
            std::vector<std::uint8_t> out;
            if (archive_entry_size_is_set(entry)) {
                const la_int64_t expected = archive_entry_size(entry);
                if (expected > 0) {
                    if (static_cast<std::size_t>(expected) > max_entry_bytes_) {
                        return Result<std::vector<std::uint8_t>>::err(
                            ErrorCode::ArchiveError, "Archive entry exceeds maximum allowed size");
                    }
                    out.reserve(static_cast<std::size_t>(expected));
                }
            }

            std::vector<std::uint8_t> chunk(65536);
            while (true) {
                const la_ssize_t n = archive_read_data(a.get(), chunk.data(), chunk.size());
                if (n < 0) {
                    const char* msg = archive_error_string(a.get());
                    return Result<std::vector<std::uint8_t>>::err(
                        ErrorCode::CorruptedData,
                        "Failed to read archive entry payload: " +
                            (msg != nullptr ? std::string(msg) : "unknown error"));
                }
                if (n == 0) {
                    break;
                }
                if (out.size() + static_cast<std::size_t>(n) > max_entry_bytes_) {
                    return Result<std::vector<std::uint8_t>>::err(
                        ErrorCode::ArchiveError, "Archive entry exceeds maximum allowed size");
                }
                out.insert(out.end(), chunk.begin(), chunk.begin() + n);
            }
            return Result<std::vector<std::uint8_t>>::ok(std::move(out));
        }
        archive_read_data_skip(a.get());
    }

    return Result<std::vector<std::uint8_t>>::err(ErrorCode::NotFound,
                                                  "Entry not found during extraction");
}

}  // namespace wakaru::archive
