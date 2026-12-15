# Wakaru

**Local-first, high-performance manga, book, document, and audiobook reader & AI translator** built with a modular **C++20** core (`core/`) and a **Qt 6 / QML** interface (`desktop/` + `mobile/`).

---

## Features

- **Unified Local Library**
  - Watches local folders incrementally and supports manual managed imports with automatic cover extraction and natural chapter/page sorting.
  - Supports **Manga** (`.cbz`, `.zip`, `.cbr`, `.rar`, `.cb7`, `.7z`, `.cbt`, `.tar`, image folders), **Books & Documents** (`.pdf`, `.epub`, `.docx`, `.txt`, `.md`), and **Audiobooks** (`.mp3`, `.m4b`, `.flac`, `.ogg`, `.opus`).
  - Series management (rename, custom cover, chapter ordering, page editor, merge/delete), **MangaDex** source integration, **Web image extractor**, and **MAL / AniList** tracker updates.
- **High-Performance Manga Reader**
  - Asynchronous background image decoding (`libpng`, `libjpeg`, `libwebp`, `libavif`) with a thread-safe **LRU RAM Prefetch Cache** (`AsyncPagePrefetcher` -> `QQuickImageProvider`).
  - Reading modes: **Single Page**, **Double Page (RTL / LTR)**, and **Vertical Continuous (Webtoon)** with fast mouse-wheel scrolling, zoom/pan, and fit modes.
- **Modular AI Translation & Baked Export**
  - Direct API key support for **OpenAI-compatible** (`ChatGPT` / custom base URL) and **Gemini** models with dynamic `/models` discovery — no cloud account or OAuth required.
  - Encrypted local credential vault (`AES-256-GCM` + `PBKDF2-HMAC-SHA256`) + **SQLite translation cache** + automatic **Series & Chapter Context** prompt injection.
  - Unified **Translate** menu (**Region** / **Page** / **Chapter**) with AI speech-bubble coordinate detection (`box_2d`) rendered directly on top of manga pages + clickable detail side card (`Original`, `Translation`, `Explanation`, `Copy`).
  - **Baked Export:** Save a single translated page (`PNG`/`JPEG`) from the reader, or export a full translated chapter (`.cbz`) directly from the series page.
- **Book, Document & Audiobook Experience**
  - Reflowable & fixed-layout (`PDF`) reading with customizable typography, line spacing, margins, warm/sepia/night paper surfaces, in-document search, TOC, and select-to-translate.
  - Full audiobook player (`Qt6::Multimedia` + FFmpeg chapter metadata) with `0.5x–3.0x` speed, ±15s skip, chapter navigation, sleep timer, SQLite position resume, and an optional **Experimental Concurrent Mode** mini-player bar while reading.
- **Shoin Lounge & Bal Washi Theme System**
  - 5 curated presets (*Bal Washi*, *Gece Bakır*, *Sumi*, *Aizome*, *AMOLED*) + live JSON theme editor, Turkish / English / custom JSON i18n, and conflict-checked keyboard shortcuts.

---

## Architecture

```text
wakaru/
├── core/       # Headless C++20 static library (SQLite, archives, LRU prefetcher, IDocument, FFmpeg audio, HTTP, translators)
├── desktop/    # Qt 6 / QML application (Linux, Windows, Android Qt target)
├── mobile/     # Native C ABI FFI shared library (libwakaru_ffi) + Android Gradle/Manifest packaging
├── tests/      # Catch2 unit, bridge, mobile FFI, and offscreen QML smoke tests
├── scripts/    # Windows (PowerShell) and Android (Bash) build & packaging scripts
└── .github/    # GitHub Actions CI workflows (Linux, Windows, Mobile FFI)
```

---

## Building

### Linux (Ubuntu / Debian / Arch / Fedora)

```bash
cmake --preset default
cmake --build --preset default
ctest --preset default
./build/desktop/wakaru
```

### Windows (x64 — MSVC + vcpkg + Qt 6)

1. Install **Visual Studio 2022** (C++ Desktop workload), **Qt 6.8+** (with `Qt Multimedia`), **CMake**, **Ninja**, and **vcpkg**.
2. Run from a Developer PowerShell:

```powershell
$env:VCPKG_ROOT = "C:\vcpkg"
$env:Qt6_DIR = "C:\Qt\6.8.2\msvc2022_64\lib\cmake\Qt6"
.\scripts\build_windows.ps1
```

This configures via [`vcpkg.json`](vcpkg.json), compiles `wakaru.exe`, runs the test suite, and packages a portable `dist\wakaru-windows-x64.zip` via `windeployqt`.

### Mobile / Android (`arm64-v8a`)

See [`mobile/README.md`](mobile/README.md) for both:
- **Qt 6 Android APK** (`./scripts/build_android.sh`)
- **Native C ABI Shared Library (`libwakaru_ffi.so`)** via [`mobile/include/wakaru_ffi.h`](mobile/include/wakaru_ffi.h) for Kotlin JNI or Flutter (`dart:ffi`).

---

## License

Released under the [MIT License](LICENSE).
