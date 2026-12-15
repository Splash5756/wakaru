#pragma once

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#  if defined(WAKARU_FFI_EXPORTS)
#    define WAKARU_FFI_API __declspec(dllexport)
#  else
#    define WAKARU_FFI_API __declspec(dllimport)
#  endif
#else
#  define WAKARU_FFI_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct WakaruContext WakaruContext;

// Returns static semantic version string (e.g. "0.1.0").
WAKARU_FFI_API const char* wakaru_version(void);

// Creates and initializes a Wakaru core context backed by SQLite in data_dir.
// Returns NULL on failure. Must be freed with wakaru_ctx_destroy().
WAKARU_FFI_API WakaruContext* wakaru_ctx_create(const char* data_dir);

// Destroys a context and shuts down background prefetch worker threads cleanly.
WAKARU_FFI_API void wakaru_ctx_destroy(WakaruContext* ctx);

// Scans a local folder into the SQLite library. Returns >= 0 (added count) or -1 on error.
WAKARU_FFI_API int wakaru_scan_folder(WakaruContext* ctx, const char* folder_path, int recursive);

// Returns a heap-allocated UTF-8 JSON array of library items. Free with wakaru_free_string().
WAKARU_FFI_API char* wakaru_list_library_json(WakaruContext* ctx);

// Opens a manga archive/folder by library item_id into the async LRU page prefetcher.
// Returns page count (> 0) on success, or -1 on error.
WAKARU_FFI_API int wakaru_manga_open(WakaruContext* ctx, int64_t item_id);

// Returns page count of the currently opened manga, or 0 if none is open.
WAKARU_FFI_API int wakaru_manga_page_count(const WakaruContext* ctx);

// Renders page_index to RGBA8888 pixels via AsyncPagePrefetcher + LruPageCache.
// Caller owns returned buffer and must free it with wakaru_free_bytes().
WAKARU_FFI_API uint8_t* wakaru_manga_render_page_rgba(WakaruContext* ctx,
                                                      int page_index,
                                                      uint32_t* out_width,
                                                      uint32_t* out_height,
                                                      size_t* out_size);

// Frees strings returned by wakaru_*_json().
WAKARU_FFI_API void wakaru_free_string(char* str);

// Frees byte buffers returned by wakaru_manga_render_page_rgba().
WAKARU_FFI_API void wakaru_free_bytes(uint8_t* buf);

#ifdef __cplusplus
}
#endif
