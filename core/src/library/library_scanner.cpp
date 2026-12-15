#include "wakaru/library/library_scanner.hpp"

#include "wakaru/archive/archive_interface.hpp"
#include "wakaru/core/hash_utils.hpp"
#include "wakaru/core/natural_sort.hpp"

#include <nlohmann/json.hpp>

#include <unordered_set>

namespace wakaru::library {

namespace {

bool is_hidden_entry(const std::filesystem::path& p) {
    const std::string name = p.filename().string();
    return !name.empty() && name.front() == '.';
}

bool directory_has_direct_images(const std::filesystem::path& dir) {
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file(ec) && !is_hidden_entry(entry.path()) &&
            archive::is_supported_image_extension(extension_lower(entry.path()))) {
            return true;
        }
    }
    return false;
}

std::int64_t get_mtime_seconds(const std::filesystem::path& path) {
    std::error_code ec;
    const auto ft = std::filesystem::last_write_time(path, ec);
    if (ec) {
        return 0;
    }
    return std::chrono::duration_cast<std::chrono::seconds>(ft.time_since_epoch()).count();
}

bool is_path_within(const std::filesystem::path& candidate, const std::filesystem::path& root) {
    const std::string root_str = root.generic_string();
    const std::string cand_str = candidate.generic_string();
    if (cand_str == root_str) {
        return true;
    }
    if (cand_str.size() <= root_str.size()) {
        return false;
    }
    if (cand_str.compare(0, root_str.size(), root_str) != 0) {
        return false;
    }
    return root_str.back() == '/' || cand_str[root_str.size()] == '/';
}

std::string derive_series_key(const std::filesystem::path& item_path,
                              const std::filesystem::path& root_folder) {
    std::error_code ec;
    const auto rel = std::filesystem::relative(item_path, root_folder, ec);
    if (!ec && rel.has_parent_path() && !rel.parent_path().empty() && rel.parent_path() != ".") {
        return to_lower_ascii(rel.begin()->string());
    }
    if (std::filesystem::is_directory(item_path, ec)) {
        return to_lower_ascii(item_path.filename().string());
    }
    return to_lower_ascii(item_path.stem().string());
}

}  // namespace

MediaType classify_file_media_type(const std::filesystem::path& path) {
    const std::string ext = extension_lower(path);
    if (archive::is_supported_archive_extension(ext)) {
        return MediaType::Manga;
    }
    if (ext == ".epub" || ext == ".txt" || ext == ".md") {
        return MediaType::Book;
    }
    if (ext == ".pdf" || ext == ".docx") {
        return MediaType::Document;
    }
    if (ext == ".mp3" || ext == ".m4b" || ext == ".flac" || ext == ".ogg" || ext == ".opus") {
        return MediaType::Audiobook;
    }
    return MediaType::Unknown;
}

bool is_supported_media_file(const std::filesystem::path& path) {
    return classify_file_media_type(path) != MediaType::Unknown;
}

LibraryScanner::LibraryScanner(db::ILibraryRepository& library_repo,
                               db::IWatchedFolderRepository& watched_repo,
                               const archive::IArchiveFactory& archive_factory,
                               ICoverExtractor& cover_extractor,
                               IManagedStorage& managed_storage)
    : library_repo_(library_repo),
      watched_repo_(watched_repo),
      archive_factory_(archive_factory),
      cover_extractor_(cover_extractor),
      managed_storage_(managed_storage) {}

Result<LibraryItem> LibraryScanner::build_watched_item(const std::filesystem::path& item_path,
                                                       MediaType media_type,
                                                       const std::filesystem::path& root_folder) {
    std::error_code ec;
    LibraryItem item;
    item.source_path = item_path.string();
    item.storage_mode = StorageMode::Watched;
    item.media_type = media_type;
    item.series_key = derive_series_key(item_path, root_folder);
    item.source_mtime = get_mtime_seconds(item_path);

    if (std::filesystem::is_directory(item_path, ec)) {
        item.title = item_path.filename().string();
        if (archive_factory_.supports(item_path)) {
            auto opened = archive_factory_.open(item_path);
            if (opened.is_ok()) {
                auto imgs = opened.value()->list_image_entries();
                if (imgs.is_ok()) {
                    item.page_count = static_cast<std::int32_t>(imgs.value().size());
                    item.chapter_count = imgs.value().empty() ? 0 : 1;
                    std::int64_t total_sz = 0;
                    for (const auto& img : imgs.value()) {
                        total_sz += static_cast<std::int64_t>(img.uncompressed_size);
                    }
                    item.file_size = total_sz;
                }
            }
        }
        item.content_hash = sha256_hex(item.source_path + ":" + std::to_string(item.file_size) +
                                       ":" + std::to_string(item.page_count));
    } else {
        item.title = item_path.stem().string();
        item.file_size = static_cast<std::int64_t>(std::filesystem::file_size(item_path, ec));
        if (auto fp = compute_file_fingerprint(item_path); fp.is_ok()) {
            item.content_hash = fp.value();
        }
        if (media_type == MediaType::Manga && archive_factory_.supports(item_path)) {
            auto opened = archive_factory_.open(item_path);
            if (!opened) {
                return Result<LibraryItem>::err(opened.error());
            }
            auto imgs = opened.value()->list_image_entries();
            if (imgs.is_ok()) {
                item.page_count = static_cast<std::int32_t>(imgs.value().size());
                item.chapter_count = imgs.value().empty() ? 0 : 1;
            }
        }
    }

    if (media_type == MediaType::Manga) {
        auto cover_res = cover_extractor_.extract_cover(item_path, item.source_path, false);
        if (cover_res.is_ok()) {
            item.cover_path = cover_res.value().string();
        }
    }

    return Result<LibraryItem>::ok(std::move(item));
}

Result<ScanReport> LibraryScanner::scan_watched_folder(const std::filesystem::path& folder,
                                                       bool recursive) {
    std::error_code ec;
    if (!std::filesystem::is_directory(folder, ec)) {
        return Result<ScanReport>::err(ErrorCode::NotFound,
                                       "Folder does not exist: " + folder.string());
    }

    const auto canonical_root = std::filesystem::weakly_canonical(folder, ec);
    const auto& root = ec ? folder : canonical_root;

    WatchedFolder wf;
    wf.path = root.string();
    wf.recursive = recursive;
    wf.enabled = true;
    if (auto r = watched_repo_.upsert(wf); !r) {
        return Result<ScanReport>::err(r.error());
    }

    // Collect candidates: media files and image-containing directories.
    std::vector<std::pair<std::filesystem::path, MediaType>> candidates;

    auto process_dir = [&](const std::filesystem::path& dir, auto& self_ref) -> void {
        if (dir != root && directory_has_direct_images(dir)) {
            candidates.emplace_back(dir, MediaType::Manga);
            return;
        }

        std::error_code iter_ec;
        for (const auto& entry : std::filesystem::directory_iterator(
                 dir, std::filesystem::directory_options::skip_permission_denied, iter_ec)) {
            if (is_hidden_entry(entry.path())) {
                continue;
            }
            std::error_code st_ec;
            if (entry.is_directory(st_ec) && !st_ec) {
                if (recursive) {
                    self_ref(entry.path(), self_ref);
                } else if (directory_has_direct_images(entry.path())) {
                    candidates.emplace_back(entry.path(), MediaType::Manga);
                }
            } else if (entry.is_regular_file(st_ec) && !st_ec) {
                const MediaType mt = classify_file_media_type(entry.path());
                if (mt != MediaType::Unknown) {
                    candidates.emplace_back(entry.path(), mt);
                }
            }
        }
    };

    if (directory_has_direct_images(root)) {
        candidates.emplace_back(root, MediaType::Manga);
    } else {
        process_dir(root, process_dir);
    }

    ScanReport report;
    std::unordered_set<std::string> seen_paths;

    for (const auto& [cand_path, media_type] : candidates) {
        const auto canon_cand = std::filesystem::weakly_canonical(cand_path, ec);
        const auto& resolved = ec ? cand_path : canon_cand;
        const std::string src_str = resolved.string();
        seen_paths.insert(src_str);

        auto existing_res = library_repo_.find_by_source_path(src_str);
        if (!existing_res) {
            report.errors.push_back(existing_res.error().message);
            continue;
        }

        const bool existed = existing_res.value().has_value();
        if (existed) {
            const auto& existing = *existing_res.value();
            const std::int64_t cur_mtime = get_mtime_seconds(resolved);
            std::int64_t cur_size = existing.file_size;
            if (std::filesystem::is_regular_file(resolved, ec)) {
                cur_size = static_cast<std::int64_t>(std::filesystem::file_size(resolved, ec));
            }
            if (existing.source_mtime == cur_mtime && existing.file_size == cur_size &&
                !std::filesystem::is_directory(resolved, ec)) {
                ++report.skipped;
                continue;
            }
        }

        auto item_res = build_watched_item(resolved, media_type, root);
        if (!item_res) {
            report.errors.push_back(src_str + ": " + item_res.error().message);
            continue;
        }

        if (existed && !existing_res.value()->cover_path.empty()) {
            // Preserve custom cover if already set.
            item_res.value().cover_path = existing_res.value()->cover_path;
        }

        auto saved = library_repo_.upsert(std::move(item_res.value()));
        if (!saved) {
            report.errors.push_back(src_str + ": " + saved.error().message);
            continue;
        }

        if (existed) {
            ++report.updated;
        } else {
            ++report.added;
        }
    }

    // Prune deleted watched items that belonged to this root folder.
    auto all_items = library_repo_.list_all();
    if (all_items.is_ok()) {
        for (const auto& existing : all_items.value()) {
            if (existing.storage_mode != StorageMode::Watched) {
                continue;
            }
            if (!is_path_within(std::filesystem::path(existing.source_path), root)) {
                continue;
            }
            if (seen_paths.find(existing.source_path) == seen_paths.end()) {
                auto del = library_repo_.remove(existing.id);
                if (del.is_ok() && del.value()) {
                    ++report.removed;
                }
            }
        }
    }

    (void)watched_repo_.mark_scanned(root.string(), current_unix_timestamp());
    return Result<ScanReport>::ok(std::move(report));
}

Result<ScanReport> LibraryScanner::scan_all_watched_folders() {
    auto folders_res = watched_repo_.list_enabled();
    if (!folders_res) {
        return Result<ScanReport>::err(folders_res.error());
    }

    ScanReport total;
    for (const auto& folder : folders_res.value()) {
        auto sub = scan_watched_folder(folder.path, folder.recursive);
        if (!sub) {
            total.errors.push_back(folder.path + ": " + sub.error().message);
            continue;
        }
        total.added += sub.value().added;
        total.updated += sub.value().updated;
        total.skipped += sub.value().skipped;
        total.removed += sub.value().removed;
        total.errors.insert(total.errors.end(), sub.value().errors.begin(),
                            sub.value().errors.end());
    }
    return Result<ScanReport>::ok(std::move(total));
}

Result<LibraryItem> LibraryScanner::import_manual_item(const std::filesystem::path& source_path,
                                                       ImportMode mode) {
    std::error_code ec;
    if (!std::filesystem::exists(source_path, ec)) {
        return Result<LibraryItem>::err(ErrorCode::NotFound,
                                        "Manual import path not found: " + source_path.string());
    }

    const auto canonical = std::filesystem::weakly_canonical(source_path, ec);
    const auto& resolved = ec ? source_path : canonical;

    MediaType media_type = MediaType::Unknown;
    if (std::filesystem::is_directory(resolved, ec)) {
        media_type = MediaType::Manga;
    } else {
        media_type = classify_file_media_type(resolved);
    }

    if (media_type == MediaType::Unknown) {
        return Result<LibraryItem>::err(ErrorCode::UnsupportedFormat,
                                        "Unsupported media format: " + resolved.string());
    }

    auto imported = managed_storage_.import_item(resolved, media_type, mode);
    if (!imported) {
        return Result<LibraryItem>::err(imported.error());
    }

    LibraryItem item;
    item.title = std::filesystem::is_directory(resolved, ec) ? resolved.filename().string()
                                                             : resolved.stem().string();
    item.source_path = resolved.string();
    item.managed_path = imported.value().managed_path.string();
    item.storage_mode = StorageMode::Managed;
    item.media_type = media_type;
    item.series_key = to_lower_ascii(item.title);
    item.chapter_count = imported.value().chapter_count;
    item.page_count = imported.value().page_count;
    item.file_size = imported.value().file_size;
    item.source_mtime = get_mtime_seconds(resolved);
    item.content_hash = imported.value().content_hash;

    nlohmann::json meta = {
        {"index_path", imported.value().index_path.string()},
        {"item_key", imported.value().item_key},
        {"used_hardlink", imported.value().used_hardlink},
        {"used_copy", imported.value().used_copy},
    };
    item.metadata_json = meta.dump();

    if (media_type == MediaType::Manga) {
        auto cover = cover_extractor_.extract_cover(imported.value().managed_path,
                                                    imported.value().item_key, false);
        if (cover.is_ok()) {
            item.cover_path = cover.value().string();
        }
    }

    return library_repo_.upsert(std::move(item));
}

}  // namespace wakaru::library
