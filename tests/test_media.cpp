#include <catch2/catch_test_macros.hpp>

#include "wakaru/archive/archive_factory.hpp"
#include "wakaru/media/image_decoder.hpp"
#include "wakaru/media/lru_page_cache.hpp"
#include "wakaru/media/page_prefetcher.hpp"

#include <archive.h>
#include <archive_entry.h>
#include <avif/avif.h>
#include <jpeglib.h>
#include <png.h>
#include <webp/encode.h>

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace wakaru;
using namespace wakaru::archive;
using namespace wakaru::media;

namespace {

std::vector<std::uint8_t> make_solid_rgba(std::uint32_t w,
                                          std::uint32_t h,
                                          std::uint8_t r,
                                          std::uint8_t g,
                                          std::uint8_t b,
                                          std::uint8_t a = 255) {
    std::vector<std::uint8_t> buf(static_cast<std::size_t>(w) * h * 4u);
    for (std::size_t i = 0; i < buf.size(); i += 4) {
        buf[i + 0] = r;
        buf[i + 1] = g;
        buf[i + 2] = b;
        buf[i + 3] = a;
    }
    return buf;
}

std::vector<std::uint8_t> encode_png_rgba(std::uint32_t w,
                                          std::uint32_t h,
                                          const std::vector<std::uint8_t>& rgba) {
    std::vector<std::uint8_t> out;
    png_structp png_ptr = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    REQUIRE(png_ptr != nullptr);
    png_infop info_ptr = png_create_info_struct(png_ptr);
    REQUIRE(info_ptr != nullptr);
    REQUIRE(setjmp(png_jmpbuf(png_ptr)) == 0);

    png_set_write_fn(
        png_ptr, &out,
        [](png_structp p, png_bytep data, png_size_t len) {
            auto* vec = static_cast<std::vector<std::uint8_t>*>(png_get_io_ptr(p));
            vec->insert(vec->end(), data, data + len);
        },
        [](png_structp) {});

    png_set_IHDR(png_ptr, info_ptr, w, h, 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
                 PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png_ptr, info_ptr);

    std::vector<png_bytep> rows(h);
    for (std::uint32_t y = 0; y < h; ++y) {
        rows[y] = const_cast<png_bytep>(rgba.data() + static_cast<std::size_t>(y) * w * 4u);
    }
    png_write_image(png_ptr, rows.data());
    png_write_end(png_ptr, nullptr);
    png_destroy_write_struct(&png_ptr, &info_ptr);
    return out;
}

std::vector<std::uint8_t> encode_jpeg_rgb(std::uint32_t w,
                                          std::uint32_t h,
                                          std::uint8_t r,
                                          std::uint8_t g,
                                          std::uint8_t b) {
    jpeg_compress_struct cinfo{};
    jpeg_error_mgr jerr{};
    cinfo.err = jpeg_std_error(&jerr);
    jpeg_create_compress(&cinfo);

    unsigned char* mem_buf = nullptr;
    unsigned long mem_size = 0;
    jpeg_mem_dest(&cinfo, &mem_buf, &mem_size);

    cinfo.image_width = w;
    cinfo.image_height = h;
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, 95, TRUE);
    jpeg_start_compress(&cinfo, TRUE);

    std::vector<std::uint8_t> row(static_cast<std::size_t>(w) * 3u);
    for (std::uint32_t x = 0; x < w; ++x) {
        row[x * 3 + 0] = r;
        row[x * 3 + 1] = g;
        row[x * 3 + 2] = b;
    }
    while (cinfo.next_scanline < cinfo.image_height) {
        JSAMPROW row_ptr = row.data();
        jpeg_write_scanlines(&cinfo, &row_ptr, 1);
    }
    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);

    std::vector<std::uint8_t> out(mem_buf, mem_buf + mem_size);
    std::free(mem_buf);
    return out;
}

std::vector<std::uint8_t> encode_webp_lossless(std::uint32_t w,
                                               std::uint32_t h,
                                               const std::vector<std::uint8_t>& rgba) {
    std::uint8_t* raw = nullptr;
    const std::size_t sz = WebPEncodeLosslessRGBA(rgba.data(), static_cast<int>(w),
                                                  static_cast<int>(h), static_cast<int>(w * 4u),
                                                  &raw);
    REQUIRE(sz > 0);
    REQUIRE(raw != nullptr);
    std::vector<std::uint8_t> out(raw, raw + sz);
    WebPFree(raw);
    return out;
}

std::vector<std::uint8_t> encode_avif_rgba(std::uint32_t w,
                                           std::uint32_t h,
                                           const std::vector<std::uint8_t>& rgba) {
    avifImage* img = avifImageCreate(w, h, 8, AVIF_PIXEL_FORMAT_YUV444);
    REQUIRE(img != nullptr);
    avifRGBImage rgb{};
    avifRGBImageSetDefaults(&rgb, img);
    rgb.format = AVIF_RGB_FORMAT_RGBA;
    rgb.pixels = const_cast<std::uint8_t*>(rgba.data());
    rgb.rowBytes = w * 4u;
    REQUIRE(avifImageRGBToYUV(img, &rgb) == AVIF_RESULT_OK);

    avifEncoder* enc = avifEncoderCreate();
    REQUIRE(enc != nullptr);
    enc->speed = 10;
    avifRWData raw = AVIF_DATA_EMPTY;
    const avifResult res = avifEncoderWrite(enc, img, &raw);
    avifEncoderDestroy(enc);
    avifImageDestroy(img);
    REQUIRE(res == AVIF_RESULT_OK);

    std::vector<std::uint8_t> out(raw.data, raw.data + raw.size);
    avifRWDataFree(&raw);
    return out;
}

void create_cbz_bytes(
    const std::filesystem::path& output_path,
    const std::vector<std::pair<std::string, std::vector<std::uint8_t>>>& files) {
    if (output_path.has_parent_path()) {
        std::filesystem::create_directories(output_path.parent_path());
    }
    struct archive* a = archive_write_new();
    REQUIRE(a != nullptr);
    REQUIRE(archive_write_set_format_zip(a) == ARCHIVE_OK);
    REQUIRE(archive_write_open_filename(a, output_path.string().c_str()) == ARCHIVE_OK);

    for (const auto& [name, content] : files) {
        struct archive_entry* entry = archive_entry_new();
        archive_entry_set_pathname(entry, name.c_str());
        archive_entry_set_size(entry, static_cast<la_int64_t>(content.size()));
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        REQUIRE(archive_write_header(a, entry) == ARCHIVE_OK);
        if (!content.empty()) {
            REQUIRE(archive_write_data(a, content.data(), content.size()) ==
                    static_cast<la_ssize_t>(content.size()));
        }
        archive_entry_free(entry);
    }

    REQUIRE(archive_write_close(a) == ARCHIVE_OK);
    REQUIRE(archive_write_free(a) == ARCHIVE_OK);
}

class CountingDecoder final : public IImageDecoder {
public:
    bool can_decode(std::span<const std::uint8_t> bytes) const noexcept override {
        return inner_.can_decode(bytes);
    }

    Result<DecodedImage> decode(std::span<const std::uint8_t> encoded_bytes) const override {
        decode_calls_.fetch_add(1, std::memory_order_relaxed);
        return inner_.decode(encoded_bytes);
    }

    int decode_calls() const noexcept {
        return decode_calls_.load(std::memory_order_relaxed);
    }

private:
    NativeImageDecoder inner_;
    mutable std::atomic<int> decode_calls_{0};
};

}  // namespace

TEST_CASE("NativeImageDecoder decodes PNG, JPEG, WebP, and AVIF to RGBA8888", "[media][decoder]") {
    NativeImageDecoder decoder;
    const auto solid = make_solid_rgba(16, 12, 40, 120, 200, 255);

    // PNG
    {
        const auto png_bytes = encode_png_rgba(16, 12, solid);
        REQUIRE(decoder.can_decode(png_bytes));
        auto decoded = decoder.decode(png_bytes);
        REQUIRE(decoded.is_ok());
        REQUIRE(decoded.value().width == 16);
        REQUIRE(decoded.value().height == 12);
        REQUIRE(decoded.value().stride == 64);
        REQUIRE(decoded.value().rgba_pixels[0] == 40);
        REQUIRE(decoded.value().rgba_pixels[1] == 120);
        REQUIRE(decoded.value().rgba_pixels[2] == 200);
        REQUIRE(decoded.value().rgba_pixels[3] == 255);
    }

    // JPEG
    {
        const auto jpg_bytes = encode_jpeg_rgb(16, 12, 200, 80, 40);
        REQUIRE(decoder.can_decode(jpg_bytes));
        auto decoded = decoder.decode(jpg_bytes);
        REQUIRE(decoded.is_ok());
        REQUIRE(decoded.value().width == 16);
        REQUIRE(decoded.value().height == 12);
        REQUIRE(std::abs(static_cast<int>(decoded.value().rgba_pixels[0]) - 200) <= 6);
        REQUIRE(std::abs(static_cast<int>(decoded.value().rgba_pixels[1]) - 80) <= 6);
        REQUIRE(std::abs(static_cast<int>(decoded.value().rgba_pixels[2]) - 40) <= 6);
        REQUIRE(decoded.value().rgba_pixels[3] == 255);
    }

    // WebP
    {
        const auto webp_bytes = encode_webp_lossless(16, 12, solid);
        REQUIRE(decoder.can_decode(webp_bytes));
        auto decoded = decoder.decode(webp_bytes);
        REQUIRE(decoded.is_ok());
        REQUIRE(decoded.value().width == 16);
        REQUIRE(decoded.value().height == 12);
        REQUIRE(decoded.value().rgba_pixels[0] == 40);
        REQUIRE(decoded.value().rgba_pixels[1] == 120);
        REQUIRE(decoded.value().rgba_pixels[2] == 200);
    }

    // AVIF
    {
        const auto avif_bytes = encode_avif_rgba(16, 12, solid);
        REQUIRE(decoder.can_decode(avif_bytes));
        auto decoded = decoder.decode(avif_bytes);
        REQUIRE(decoded.is_ok());
        REQUIRE(decoded.value().width == 16);
        REQUIRE(decoded.value().height == 12);
        REQUIRE(std::abs(static_cast<int>(decoded.value().rgba_pixels[0]) - 40) <= 8);
        REQUIRE(std::abs(static_cast<int>(decoded.value().rgba_pixels[1]) - 120) <= 8);
        REQUIRE(std::abs(static_cast<int>(decoded.value().rgba_pixels[2]) - 200) <= 8);
    }

    // Corrupted / unsupported inputs fail cleanly.
    const std::vector<std::uint8_t> junk = {'B', 'A', 'D', '!', 0, 1, 2, 3};
    REQUIRE_FALSE(decoder.can_decode(junk));
    REQUIRE(decoder.decode(junk).error().code == ErrorCode::UnsupportedFormat);
    REQUIRE(decoder.decode({}).error().code == ErrorCode::InvalidArgument);
}

TEST_CASE("LruPageCache enforces memory limit, LRU eviction order, and thread safety",
          "[media][lru]") {
    auto make_img = [](std::uint32_t w, std::uint32_t h) {
        auto img = std::make_shared<DecodedImage>();
        img->width = w;
        img->height = h;
        img->stride = w * 4u;
        img->rgba_pixels.assign(static_cast<std::size_t>(img->stride) * h, 0xAA);
        return img;
    };

    // Each 10x10 image = 400 bytes. Cap at 1000 bytes => max 2 images fit.
    LruPageCache cache(1000);
    REQUIRE(cache.put({"book", 0}, make_img(10, 10)));
    REQUIRE(cache.put({"book", 1}, make_img(10, 10)));
    REQUIRE(cache.stats().entry_count == 2);
    REQUIRE(cache.stats().bytes_used == 800);

    // Access page 0 so page 1 becomes LRU.
    REQUIRE(cache.get({"book", 0}) != nullptr);

    // Insert page 2 => must evict page 1, keeping 0 and 2.
    REQUIRE(cache.put({"book", 2}, make_img(10, 10)));
    REQUIRE(cache.contains({"book", 0}));
    REQUIRE_FALSE(cache.contains({"book", 1}));
    REQUIRE(cache.contains({"book", 2}));
    REQUIRE(cache.stats().bytes_used <= 1000);
    REQUIRE(cache.stats().evictions == 1);

    // Oversized image > max_bytes is rejected cleanly without breaking invariant.
    REQUIRE_FALSE(cache.put({"book", 99}, make_img(50, 50)));
    REQUIRE(cache.stats().bytes_used <= 1000);

    // Concurrent reads and writes remain safe and preserve memory bound.
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&, t]() {
            for (std::size_t i = 0; i < 50; ++i) {
                cache.put({"concurrent", static_cast<std::size_t>(t * 100) + i}, make_img(10, 10));
                (void)cache.get({"concurrent", static_cast<std::size_t>(t * 100) + (i % 3)});
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    REQUIRE(cache.stats().bytes_used <= 1000);
}

TEST_CASE("AsyncPagePrefetcher decodes asynchronously and prefetches next 3-5 pages",
          "[media][prefetch]") {
    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_prefetch";
    std::filesystem::remove_all(temp_dir);
    const auto cbz_path = temp_dir / "chapter.cbz";

    // Build 8 real pages (each 20x20 RGBA = 1600 bytes).
    std::vector<std::pair<std::string, std::vector<std::uint8_t>>> pages;
    for (int i = 0; i < 8; ++i) {
        const auto rgba = make_solid_rgba(20, 20, static_cast<std::uint8_t>(i * 30), 100, 150);
        if (i % 3 == 0) {
            pages.emplace_back("page_" + std::to_string(i + 1) + ".png", encode_png_rgba(20, 20, rgba));
        } else if (i % 3 == 1) {
            pages.emplace_back("page_" + std::to_string(i + 1) + ".jpg",
                               encode_jpeg_rgb(20, 20, static_cast<std::uint8_t>(i * 30), 100, 150));
        } else {
            pages.emplace_back("page_" + std::to_string(i + 1) + ".webp",
                               encode_webp_lossless(20, 20, rgba));
        }
    }
    create_cbz_bytes(cbz_path, pages);

    const auto factory = ArchiveFactory::create_default();
    auto opened = factory->open(cbz_path);
    REQUIRE(opened.is_ok());
    std::shared_ptr<const IArchive> archive = std::move(opened.value());

    auto decoder = std::make_shared<CountingDecoder>();
    PrefetchConfig cfg;
    cfg.max_cache_bytes = 64u * 1024u;  // Plenty for all pages in this test
    cfg.prefetch_ahead = 4;             // Next 4 pages (within 3-5)
    cfg.prefetch_behind = 1;
    cfg.worker_threads = 2;

    AsyncPagePrefetcher prefetcher(decoder, cfg);
    REQUIRE(prefetcher.set_archive(archive).is_ok());
    REQUIRE(prefetcher.page_count() == 8);

    // Request page 0 => automatically prefetches pages 1, 2, 3, 4 asynchronously.
    auto p0 = prefetcher.request_page(0);
    REQUIRE(p0.is_ok());
    REQUIRE(p0.value()->width == 20);
    REQUIRE(p0.value()->height == 20);

    prefetcher.wait_idle();

    for (std::size_t idx = 0; idx <= 4; ++idx) {
        REQUIRE(prefetcher.try_get_cached(idx) != nullptr);
    }
    REQUIRE(prefetcher.try_get_cached(5) == nullptr);
    REQUIRE(decoder->decode_calls() == 5);

    // Subsequent requests for prefetched pages 1..3 must hit cache immediately (no extra decode for 1..4).
    const int calls_before = decoder->decode_calls();
    auto p1 = prefetcher.request_page(1);
    REQUIRE(p1.is_ok());
    REQUIRE(p1.value()->width == 20);
    prefetcher.wait_idle();
    // Moving to page 1 only newly prefetches page 5 (1 new decode).
    REQUIRE(decoder->decode_calls() == calls_before + 1);
    REQUIRE(prefetcher.try_get_cached(5) != nullptr);

    // Out-of-bounds page returns NotFound.
    REQUIRE(prefetcher.request_page(99).error().code == ErrorCode::NotFound);

    prefetcher.shutdown();
    std::filesystem::remove_all(temp_dir);
}
