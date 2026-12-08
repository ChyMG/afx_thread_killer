#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
: "${ANDROID_NDK:?set ANDROID_NDK to the Android NDK directory}"

ABI="${ABI:-arm64-v8a}"
PLATFORM="${PLATFORM:-android-24}"
BUILD_DIR="$ROOT/build-android-$ABI"
OUTPUT="$ROOT/module/bin/afx_thread_killer"

cmake -S "$ROOT" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$ABI" \
    -DANDROID_PLATFORM="$PLATFORM" \
    -DANDROID_STL=c++_static \
    -DCMAKE_EXE_LINKER_FLAGS=-s

cmake --build "$BUILD_DIR" --parallel

install -m 0755 "$BUILD_DIR/afx_thread_killer" "$OUTPUT"
echo "built: $OUTPUT"
