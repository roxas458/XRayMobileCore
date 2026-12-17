# Cross-compiling the engine for iOS (arm64) from Linux or WSL.
#
# There is no Xcode on the build machine. The pieces come from elsewhere:
#   * the iOS SDK (headers, .tbd stubs, libc++ headers, clang runtime) is the
#     one xtool extracts from Xcode.xip -- `xtool sdk build <Xcode.xip> <dir>`;
#   * the compiler is a stock LLVM release (clang understands Apple targets
#     natively, it only needs the SDK as sysroot);
#   * the linker is ld64.lld shipped inside the xtool SDK: the one from the LLVM
#     tarball needs libxml2.so.2, which current Ubuntu no longer has.
#
#   IOS_LLVM      LLVM install prefix              (default ~/ios/llvm)
#   IOS_XTOOLSDK  darwin.xtoolsdk directory        (default ~/ios/sdk-out/darwin.xtoolsdk)
#
# Usage: cmake -DCMAKE_TOOLCHAIN_FILE=cmake/ios.toolchain.cmake ...
# (ios/configure.sh does this with the right options).

set(CMAKE_SYSTEM_NAME iOS)
set(CMAKE_SYSTEM_PROCESSOR arm64)
set(CMAKE_OSX_ARCHITECTURES arm64 CACHE STRING "" FORCE)
# iOS 17: A12 and newer, which is every iPhone Apple still updates. Also the
# first iOS whose Metal is new enough for everything MoltenVK maps Vulkan 1.2 to.
if(NOT DEFINED ENV{IOS_MIN_VERSION})
    set(ENV{IOS_MIN_VERSION} 15.0)
endif()
set(CMAKE_OSX_DEPLOYMENT_TARGET $ENV{IOS_MIN_VERSION} CACHE STRING "" FORCE)

if (DEFINED ENV{IOS_LLVM})
    set(IOS_LLVM "$ENV{IOS_LLVM}")
else()
    set(IOS_LLVM "$ENV{HOME}/ios/llvm")
endif()
if (DEFINED ENV{IOS_XTOOLSDK})
    set(IOS_XTOOLSDK "$ENV{IOS_XTOOLSDK}")
else()
    set(IOS_XTOOLSDK "$ENV{HOME}/ios/sdk-out/darwin.xtoolsdk")
endif()

set(IOS_SDK_PATH "${IOS_XTOOLSDK}/Developer/Platforms/iPhoneOS.platform/Developer/SDKs/iPhoneOS.sdk")
set(IOS_CLANG_RT "${IOS_XTOOLSDK}/Developer/Toolchains/XcodeDefault.xctoolchain/usr/lib/clang/21/lib/darwin/libclang_rt.ios.a")
set(IOS_LD_DIR   "${IOS_XTOOLSDK}/toolset/bin/orig")

foreach(_p IN ITEMS "${IOS_LLVM}/bin/clang" "${IOS_SDK_PATH}/SDKSettings.json" "${IOS_LD_DIR}/ld64.lld")
    if (NOT EXISTS "${_p}")
        message(FATAL_ERROR "iOS toolchain: missing ${_p} (see the comment at the top of ios.toolchain.cmake)")
    endif()
endforeach()

set(CMAKE_OSX_SYSROOT "${IOS_SDK_PATH}" CACHE PATH "" FORCE)
set(CMAKE_SYSROOT "${IOS_SDK_PATH}")

set(CMAKE_C_COMPILER   "${IOS_LLVM}/bin/clang")
set(CMAKE_CXX_COMPILER "${IOS_LLVM}/bin/clang++")
set(CMAKE_OBJC_COMPILER "${IOS_LLVM}/bin/clang")
set(CMAKE_OBJCXX_COMPILER "${IOS_LLVM}/bin/clang++")
set(CMAKE_ASM_COMPILER "${IOS_LLVM}/bin/clang")
set(CMAKE_C_COMPILER_TARGET   arm64-apple-ios${CMAKE_OSX_DEPLOYMENT_TARGET})
set(CMAKE_CXX_COMPILER_TARGET arm64-apple-ios${CMAKE_OSX_DEPLOYMENT_TARGET})
set(CMAKE_OBJC_COMPILER_TARGET arm64-apple-ios${CMAKE_OSX_DEPLOYMENT_TARGET})
set(CMAKE_OBJCXX_COMPILER_TARGET arm64-apple-ios${CMAKE_OSX_DEPLOYMENT_TARGET})
set(CMAKE_ASM_COMPILER_TARGET arm64-apple-ios${CMAKE_OSX_DEPLOYMENT_TARGET})

set(CMAKE_AR      "${IOS_LLVM}/bin/llvm-ar"     CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB  "${IOS_LLVM}/bin/llvm-ranlib" CACHE FILEPATH "" FORCE)
set(CMAKE_STRIP   "${IOS_LLVM}/bin/llvm-strip"  CACHE FILEPATH "" FORCE)
set(CMAKE_LIPO    "${IOS_LLVM}/bin/llvm-lipo"   CACHE FILEPATH "" FORCE)
set(CMAKE_INSTALL_NAME_TOOL "${IOS_LLVM}/bin/llvm-install-name-tool" CACHE FILEPATH "" FORCE)
set(CMAKE_OTOOL   "${IOS_LLVM}/bin/llvm-otool"  CACHE FILEPATH "" FORCE)
# Static archives: llvm-ar writes a Mach-O symbol table itself; Apple's libtool
# does not exist here. The old archive is removed first: "qc" appends, and a
# rebuilt object would sit next to its stale copy -- the linker takes the first.
foreach(_lang C CXX OBJC OBJCXX)
    set(CMAKE_${_lang}_CREATE_STATIC_LIBRARY
        "rm -f <TARGET>" "<CMAKE_AR> qc <TARGET> <LINK_FLAGS> <OBJECTS>" "<CMAKE_RANLIB> <TARGET>")
endforeach()

# The SDK's own libc++ headers, not the ones next to the LLVM binaries: those
# need a __config_site the release tarball builds for Linux.
set(_ios_cxx_flags "-nostdinc++ -isystem ${IOS_SDK_PATH}/usr/include/c++/v1")
set(CMAKE_CXX_FLAGS_INIT "${_ios_cxx_flags}")
set(CMAKE_OBJCXX_FLAGS_INIT "${_ios_cxx_flags}")

# ld64.lld; -B makes clang find it under the name the Darwin driver expects,
# and -fuse-ld=lld makes the driver pass -platform_version, which lld requires.
# The clang runtime (___isPlatformVersionAtLeast for @available, builtins)
# comes from the Xcode toolchain, LLVM's tarball has none for iOS.
set(_ios_link "-fuse-ld=lld -B ${IOS_LD_DIR} ${IOS_CLANG_RT}")
set(CMAKE_EXE_LINKER_FLAGS_INIT    "${_ios_link}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_ios_link}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_ios_link}")

# try_compile links real iOS executables (they are never run): checks such as
# "is libatomic needed" must see the linker's answer, a static-library probe
# says yes to everything.
# Plain Mach-O executables: ios/package_ipa.sh builds the .app itself.
set(CMAKE_MACOSX_BUNDLE OFF)
set(CMAKE_CROSSCOMPILING TRUE)

set(CMAKE_FIND_ROOT_PATH "${IOS_SDK_PATH}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(CMAKE_FIND_FRAMEWORK FIRST)

# No code signing at build time: the .app is assembled and signed afterwards
# (ios/package_ipa.sh, then xtool or Sideloadly on install).
set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO)

set(IOS TRUE)
