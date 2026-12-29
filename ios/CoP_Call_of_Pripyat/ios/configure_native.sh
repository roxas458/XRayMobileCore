#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
test "$(uname -s)" = Darwin
: "${IOS_MOLTENVK:?Set MoltenVK release directory}"
: "${XRAY_IOS_ARCHIVE_PREFIX:?Set iOS static dependency prefix}"
: "${ANDROID_NDK_HOME:?Set NDK directory for glslang sources}"
test -f "$IOS_MOLTENVK/static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a"
for lib in archive lzma astcenc; do
  test -f "$XRAY_IOS_ARCHIVE_PREFIX/lib/lib$lib.a" || { echo "Missing iOS static library: $lib"; exit 1; }
done
xcrun --sdk iphoneos --show-sdk-path
launcher_args=()
if command -v ccache >/dev/null 2>&1; then
  launcher_args+=("-DCMAKE_C_COMPILER_LAUNCHER=ccache" "-DCMAKE_CXX_COMPILER_LAUNCHER=ccache")
fi
cmake -G Ninja -S . -B build-ios-native \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/ios.native.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
  -DXRAY_USE_LUAJIT=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DXRAY_IOS_ARCHIVE_PREFIX="$XRAY_IOS_ARCHIVE_PREFIX" \
  -DXRAY_ANDROID_DEPS_DIR="${RUNNER_TEMP:-${TMPDIR:-/tmp}}/xray-ios-native-fetch" \
  -DANDROID_NDK="$ANDROID_NDK_HOME" "${launcher_args[@]}"
