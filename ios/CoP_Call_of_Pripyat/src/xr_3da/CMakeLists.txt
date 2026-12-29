if (ANDROID)
    # Android has no application executable: SDLActivity loads the native code
    # with System.loadLibrary and calls SDL_main inside it. The last entry of
    # SDLActivity.getLibraries() is loaded by name, and "main" is what our
    # Activity asks for -- hence libmain.so.
    add_library(xr_3da SHARED)
elseif (IOS)
    # The app's executable. ios/package_ipa.sh wraps it into a .app bundle
    # together with Info.plist and the game data; no Xcode project involved.
    add_executable(xr_3da)
else()
    add_executable(xr_3da)
endif()

target_sources(xr_3da PRIVATE
    entry_point.cpp
    $<$<PLATFORM_ID:Android>:android_fs_names.cpp>
    stdafx.h

    resource.h
    resource.rc

    splash_oxr.bmp
    stalker_cop.ico
    stalker_cs.ico
    stalker_soc.ico
)

set_property(
    DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    PROPERTY
    VS_STARTUP_PROJECT xr_3da
)

target_include_directories(xr_3da
    PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
)

target_link_libraries(xr_3da
    PRIVATE
    xrCore
    xrAPI
    xrEngine
    $<$<NOT:$<PLATFORM_ID:iOS>>:xrRender_GL>
    $<$<PLATFORM_ID:Android,iOS>:xrRender_VK>
    $<$<PLATFORM_ID:Android,iOS>:xrRender_VK_R1>
    xrGame
)

if (ANDROID)
    target_link_options(xr_3da PRIVATE -Wl,--wrap=fopen -Wl,--wrap=open -Wl,--wrap=__open_2 -Wl,--wrap=openat -Wl,--wrap=stat -Wl,--wrap=access -Wl,--wrap=rename -Wl,--wrap=unlink -Wl,--wrap=mkdir -Wl,--wrap=rmdir -Wl,--wrap=utimensat -Wl,--wrap=opendir -Wl,--wrap=readdir -Wl,--wrap=__cxa_throw)
    # The "lib" prefix is required here: the loader looks for libmain.so.
    set_target_properties(xr_3da PROPERTIES OUTPUT_NAME main)
elseif (IOS)
    # SDL2main supplies main() -> UIApplicationMain -> SDL_main (ours).
    target_link_libraries(xr_3da PRIVATE SDL2::SDL2main iconv)
    target_sources(xr_3da PRIVATE ios_fs_names.cpp)
    target_link_libraries(xr_3da PRIVATE
        "-framework UIKit" "-framework Foundation" "-framework AVFoundation"
        "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreMotion"
        "-framework CoreHaptics" "-framework GameController" "-framework Metal"
        "-framework QuartzCore" "-framework CoreGraphics" "-framework CoreVideo"
        "-framework CoreBluetooth" "-framework UniformTypeIdentifiers" "-framework PhotosUI" "-framework Security"
    )
    # Mach-O has no --wrap: the cp1251 <-> UTF-8 file name bridge is wired
    # differently there, see ios_fs_names.cpp.
    set_target_properties(xr_3da PROPERTIES OUTPUT_NAME StalkerMobile)
else()
    set_target_properties(xr_3da PROPERTIES PREFIX "")

    install(TARGETS xr_3da RUNTIME
        DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )
endif()
