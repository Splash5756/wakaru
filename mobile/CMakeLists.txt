# Mobile C ABI FFI wrapper (Android NDK arm64-v8a / Flutter / Kotlin JNI / iOS)
add_library(wakaru_ffi SHARED
    src/wakaru_ffi.cpp
)

add_library(wakaru::mobile_ffi ALIAS wakaru_ffi)

target_include_directories(wakaru_ffi
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_link_libraries(wakaru_ffi
    PRIVATE
        wakaru::core
)

target_compile_definitions(wakaru_ffi PRIVATE WAKARU_FFI_EXPORTS)
target_compile_features(wakaru_ffi PUBLIC cxx_std_20)
set_target_properties(wakaru_ffi PROPERTIES
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)

if(MSVC)
    target_compile_options(wakaru_ffi PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(wakaru_ffi PRIVATE -Wall -Wextra -Wpedantic)
endif()
