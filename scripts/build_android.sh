#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${REPO_ROOT}/build-android-arm64"

if [[ -z "${QT_ANDROID_ROOT:-}" ]]; then
    echo "ERROR: Set QT_ANDROID_ROOT (e.g. ~/Qt/6.8.0/android_arm64_v8a)" >&2
    exit 1
fi
if [[ -z "${ANDROID_NDK_ROOT:-}" ]]; then
    echo "ERROR: Set ANDROID_NDK_ROOT (e.g. ~/Android/Sdk/ndk/26.3.11579264)" >&2
    exit 1
fi

QT_CMAKE="${QT_ANDROID_ROOT}/bin/qt-cmake"
if [[ ! -x "${QT_CMAKE}" ]]; then
    echo "ERROR: qt-cmake not found at ${QT_CMAKE}" >&2
    exit 1
fi

echo "==> Configuring Wakaru Android (arm64-v8a)..."
"${QT_CMAKE}" -S "${REPO_ROOT}" -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DANDROID_ABI=arm64-v8a \
    -DANDROID_PLATFORM=android-28 \
    -DWAKARU_BUILD_TESTS=OFF \
    -DWAKARU_BUILD_DESKTOP=ON \
    -DWAKARU_BUILD_MOBILE_FFI=ON

echo "==> Building Android APK & libwakaru_ffi.so..."
cmake --build "${BUILD_DIR}" --target wakaru wakaru_ffi

echo "==> Build complete! Output under ${BUILD_DIR}"
