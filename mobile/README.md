# Wakaru Mobile (Android / C FFI)

Wakaru shares 100% of its C++20 `core/` engine across Linux, Windows, and Android.

## Option 1: Qt 6 Android APK (`arm64-v8a`)

Requires Qt 6 for Android (`android_arm64_v8a`), Android SDK 35, Android NDK r26+, and Java 17:

```bash
export QT_ANDROID_ROOT="$HOME/Qt/6.8.0/android_arm64_v8a"
export ANDROID_SDK_ROOT="$HOME/Android/Sdk"
export ANDROID_NDK_ROOT="$ANDROID_SDK_ROOT/ndk/26.3.11579264"
./scripts/build_android.sh
```

The resulting signed/debug APK is written to `build-android-arm64/desktop/android-build/build/outputs/apk/`.

## Option 2: Native C ABI Shared Library (`libwakaru_ffi.so`)

Enable `-DWAKARU_BUILD_MOBILE_FFI=ON` to build `libwakaru_ffi.so` exporting the stable C ABI in [`include/wakaru_ffi.h`](include/wakaru_ffi.h) for Kotlin JNI, Jetpack Compose, or Flutter (`dart:ffi`):

```bash
cmake -S . -B build-ffi -G Ninja -DWAKARU_BUILD_DESKTOP=OFF -DWAKARU_BUILD_MOBILE_FFI=ON
cmake --build build-ffi --target wakaru_ffi
```
