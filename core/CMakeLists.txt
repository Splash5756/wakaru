find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(LibArchive REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(PNG REQUIRED)
find_package(JPEG REQUIRED)
find_package(CURL REQUIRED)

if(ANDROID)
    set(WAKARU_DEFAULT_DESKTOP_CODECS OFF)
else()
    set(WAKARU_DEFAULT_DESKTOP_CODECS ON)
endif()

option(WAKARU_ENABLE_AVIF "Enable libavif image decoding" ${WAKARU_DEFAULT_DESKTOP_CODECS})
option(WAKARU_ENABLE_POPPLER "Enable poppler-cpp PDF rendering/text extraction" ${WAKARU_DEFAULT_DESKTOP_CODECS})
option(WAKARU_ENABLE_FFMPEG "Enable FFmpeg audiobook metadata/chapter parsing" ${WAKARU_DEFAULT_DESKTOP_CODECS})

# Support Linux/macOS pkg-config, Windows MSYS2/vcpkg, and Android vcpkg seamlessly.
find_package(PkgConfig QUIET)

find_package(WebP CONFIG QUIET)
if(TARGET WebP::webp)
    set(WAKARU_WEBP_TARGET WebP::webp)
else()
    pkg_check_modules(WEBP REQUIRED IMPORTED_TARGET libwebp)
    set(WAKARU_WEBP_TARGET PkgConfig::WEBP)
endif()

find_package(pugixml CONFIG QUIET)
if(TARGET pugixml::pugixml)
    set(WAKARU_PUGIXML_TARGET pugixml::pugixml)
else()
    pkg_check_modules(PUGIXML REQUIRED IMPORTED_TARGET pugixml)
    set(WAKARU_PUGIXML_TARGET PkgConfig::PUGIXML)
endif()

set(WAKARU_OPTIONAL_TARGETS "")

if(WAKARU_ENABLE_AVIF)
    find_package(libavif CONFIG QUIET)
    if(TARGET avif)
        list(APPEND WAKARU_OPTIONAL_TARGETS avif)
    else()
        pkg_check_modules(AVIF REQUIRED IMPORTED_TARGET libavif)
        list(APPEND WAKARU_OPTIONAL_TARGETS PkgConfig::AVIF)
    endif()
endif()

if(WAKARU_ENABLE_POPPLER)
    pkg_check_modules(POPPLER_CPP QUIET IMPORTED_TARGET poppler-cpp)
    if(TARGET PkgConfig::POPPLER_CPP)
        list(APPEND WAKARU_OPTIONAL_TARGETS PkgConfig::POPPLER_CPP)
    else()
        find_path(POPPLER_CPP_INCLUDE_DIR poppler/cpp/poppler-document.h REQUIRED)
        find_library(POPPLER_CPP_LIBRARY NAMES poppler-cpp REQUIRED)
        add_library(wakaru_poppler_cpp UNKNOWN IMPORTED)
        set_target_properties(wakaru_poppler_cpp PROPERTIES
            IMPORTED_LOCATION "${POPPLER_CPP_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${POPPLER_CPP_INCLUDE_DIR}"
        )
        list(APPEND WAKARU_OPTIONAL_TARGETS wakaru_poppler_cpp)
    endif()
endif()

if(WAKARU_ENABLE_FFMPEG)
    pkg_check_modules(AVFORMAT QUIET IMPORTED_TARGET libavformat)
    pkg_check_modules(AVCODEC QUIET IMPORTED_TARGET libavcodec)
    pkg_check_modules(AVUTIL QUIET IMPORTED_TARGET libavutil)
    if(TARGET PkgConfig::AVFORMAT AND TARGET PkgConfig::AVCODEC AND TARGET PkgConfig::AVUTIL)
        list(APPEND WAKARU_OPTIONAL_TARGETS PkgConfig::AVFORMAT PkgConfig::AVCODEC PkgConfig::AVUTIL)
    else()
        find_package(FFMPEG REQUIRED)
        list(APPEND WAKARU_OPTIONAL_TARGETS ${FFMPEG_LIBRARIES})
    endif()
endif()

if(ANDROID)
    # Static vcpkg arm64-android archives (libarchive.a, libcurl.a) require their transitive static libs.
    find_package(ZLIB QUIET)
    find_package(BZip2 QUIET)
    find_package(LibLZMA QUIET)
    find_package(OpenSSL QUIET)
    if(TARGET BZip2::BZip2)
        list(APPEND WAKARU_OPTIONAL_TARGETS BZip2::BZip2)
    endif()
    if(TARGET LibLZMA::LibLZMA)
        list(APPEND WAKARU_OPTIONAL_TARGETS LibLZMA::LibLZMA)
    endif()
    foreach(_android_dep IN ITEMS zstd lz4 expat iconv lzo2 b2)
        find_library(WAKARU_ANDROID_${_android_dep} NAMES ${_android_dep} lib${_android_dep})
        if(WAKARU_ANDROID_${_android_dep})
            list(APPEND WAKARU_OPTIONAL_TARGETS "${WAKARU_ANDROID_${_android_dep}}")
        endif()
    endforeach()
    if(TARGET OpenSSL::SSL)
        list(APPEND WAKARU_OPTIONAL_TARGETS OpenSSL::SSL)
    endif()
    if(TARGET OpenSSL::Crypto)
        list(APPEND WAKARU_OPTIONAL_TARGETS OpenSSL::Crypto)
    endif()
    if(TARGET ZLIB::ZLIB)
        list(APPEND WAKARU_OPTIONAL_TARGETS ZLIB::ZLIB)
    endif()
endif()

if(TARGET SQLite3::SQLite3)
    set(WAKARU_SQLITE_TARGET SQLite3::SQLite3)
else()
    set(WAKARU_SQLITE_TARGET SQLite::SQLite3)
endif()

add_library(wakaru_core STATIC
    src/core/natural_sort.cpp
    src/core/hash_utils.cpp
    src/db/sqlite_database.cpp
    src/db/migration.cpp
    src/db/sqlite_repositories.cpp
    src/archive/archive_factory.cpp
    src/archive/libarchive_reader.cpp
    src/archive/directory_archive_reader.cpp
    src/library/cover_extractor.cpp
    src/library/managed_storage.cpp
    src/library/folder_watcher.cpp
    src/library/library_scanner.cpp
    src/media/image_decoder.cpp
    src/media/lru_page_cache.cpp
    src/media/page_prefetcher.cpp
    src/document/document_factory.cpp
    src/document/pdf_document.cpp
    src/document/epub_document.cpp
    src/document/docx_document.cpp
    src/document/text_document.cpp
    src/audio/audiobook_reader.cpp
    src/audio/audiobook_tracker.cpp
    src/services/backup_service.cpp
    src/services/stats_tracker.cpp
    src/net/url_utils.cpp
    src/net/curl_http_client.cpp
    src/translation/translation_service.cpp
    src/translation/api_translators.cpp
    src/translation/plugin_hooks.cpp
    src/source/web_image_extractor.cpp
    src/source/source_registry.cpp
    src/source/mangadex_source.cpp
    src/source/trackers.cpp
)

add_library(wakaru::core ALIAS wakaru_core)

target_compile_definitions(wakaru_core
    PRIVATE
        WAKARU_ENABLE_AVIF=$<BOOL:${WAKARU_ENABLE_AVIF}>
        WAKARU_ENABLE_POPPLER=$<BOOL:${WAKARU_ENABLE_POPPLER}>
        WAKARU_ENABLE_FFMPEG=$<BOOL:${WAKARU_ENABLE_FFMPEG}>
)

target_include_directories(wakaru_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
if(DEFINED FFMPEG_INCLUDE_DIRS)
    target_include_directories(wakaru_core PRIVATE ${FFMPEG_INCLUDE_DIRS})
endif()

target_link_libraries(wakaru_core
    PUBLIC
        Threads::Threads
        ${WAKARU_SQLITE_TARGET}
        LibArchive::LibArchive
        nlohmann_json::nlohmann_json
    PRIVATE
        PNG::PNG
        JPEG::JPEG
        CURL::libcurl
        ${WAKARU_WEBP_TARGET}
        ${WAKARU_PUGIXML_TARGET}
        ${WAKARU_OPTIONAL_TARGETS}
)

target_compile_features(wakaru_core PUBLIC cxx_std_20)
set_target_properties(wakaru_core PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(wakaru_core PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(wakaru_core PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(wakaru_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
