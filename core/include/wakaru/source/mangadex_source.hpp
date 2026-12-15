#pragma once

#include "wakaru/net/http_client.hpp"
#include "wakaru/source/source_interface.hpp"

#include <string>

namespace wakaru::source {

struct MangaDexConfig {
    std::string api_base_url = "https://api.mangadex.org";
    std::string uploads_base_url = "https://uploads.mangadex.org";
    long timeout_ms = 30000;
};

class MangaDexSource final : public ISource {
public:
    MangaDexSource(const net::IHttpClient& http_client, MangaDexConfig config = {});

    [[nodiscard]] std::string_view source_id() const noexcept override { return "mangadex"; }
    [[nodiscard]] std::string_view display_name() const noexcept override { return "MangaDex"; }

    [[nodiscard]] Result<std::vector<SourceManga>> search(
        std::string_view query,
        int limit = 20,
        int offset = 0) const override;

    [[nodiscard]] Result<SourceManga> get_manga(std::string_view manga_id) const override;

    [[nodiscard]] Result<std::vector<SourceChapter>> list_chapters(
        std::string_view manga_id,
        std::string_view language = "en",
        int limit = 100,
        int offset = 0) const override;

    [[nodiscard]] Result<std::vector<SourcePage>> get_chapter_pages(
        std::string_view chapter_id,
        bool data_saver = false) const override;

private:
    const net::IHttpClient& http_client_;
    MangaDexConfig config_;
};

}  // namespace wakaru::source
