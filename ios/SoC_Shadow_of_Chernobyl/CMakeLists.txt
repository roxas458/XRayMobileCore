cmake_minimum_required(VERSION 3.23)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PreProjectInit)

calculate_xray_build_id(XRAY_BUILD_ID)
project(OpenXRay
    DESCRIPTION "OpenXRay is an improved version of the X-Ray Engine, \
                the game engine used in the world-famous S.T.A.L.K.E.R. game series by GSC Game World."
    VERSION 1.6.02.${XRAY_BUILD_ID}
    HOMEPAGE_URL "https://github.com/OpenXRay/xray-16"
    LANGUAGES CXX C
)

if (IOS)
    # UIKit glue (src/xr_3da/ios_platform.mm) and SDL's own UIKit backend.
    enable_language(OBJC OBJCXX)
    # libarchive, liblzma, astcenc (ios/build_archive_libs.sh, ~/ios/deps2/prefix): заголовки нужны и рендеру (astcenc.h).
    set(XRAY_IOS_ARCHIVE_PREFIX "$ENV{HOME}/ios/deps2/prefix" CACHE PATH "libarchive + liblzma + astcenc for iOS (arm64, static)")
    include_directories("${XRAY_IOS_ARCHIVE_PREFIX}/include")
endif()

option(BUILD_SHARED_LIBS "Build shared libraries"     ${BUILD_SHARED_LIBS_DEFAULT_VALUE})

option(XRAY_USE_LUAJIT   "Use LuaJIT"                 ON)
option(XRAY_USE_ASAN     "Use AddressSanitizer"       OFF)
option(XRAY_ENABLE_TRACY "Enable tracy profiler"      OFF)

include(XRay.Build)
include(XRay.Packaging)

if (ANDROID OR IOS)
    # res/ and misc/ are desktop packaging only: install rules for .desktop
    # entries, icons and bash completion. Nothing there applies to an APK/IPA.
    add_subdirectory(Externals)
    add_subdirectory(src)
else()
    add_subdirectory(Externals)
    add_subdirectory(src)
    add_subdirectory(res)
    add_subdirectory(misc)
endif()
