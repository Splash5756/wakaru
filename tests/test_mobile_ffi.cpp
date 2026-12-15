#include <catch2/catch_test_macros.hpp>

#include "wakaru_ffi.h"

#include <png.h>

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

void write_test_png(const std::filesystem::path& path, int w, int h) {
    FILE* fp = std::fopen(path.string().c_str(), "wb");
    REQUIRE(fp != nullptr);
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    REQUIRE(png != nullptr);
    png_infop info = png_create_info_struct(png);
    REQUIRE(info != nullptr);
    png_init_io(png, fp);
    png_set_IHDR(png, info, static_cast<png_uint_32>(w), static_cast<png_uint_32>(h), 8,
                 PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE,
                 PNG_FILTER_TYPE_BASE);
    png_write_info(png, info);
    std::vector<png_byte> row(static_cast<std::size_t>(w) * 4u, 220);
    for (int y = 0; y < h; ++y) {
        png_write_row(png, row.data());
    }
    png_write_end(png, nullptr);
    png_destroy_write_struct(&png, &info);
    std::fclose(fp);
}

}  // namespace

TEST_CASE("Mobile C FFI creates context, scans manga, lists JSON, and renders RGBA pages",
          "[mobile][ffi]") {
    REQUIRE(std::string(wakaru_version()) == "0.1.0");

    const auto temp_dir = std::filesystem::temp_directory_path() / "wakaru_test_mobile_ffi";
    std::filesystem::remove_all(temp_dir);
    std::filesystem::create_directories(temp_dir / "media" / "chapter_01");
    write_test_png(temp_dir / "media" / "chapter_01" / "01.png", 32, 48);
    write_test_png(temp_dir / "media" / "chapter_01" / "02.png", 32, 48);

    WakaruContext* ctx = wakaru_ctx_create((temp_dir / "data").string().c_str());
    REQUIRE(ctx != nullptr);

    const int added = wakaru_scan_folder(ctx, (temp_dir / "media").string().c_str(), 1);
    REQUIRE(added == 1);

    char* lib_json = wakaru_list_library_json(ctx);
    REQUIRE(lib_json != nullptr);
    const std::string json_str(lib_json);
    wakaru_free_string(lib_json);
    REQUIRE(json_str.find("chapter_01") != std::string::npos);

    const int pages = wakaru_manga_open(ctx, 1);
    REQUIRE(pages == 2);
    REQUIRE(wakaru_manga_page_count(ctx) == 2);

    uint32_t w = 0;
    uint32_t h = 0;
    size_t sz = 0;
    uint8_t* rgba = wakaru_manga_render_page_rgba(ctx, 0, &w, &h, &sz);
    REQUIRE(rgba != nullptr);
    REQUIRE(w == 32);
    REQUIRE(h == 48);
    REQUIRE(sz == 32u * 48u * 4u);
    wakaru_free_bytes(rgba);

    wakaru_ctx_destroy(ctx);
    std::filesystem::remove_all(temp_dir);
}
