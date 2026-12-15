#include "wakaru/library/managed_storage.hpp"

#include "wakaru/core/hash_utils.hpp"
#include "wakaru/core/natural_sort.hpp"

#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>

namespace wakaru::library {

namespace {

Result<void> write_text_atomic(const std::filesystem::path& target, std::string_view text) {
    std::error_code ec;
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
        if (ec) {
            return Result<void>::err(ErrorCode::IoError,
                                     "Failed to create managed storage directory: " + ec.message());
        }
    }

    auto tmp = target;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            return Result<void>::err(ErrorCode::IoError,
                                     "Failed to open temp index file: " + tmp.string());
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!out) {
            out.close();
            std::filesystem::remove(tmp, ec);
            return Result<void>::err(ErrorCode::IoError,
                                     "Failed to write temp index file: " + tmp.string());
        }
    }

    std::filesystem::rename(tmp, target, ec);
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return Result<void>::err(ErrorCode::IoError,
                                 "Failed to finalize index file: " + ec.message());
    }
    return Result<void>::ok();
}

}  // namespace

ManagedStorage::ManagedStorage(std::filesystem::path managed_root,
                               const archive::IArchiveFactory& archive_factory)
    : managed_root_(std::move(managed_root)), archive_factory_(archive_factory) {}

Result<ManagedImportResult> ManagedStorage::import_item(const std::filesystem::path& source_path,
                                                        MediaType media_type,
                                                        ImportMode mode) {
    std::error_code ec;
    if (!std::filesystem::exists(source_path, ec)) {
        return Result<ManagedImportResult>::err(
            ErrorCode::NotFound, "Source path does not exist: " + source_path.string());
    }

    const auto canonical_src = std::filesystem::weakly_canonical(source_path, ec);
    const auto& src = ec ? source_path : canonical_src;

    const auto indexes_dir = managed_root_ / "indexes";
    const auto items_dir = managed_root_ / "items";
    std::filesystem::create_directories(indexes_dir, ec);
    if (ec) {
        return Result<ManagedImportResult>::err(ErrorCode::IoError,
                                                "Failed to create indexes dir: " + ec.message());
    }

    ManagedIndex index;
    index.source_path = src.string();
    index.media_type = media_type;

    ManagedImportResult result;

    if (std::filesystem::is_regular_file(src, ec)) {
        auto fp = compute_file_fingerprint(src);
        if (!fp) {
            return Result<ManagedImportResult>::err(fp.error());
        }
        index.content_hash = fp.value();
        index.item_key = fp.value().substr(0, 24);
        index.file_size = static_cast<std::int64_t>(std::filesystem::file_size(src, ec));

        // Pre-index archive entries for instant opening later.
        if (archive_factory_.supports(src)) {
            auto opened = archive_factory_.open(src);
            if (opened.is_ok()) {
                auto imgs = opened.value()->list_image_entries();
                if (imgs.is_ok()) {
                    index.page_count = static_cast<std::int32_t>(imgs.value().size());
                    index.chapter_count = imgs.value().empty() ? 0 : 1;
                    index.entries.reserve(imgs.value().size());
                    for (const auto& e : imgs.value()) {
                        index.entries.push_back(e.path);
                    }
                }
            }
        }

        const std::string ext = extension_lower(src);
        const auto managed_file = items_dir / (index.item_key + ext);

        if (mode == ImportMode::IndexOnly) {
            index.managed_path = src.string();
        } else if (mode == ImportMode::HardlinkOrIndex) {
            std::filesystem::create_directories(items_dir, ec);
            if (!ec) {
                std::error_code link_ec;
                if (std::filesystem::exists(managed_file, link_ec)) {
                    index.managed_path = managed_file.string();
                    result.used_hardlink = true;
                } else {
                    std::filesystem::create_hard_link(src, managed_file, link_ec);
                    if (!link_ec) {
                        index.managed_path = managed_file.string();
                        result.used_hardlink = true;
                    } else {
                        // Cross-filesystem or unsupported FS: keep zero-space index reference.
                        index.managed_path = src.string();
                    }
                }
            } else {
                index.managed_path = src.string();
            }
        } else {
            std::filesystem::create_directories(items_dir, ec);
            if (ec) {
                return Result<ManagedImportResult>::err(
                    ErrorCode::IoError, "Failed to create items dir: " + ec.message());
            }
            std::filesystem::copy_file(src, managed_file,
                                       std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) {
                return Result<ManagedImportResult>::err(
                    ErrorCode::IoError, "Failed to copy file to managed storage: " + ec.message());
            }
            index.managed_path = managed_file.string();
            result.used_copy = true;
        }
    } else if (std::filesystem::is_directory(src, ec)) {
        std::ostringstream hash_input;
        hash_input << src.string() << '\n';
        std::int64_t total_size = 0;

        if (archive_factory_.supports(src)) {
            auto opened = archive_factory_.open(src);
            if (opened.is_ok()) {
                auto imgs = opened.value()->list_image_entries();
                if (imgs.is_ok()) {
                    index.page_count = static_cast<std::int32_t>(imgs.value().size());
                    index.chapter_count = imgs.value().empty() ? 0 : 1;
                    index.entries.reserve(imgs.value().size());
                    for (const auto& e : imgs.value()) {
                        index.entries.push_back(e.path);
                        total_size += static_cast<std::int64_t>(e.uncompressed_size);
                        hash_input << e.path << ':' << e.uncompressed_size << '\n';
                    }
                }
            }
        }

        index.content_hash = sha256_hex(hash_input.str());
        index.item_key = index.content_hash.substr(0, 24);
        index.file_size = total_size;
        // Directories are indexed in-place without duplicating potentially gigabytes of pages.
        index.managed_path = src.string();
    } else {
        return Result<ManagedImportResult>::err(ErrorCode::InvalidArgument,
                                                "Unsupported source path type: " + src.string());
    }

    const auto index_path = indexes_dir / (index.item_key + ".index.json");
    nlohmann::json j = {
        {"version", 1},
        {"item_key", index.item_key},
        {"source_path", index.source_path},
        {"managed_path", index.managed_path},
        {"media_type", to_string(index.media_type)},
        {"content_hash", index.content_hash},
        {"file_size", index.file_size},
        {"chapter_count", index.chapter_count},
        {"page_count", index.page_count},
        {"entries", index.entries},
    };

    if (auto w = write_text_atomic(index_path, j.dump(2)); !w) {
        return Result<ManagedImportResult>::err(w.error());
    }

    result.item_key = index.item_key;
    result.managed_path = index.managed_path;
    result.index_path = index_path;
    result.content_hash = index.content_hash;
    result.file_size = index.file_size;
    result.chapter_count = index.chapter_count;
    result.page_count = index.page_count;
    return Result<ManagedImportResult>::ok(std::move(result));
}

Result<ManagedIndex> ManagedStorage::load_index(const std::filesystem::path& index_path) const {
    std::ifstream in(index_path);
    if (!in) {
        return Result<ManagedIndex>::err(ErrorCode::NotFound,
                                         "Managed index not found: " + index_path.string());
    }

    nlohmann::json j;
    try {
        in >> j;
    } catch (const std::exception& ex) {
        return Result<ManagedIndex>::err(ErrorCode::CorruptedData,
                                         std::string("Failed to parse managed index: ") +
                                             ex.what());
    }

    ManagedIndex idx;
    idx.item_key = j.value("item_key", std::string{});
    idx.source_path = j.value("source_path", std::string{});
    idx.managed_path = j.value("managed_path", std::string{});
    idx.media_type = media_type_from_string(j.value("media_type", std::string{"unknown"}));
    idx.content_hash = j.value("content_hash", std::string{});
    idx.file_size = j.value("file_size", std::int64_t{0});
    idx.chapter_count = j.value("chapter_count", std::int32_t{0});
    idx.page_count = j.value("page_count", std::int32_t{0});
    if (j.contains("entries") && j["entries"].is_array()) {
        for (const auto& entry : j["entries"]) {
            if (entry.is_string()) {
                idx.entries.push_back(entry.get<std::string>());
            }
        }
    }
    return Result<ManagedIndex>::ok(std::move(idx));
}

Result<void> ManagedStorage::remove_managed(std::string_view item_key) {
    if (item_key.empty()) {
        return Result<void>::err(ErrorCode::InvalidArgument, "item_key cannot be empty");
    }

    std::error_code ec;
    const auto index_path = managed_root_ / "indexes" / (std::string(item_key) + ".index.json");
    if (std::filesystem::exists(index_path, ec)) {
        std::filesystem::remove(index_path, ec);
    }

    const auto items_dir = managed_root_ / "items";
    if (std::filesystem::is_directory(items_dir, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(items_dir, ec)) {
            if (entry.path().stem().string() == item_key) {
                std::filesystem::remove(entry.path(), ec);
            }
        }
    }

    return Result<void>::ok();
}

}  // namespace wakaru::library
