#!/bin/bash
#
# Configures the iOS (arm64) build of the engine into build-ios/.
#
# Needs, all outside the repository:
#   ~/ios/llvm                     LLVM release for Linux (clang 21)
#   ~/ios/sdk-out/darwin.xtoolsdk  iOS SDK, from `xtool sdk build Xcode.xip ~/ios/sdk-out`
#   ~/ios/deps/MoltenVK            MoltenVK-ios.tar from KhronosGroup/MoltenVK releases
#   $ANDROID_NDK_HOME              only for the glslang sources it carries
#                                  (the renderers compile GLSL at run time)
# Paths can be overridden with IOS_LLVM, IOS_XTOOLSDK, IOS_MOLTENVK.
#
# Then: ninja -C build-ios xr_3da && bash ios/package_ipa.sh <game>
set -eu

HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"

: "${ANDROID_NDK_HOME:=$HOME/toolchains/android-ndk-r27d}"
export ANDROID_NDK_HOME

DEPS="${XRAY_IOS_DEPS_DIR:-$HOME/.cache/openxray-ios-deps}"
if [ -x "$HOME/toolchains/cmake-3.31.8/bin/cmake" ]; then
    CMAKE="$HOME/toolchains/cmake-3.31.8/bin/cmake"
else
    CMAKE=cmake
fi

extra=()
[ -d "$DEPS/sdl2-src" ] && extra+=(-DFETCHCONTENT_FULLY_DISCONNECTED=ON)

"$CMAKE" -G Ninja -S "$REPO" -B "$REPO/${BUILD_DIR:-build-ios}" \
    -DCMAKE_TOOLCHAIN_FILE="$REPO/cmake/ios.toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_SHARED_LIBS=OFF \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
    -DXRAY_USE_LUAJIT=ON \
    -DXRAY_ANDROID_DEPS_DIR="$DEPS" \
    -DANDROID_NDK="$ANDROID_NDK_HOME" \
    "${extra[@]}"
