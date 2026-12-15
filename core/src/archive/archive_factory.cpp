#include "wakaru/archive/archive_factory.hpp"

#include "wakaru/archive/directory_archive_reader.hpp"
#include "wakaru/archive/libarchive_reader.hpp"
#include "wakaru/core/natural_sort.hpp"

#include <array>
#include <sstream>

namespace wakaru::archive {

bool is_supported_image_extension(std::string_view ext) noexcept {
    const std::string lower = to_lower_ascii(ext);
    return lower == ".jpg" || lower == ".jpeg" || lower == ".png" || lower == ".webp" ||
           lower == ".avif";
}

bool is_supported_archive_extension(std::string_view ext) noexcept {
    const std::string lower = to_lower_ascii(ext);
    return lower == ".zip" || lower == ".cbz" || lower == ".rar" || lower == ".cbr" ||
           lower == ".7z" || lower == ".cb7" || lower == ".tar" || lower == ".cbt";
}

bool is_ignored_archive_path(std::string_view normalized_path) noexcept {
    if (normalized_path.empty()) {
        return true;
    }

    std::size_t pos = 0;
    while (pos < normalized_path.size()) {
        const std::size_t slash = normalized_path.find('/', pos);
        const std::string_view segment =
            (slash == std::string_view::npos) ? normalized_path.substr(pos)
                                              : normalized_path.substr(pos, slash - pos);

        if (segment == "__MACOSX" || segment == ".DS_Store" || segment == "Thumbs.db" ||
            (!segment.empty() && segment.front() == '.')) {
            return true;
        }

        if (slash == std::string_view::npos) {
            break;
        }
        pos = slash + 1;
    }

    return false;
}

Result<std::string> normalize_archive_entry_path(std::string_view raw_path) {
    std::string cleaned;
    cleaned.reserve(raw_path.size());
    for (char c : raw_path) {
        cleaned.push_back(c == '\\' ? '/' : c);
    }

    std::vector<std::string> segments;
    std::size_t pos = 0;
    while (pos <= cleaned.size()) {
        const std::size_t slash = cleaned.find('/', pos);
        const std::string part = (slash == std::string::npos)
                                     ? cleaned.substr(pos)
                                     : cleaned.substr(pos, slash - pos);
        if (part == "..") {
            return Result<std::string>::err(ErrorCode::InvalidArgument,
                                            "Archive path contains parent traversal: " +
                                                std::string(raw_path));
        }
        if (!part.empty() && part != ".") {
            segments.push_back(part);
        }
        if (slash == std::string::npos) {
            break;
        }
        pos = slash + 1;
    }

    std::ostringstream oss;
    for (std::size_t i = 0; i < segments.size(); ++i) {
        if (i > 0) {
            oss << '/';
        }
        oss << segments[i];
    }
    return Result<std::string>::ok(oss.str());
}

std::unique_ptr<ArchiveFactory> ArchiveFactory::create_default() {
    auto factory = std::make_unique<ArchiveFactory>();
    factory->set_directory_creator([]() { return std::make_unique<DirectoryArchiveReader>(); });

    static constexpr std::array<const char*, 8> kArchiveExtensions = {
        ".zip", ".cbz", ".rar", ".cbr", ".7z", ".cb7", ".tar", ".cbt",
    };
    for (const char* ext : kArchiveExtensions) {
        factory->register_extension(ext, []() { return std::make_unique<LibArchiveReader>(); });
    }
    return factory;
}

void ArchiveFactory::register_extension(std::string ext, CreatorFn creator) {
    creators_[to_lower_ascii(ext)] = std::move(creator);
}

void ArchiveFactory::set_directory_creator(CreatorFn creator) {
    directory_creator_ = std::move(creator);
}

bool ArchiveFactory::supports(const std::filesystem::path& path) const {
    std::error_code ec;
    if (std::filesystem::is_directory(path, ec)) {
        return static_cast<bool>(directory_creator_);
    }
    const std::string ext = extension_lower(path);
    return creators_.find(ext) != creators_.end();
}

Result<std::unique_ptr<IArchive>> ArchiveFactory::open(const std::filesystem::path& path) const {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return Result<std::unique_ptr<IArchive>>::err(
            ErrorCode::NotFound, "Archive or directory does not exist: " + path.string());
    }

    std::unique_ptr<IArchive> reader;
    if (std::filesystem::is_directory(path, ec)) {
        if (!directory_creator_) {
            return Result<std::unique_ptr<IArchive>>::err(
                ErrorCode::UnsupportedFormat, "No directory archive reader registered");
        }
        reader = directory_creator_();
    } else {
        const std::string ext = extension_lower(path);
        const auto it = creators_.find(ext);
        if (it == creators_.end()) {
            return Result<std::unique_ptr<IArchive>>::err(
                ErrorCode::UnsupportedFormat, "Unsupported archive format: " + ext);
        }
        reader = it->second();
    }

    auto open_res = reader->open(path);
    if (!open_res) {
        return Result<std::unique_ptr<IArchive>>::err(open_res.error());
    }
    return Result<std::unique_ptr<IArchive>>::ok(std::move(reader));
}

}  // namespace wakaru::archive
