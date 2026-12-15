#include "wakaru/library/cover_extractor.hpp"

#include "wakaru/archive/archive_interface.hpp"
#include "wakaru/core/hash_utils.hpp"
#include "wakaru/core/natural_sort.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <vector>

namespace wakaru::library {

namespace {

constexpr std::array<const char*, 5> kImageExts = {".jpg", ".jpeg", ".png", ".webp", ".avif"};

Result<void> write_bytes_atomic(const std::filesystem::path& target,
                                const std::vector<std::uint8_t>& bytes) {
    std::error_code ec;
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
        if (ec) {
            return Result<void>::err(ErrorCode::IoError,
                                     "Failed to create cover directory: " + ec.message());
        }
    }

    auto tmp_path = target;
    tmp_path += ".tmp";

    {
        std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
        if (!out) {
            return Result<void>::err(ErrorCode::IoError,
                                     "Failed to open temp cover file: " + tmp_path.string());
        }
        if (!bytes.empty()) {
            out.write(reinterpret_cast<const char*>(bytes.data()),
                      static_cast<std::streamsize>(bytes.size()));
            if (!out) {
                out.close();
                std::filesystem::remove(tmp_path, ec);
                return Result<void>::err(ErrorCode::IoError,
                                         "Failed to write cover bytes: " + tmp_path.string());
            }
        }
    }

    std::filesystem::rename(tmp_path, target, ec);
    if (ec) {
        std::filesystem::remove(tmp_path, ec);
        return Result<void>::err(ErrorCode::IoError,
                                 "Failed to finalize cover file: " + ec.message());
    }
    return Result<void>::ok();
}

Result<std::pair<std::string, std::vector<std::uint8_t>>> extract_first_image_from_archive(
    const archive::IArchiveFactory& factory,
    const std::filesystem::path& path) {
    auto opened = factory.open(path);
    if (!opened) {
        return Result<std::pair<std::string, std::vector<std::uint8_t>>>::err(opened.error());
    }

    auto images = opened.value()->list_image_entries();
    if (!images) {
        return Result<std::pair<std::string, std::vector<std::uint8_t>>>::err(images.error());
    }
    if (images.value().empty()) {
        return Result<std::pair<std::string, std::vector<std::uint8_t>>>::err(
            ErrorCode::NotFound, "No images found inside: " + path.string());
    }

    const auto& first = images.value().front();
    auto bytes = opened.value()->read_entry_by_index(first.index);
    if (!bytes) {
        return Result<std::pair<std::string, std::vector<std::uint8_t>>>::err(bytes.error());
    }

    std::string ext = extension_lower(std::filesystem::path(first.path));
    if (!archive::is_supported_image_extension(ext)) {
        ext = ".jpg";
    }
    return Result<std::pair<std::string, std::vector<std::uint8_t>>>::ok(
        {std::move(ext), std::move(bytes.value())});
}

}  // namespace

CoverExtractor::CoverExtractor(const archive::IArchiveFactory& archive_factory,
                               std::filesystem::path cover_cache_dir)
    : archive_factory_(archive_factory), cover_cache_dir_(std::move(cover_cache_dir)) {}

std::string CoverExtractor::cache_stem(std::string_view item_key) const {
    return sha256_hex(item_key).substr(0, 24);
}

void CoverExtractor::remove_existing_covers(std::string_view stem) const {
    std::error_code ec;
    for (const char* ext : kImageExts) {
        const auto candidate = cover_cache_dir_ / (std::string(stem) + ext);
        if (std::filesystem::exists(candidate, ec)) {
            std::filesystem::remove(candidate, ec);
        }
    }
}

std::optional<std::filesystem::path> CoverExtractor::find_cached_cover(
    std::string_view item_key) const {
    const std::string stem = cache_stem(item_key);
    std::error_code ec;
    for (const char* ext : kImageExts) {
        const auto candidate = cover_cache_dir_ / (stem + ext);
        if (std::filesystem::is_regular_file(candidate, ec)) {
            return candidate;
        }
    }
    return std::nullopt;
}

Result<std::filesystem::path> CoverExtractor::extract_cover(const std::filesystem::path& item_path,
                                                            std::string_view item_key,
                                                            bool force) {
    if (item_key.empty()) {
        return Result<std::filesystem::path>::err(ErrorCode::InvalidArgument,
                                                  "item_key cannot be empty");
    }

    if (!force) {
        if (auto existing = find_cached_cover(item_key); existing.has_value()) {
            return Result<std::filesystem::path>::ok(std::move(*existing));
        }
    }

    std::error_code ec;
    if (!std::filesystem::exists(item_path, ec)) {
        return Result<std::filesystem::path>::err(ErrorCode::NotFound,
                                                  "Item path does not exist: " + item_path.string());
    }

    const std::string stem = cache_stem(item_key);

    // Case 1: item_path itself is an image.
    if (std::filesystem::is_regular_file(item_path, ec) &&
        archive::is_supported_image_extension(extension_lower(item_path))) {
        return set_custom_cover(item_key, item_path);
    }

    // Case 2: item_path is a supported archive file.
    if (std::filesystem::is_regular_file(item_path, ec)) {
        if (!archive_factory_.supports(item_path)) {
            return Result<std::filesystem::path>::err(
                ErrorCode::UnsupportedFormat,
                "Cover extraction not supported for file: " + item_path.string());
        }
        auto extracted = extract_first_image_from_archive(archive_factory_, item_path);
        if (!extracted) {
            return Result<std::filesystem::path>::err(extracted.error());
        }
        remove_existing_covers(stem);
        const auto out_path = cover_cache_dir_ / (stem + extracted.value().first);
        if (auto w = write_bytes_atomic(out_path, extracted.value().second); !w) {
            return Result<std::filesystem::path>::err(w.error());
        }
        return Result<std::filesystem::path>::ok(out_path);
    }

    // Case 3: item_path is a directory (either direct images or chapter archives).
    if (std::filesystem::is_directory(item_path, ec)) {
        auto direct = extract_first_image_from_archive(archive_factory_, item_path);
        if (direct.is_ok()) {
            remove_existing_covers(stem);
            const auto out_path = cover_cache_dir_ / (stem + direct.value().first);
            if (auto w = write_bytes_atomic(out_path, direct.value().second); !w) {
                return Result<std::filesystem::path>::err(w.error());
            }
            return Result<std::filesystem::path>::ok(out_path);
        }

        // Fall back to searching for naturally-sorted chapter archives inside the directory.
        std::vector<std::filesystem::path> child_archives;
        for (const auto& entry : std::filesystem::directory_iterator(item_path, ec)) {
            if (entry.is_regular_file(ec) && archive_factory_.supports(entry.path())) {
                child_archives.push_back(entry.path());
            }
        }
        std::sort(child_archives.begin(), child_archives.end(),
                  [](const std::filesystem::path& a, const std::filesystem::path& b) {
                      return natural_less(a.filename().string(), b.filename().string());
                  });

        for (const auto& archive_path : child_archives) {
            auto extracted = extract_first_image_from_archive(archive_factory_, archive_path);
            if (extracted.is_ok()) {
                remove_existing_covers(stem);
                const auto out_path = cover_cache_dir_ / (stem + extracted.value().first);
                if (auto w = write_bytes_atomic(out_path, extracted.value().second); !w) {
                    return Result<std::filesystem::path>::err(w.error());
                }
                return Result<std::filesystem::path>::ok(out_path);
            }
        }

        return Result<std::filesystem::path>::err(
            ErrorCode::NotFound, "No cover image found in directory: " + item_path.string());
    }

    return Result<std::filesystem::path>::err(ErrorCode::UnsupportedFormat,
                                              "Unsupported item path: " + item_path.string());
}

Result<std::filesystem::path> CoverExtractor::set_custom_cover(
    std::string_view item_key,
    const std::filesystem::path& image_path) {
    if (item_key.empty()) {
        return Result<std::filesystem::path>::err(ErrorCode::InvalidArgument,
                                                  "item_key cannot be empty");
    }

    std::error_code ec;
    if (!std::filesystem::is_regular_file(image_path, ec)) {
        return Result<std::filesystem::path>::err(
            ErrorCode::NotFound, "Custom cover image not found: " + image_path.string());
    }

    const std::string ext = extension_lower(image_path);
    if (!archive::is_supported_image_extension(ext)) {
        return Result<std::filesystem::path>::err(ErrorCode::UnsupportedFormat,
                                                  "Unsupported cover image format: " + ext);
    }

    std::ifstream in(image_path, std::ios::binary);
    if (!in) {
        return Result<std::filesystem::path>::err(
            ErrorCode::IoError, "Failed to open cover image: " + image_path.string());
    }

    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    const std::string stem = cache_stem(item_key);
    remove_existing_covers(stem);

    const auto out_path = cover_cache_dir_ / (stem + ext);
    if (auto w = write_bytes_atomic(out_path, bytes); !w) {
        return Result<std::filesystem::path>::err(w.error());
    }
    return Result<std::filesystem::path>::ok(out_path);
}

}  // namespace wakaru::library
