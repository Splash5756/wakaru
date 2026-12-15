#pragma once

#include "wakaru/core/result.hpp"

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace wakaru::source {

struct SourceManga {
    std::string id;
    std::string source_id;
    std::string title;
    std::string description;
    std::string status;
    std::string cover_url;
    std::string mal_id;
    std::string anilist_id;
    std::vector<std::string> tags;
};

struct SourceChapter {
    std::string id;
    std::string manga_id;
    std::string volume;
    std::string chapter_number;
    std::string title;
    std::string language;
    std::string scanlation_group;
    std::string published_at;
    int page_count = 0;
};

struct SourcePage {
    std::size_t index = 0;
    std::string image_url;
    std::map<std::string, std::string> headers;
};

class ISource {
public:
    virtual ~ISource() = default;

    [[nodiscard]] virtual std::string_view source_id() const noexcept = 0;
    [[nodiscard]] virtual std::string_view display_name() const noexcept = 0;

    [[nodiscard]] virtual Result<std::vector<SourceManga>> search(
        std::string_view query,
        int limit = 20,
        int offset = 0) const = 0;

    [[nodiscard]] virtual Result<SourceManga> get_manga(std::string_view manga_id) const = 0;

    [[nodiscard]] virtual Result<std::vector<SourceChapter>> list_chapters(
        std::string_view manga_id,
        std::string_view language = "en",
        int limit = 100,
        int offset = 0) const = 0;

    [[nodiscard]] virtual Result<std::vector<SourcePage>> get_chapter_pages(
        std::string_view chapter_id,
        bool data_saver = false) const = 0;
};

// Open/closed registry allowing built-in (MangaDex) and future modular site scrapers.
class SourceRegistry {
public:
    void register_source(std::shared_ptr<ISource> source);
    bool unregister_source(std::string_view source_id);
    [[nodiscard]] std::shared_ptr<ISource> get(std::string_view source_id) const;
    [[nodiscard]] std::vector<std::shared_ptr<ISource>> list_all() const;

private:
    std::unordered_map<std::string, std::shared_ptr<ISource>> sources_;
};

}  // namespace wakaru::source
