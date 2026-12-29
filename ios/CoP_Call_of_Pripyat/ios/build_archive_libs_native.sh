#!/usr/bin/env bash
# Build static dependencies from explicitly supplied, verified source trees.
set -euo pipefail
cd "$(dirname "$0")/.."
: "${XRAY_IOS_ARCHIVE_PREFIX:?}"
: "${XZ_SOURCE:?}"
: "${LIBARCHIVE_SOURCE:?}"
: "${ASTCENC_SOURCE:?}"
prefix="$XRAY_IOS_ARCHIVE_PREFIX"
mkdir -p "$prefix"
build() {
  local name="$1" source="$2"; shift 2
  cmake -S "$source" -B "build-ios-native-deps/$name" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/ios.native.toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_PREFIX_PATH="$prefix" "$@"
  cmake --build "build-ios-native-deps/$name" --parallel 2
  cmake --install "build-ios-native-deps/$name"
}
build xz "$XZ_SOURCE" -DBUILD_TESTING=OFF
build archive "$LIBARCHIVE_SOURCE" -DENABLE_TEST=OFF -DENABLE_TAR=OFF -DENABLE_CPIO=OFF -DENABLE_CAT=OFF -DENABLE_UNZIP=OFF -DENABLE_OPENSSL=OFF -DENABLE_LIBXML2=OFF -DENABLE_EXPAT=OFF -DENABLE_LZ4=OFF -DENABLE_ZSTD=OFF -DENABLE_BZip2=OFF -DENABLE_LZMA=ON
build astc "$ASTCENC_SOURCE" -DASTCENC_CLI=OFF -DASTCENC_ISA_NEON=ON -DASTCENC_UNITTEST=OFF

# astcenc 5.2 builds an ISA-specific archive and does not install it with CLI disabled.
mkdir -p "$prefix/lib" "$prefix/include"
astc_lib="build-ios-native-deps/astc/Source/libastcenc-neon-static.a"
test -f "$astc_lib"
xcrun lipo "$astc_lib" -verify_arch arm64
install -m 644 "$astc_lib" "$prefix/lib/libastcenc.a"
install -m 644 "$ASTCENC_SOURCE/Source/astcenc.h" "$prefix/include/astcenc.h"
