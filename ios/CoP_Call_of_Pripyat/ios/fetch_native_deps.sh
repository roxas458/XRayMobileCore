#!/usr/bin/env bash
set -euo pipefail
: "${RUNNER_TEMP:?}"
: "${GITHUB_ENV:?}"
deps="$RUNNER_TEMP/xray-ios-deps"
mkdir -p "$deps"
fetch() {
  local url="$1" tag="$2" dest="$3"
  git clone --depth 1 --branch "$tag" "$url" "$dest"
  git -C "$dest" rev-parse HEAD
  test -f "$dest/CMakeLists.txt"
}
fetch https://github.com/tukaani-project/xz.git v5.6.4 "$deps/xz"
fetch https://github.com/libarchive/libarchive.git v3.7.7 "$deps/archive"
fetch https://github.com/ARM-software/astc-encoder.git 5.2.0 "$deps/astc"
curl --fail --location --retry 3 https://github.com/KhronosGroup/MoltenVK/releases/download/v1.3.0/MoltenVK-ios.tar -o "$deps/mvk.tar"
tar -xf "$deps/mvk.tar" -C "$deps"
mvk="$(find "$deps" -type f -path '*/static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a' -print -quit)"
test -n "$mvk"
mvk="${mvk%/static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a}"
xcrun lipo "$mvk/static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a" -verify_arch arm64
sdkmanager="${ANDROID_HOME:?}/cmdline-tools/latest/bin/sdkmanager"
"$sdkmanager" "ndk;27.3.13750724"
{
echo "XZ_SOURCE=$deps/xz"
echo "LIBARCHIVE_SOURCE=$deps/archive"
echo "ASTCENC_SOURCE=$deps/astc"
echo "XRAY_IOS_ARCHIVE_PREFIX=$deps/prefix"
echo "IOS_MOLTENVK=$mvk"
echo "ANDROID_NDK_HOME=$ANDROID_HOME/ndk/27.3.13750724"
} >> "$GITHUB_ENV"
