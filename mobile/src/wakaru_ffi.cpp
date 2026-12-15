#include "wakaru_ffi.h"

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/db/migration.hpp"
#include "wakaru/db/sqlite_database.hpp"
#include "wakaru/db/sqlite_repositories.hpp"
#include "wakaru/library/cover_extractor.hpp"
#include "wakaru/library/library_scanner.hpp"
#include "wakaru/library/managed_storage.hpp"
#include "wakaru/media/image_decoder.hpp"
#include "wakaru/media/page_prefetcher.hpp"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>

struct WakaruContext {
    std::mutex mutex;
    std::filesystem::path data_dir;

    wakaru::db::SqliteDatabase db;
    std::unique_ptr<wakaru::db::SqliteLibraryRepository> library_repo;
    std::unique_ptr<wakaru::db::SqliteWatchedFolderRepository> watched_repo;
    std::unique_ptr<wakaru::archive::ArchiveFactory> archive_factory;
    std::unique_ptr<wakaru::library::CoverExtractor> cover_extractor;
    std::unique_ptr<wakaru::library::ManagedStorage> managed_storage;
    std::unique_ptr<wakaru::library::LibraryScanner> scanner;
    std::shared_ptr<const wakaru::media::IImageDecoder> decoder;
    std::unique_ptr<wakaru::media::AsyncPagePrefetcher> prefetcher;
};

namespace {

char* duplicate_c_string(const std::string& s) {
    auto* out = static_cast<char*>(std::malloc(s.size() + 1));
    if (!out) return nullptr;
    std::memcpy(out, s.data(), s.size());
    out[s.size()] = '\0';
    return out;
}

}  // namespace

extern "C" {

const char* wakaru_version(void) {
    return "0.1.0";
}

WakaruContext* wakaru_ctx_create(const char* data_dir) {
    if (!data_dir || data_dir[0] == '\0') return nullptr;

    auto ctx = std::make_unique<WakaruContext>();
    ctx->data_dir = std::filesystem::path(data_dir);

    std::error_code ec;
    std::filesystem::create_directories(ctx->data_dir, ec);

    if (!ctx->db.open(ctx->data_dir / "wakaru.db").is_ok()) {
        return nullptr;
    }
    wakaru::db::MigrationRunner migrator(ctx->db);
    wakaru::db::CoreMigrationProvider migrations;
    if (!migrator.migrate(migrations).is_ok()) {
        return nullptr;
    }

    ctx->library_repo = std::make_unique<wakaru::db::SqliteLibraryRepository>(ctx->db);
    ctx->watched_repo = std::make_unique<wakaru::db::SqliteWatchedFolderRepository>(ctx->db);
    ctx->archive_factory = wakaru::archive::ArchiveFactory::create_default();
    ctx->cover_extractor = std::make_unique<wakaru::library::CoverExtractor>(
        *ctx->archive_factory, ctx->data_dir / "covers");
    ctx->managed_storage = std::make_unique<wakaru::library::ManagedStorage>(
        ctx->data_dir / "managed", *ctx->archive_factory);
    ctx->scanner = std::make_unique<wakaru::library::LibraryScanner>(
        *ctx->library_repo, *ctx->watched_repo, *ctx->archive_factory, *ctx->cover_extractor,
        *ctx->managed_storage);

    ctx->decoder = std::make_shared<wakaru::media::NativeImageDecoder>();
    wakaru::media::PrefetchConfig cfg;
    cfg.max_cache_bytes = 128u * 1024u * 1024u;  // Mobile-friendly 128 MB RAM budget
    cfg.prefetch_ahead = 3;
    cfg.prefetch_behind = 1;
    cfg.worker_threads = 2;
    ctx->prefetcher = std::make_unique<wakaru::media::AsyncPagePrefetcher>(ctx->decoder, cfg);

    return ctx.release();
}

void wakaru_ctx_destroy(WakaruContext* ctx) {
    if (!ctx) return;
    if (ctx->prefetcher) {
        ctx->prefetcher->shutdown();
    }
    delete ctx;
}

int wakaru_scan_folder(WakaruContext* ctx, const char* folder_path, int recursive) {
    if (!ctx || !folder_path || folder_path[0] == '\0') return -1;
    std::lock_guard<std::mutex> lk(ctx->mutex);
    auto res = ctx->scanner->scan_watched_folder(folder_path, recursive != 0);
    if (!res) return -1;
    return static_cast<int>(res.value().added);
}

char* wakaru_list_library_json(WakaruContext* ctx) {
    if (!ctx) return nullptr;
    std::lock_guard<std::mutex> lk(ctx->mutex);
    auto list = ctx->library_repo->list_all();
    nlohmann::json arr = nlohmann::json::array();
    if (list.is_ok()) {
        for (const auto& item : list.value()) {
            arr.push_back({
                {"id", item.id},
                {"title", item.title},
                {"mediaType", std::string(wakaru::to_string(item.media_type))},
                {"seriesKey", item.series_key},
                {"pageCount", item.page_count},
                {"coverPath", item.cover_path},
                {"sourcePath", item.source_path},
            });
        }
    }
    return duplicate_c_string(arr.dump());
}

int wakaru_manga_open(WakaruContext* ctx, int64_t item_id) {
    if (!ctx || item_id <= 0) return -1;
    std::lock_guard<std::mutex> lk(ctx->mutex);
    auto found = ctx->library_repo->find_by_id(item_id);
    if (!found || !found.value().has_value()) return -1;
    const auto& item = *found.value();
    const std::string path =
        !item.managed_path.empty() && std::filesystem::exists(item.managed_path)
            ? item.managed_path
            : item.source_path;
    auto arch = ctx->archive_factory->open(path);
    if (!arch) return -1;
    std::shared_ptr<const wakaru::archive::IArchive> shared = std::move(arch.value());
    if (!ctx->prefetcher->set_archive(shared).is_ok()) return -1;
    ctx->prefetcher->prefetch_around(0);
    return static_cast<int>(ctx->prefetcher->page_count());
}

int wakaru_manga_page_count(const WakaruContext* ctx) {
    if (!ctx || !ctx->prefetcher) return 0;
    return static_cast<int>(ctx->prefetcher->page_count());
}

uint8_t* wakaru_manga_render_page_rgba(WakaruContext* ctx,
                                       int page_index,
                                       uint32_t* out_width,
                                       uint32_t* out_height,
                                       size_t* out_size) {
    if (!ctx || !ctx->prefetcher || page_index < 0) return nullptr;
    auto res = ctx->prefetcher->request_page(static_cast<std::size_t>(page_index));
    if (!res || !res.value() || res.value()->empty()) return nullptr;

    const auto& img = *res.value();
    const std::size_t byte_count = img.rgba_pixels.size();
    auto* buf = static_cast<uint8_t*>(std::malloc(byte_count));
    if (!buf) return nullptr;
    std::memcpy(buf, img.rgba_pixels.data(), byte_count);
    if (out_width) *out_width = static_cast<uint32_t>(img.width);
    if (out_height) *out_height = static_cast<uint32_t>(img.height);
    if (out_size) *out_size = byte_count;
    return buf;
}

void wakaru_free_string(char* str) {
    std::free(str);
}

void wakaru_free_bytes(uint8_t* buf) {
    std::free(buf);
}

}  // extern "C"
