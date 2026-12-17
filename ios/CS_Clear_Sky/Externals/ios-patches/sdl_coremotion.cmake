# SDL 2.32.10 links "-framework Coremotion" on iOS (CMakeLists.txt). Apple's
# file system forgives the case, the iOS SDK on a Linux build machine does not:
# "framework not found". Run as the SDL2 PATCH_COMMAND for iOS builds:
#   cmake -DSDL_DIR=<SOURCE_DIR> -P sdl_coremotion.cmake
file(READ "${SDL_DIR}/CMakeLists.txt" _sdl)
string(REPLACE "FRAMEWORK,Coremotion>" "FRAMEWORK,CoreMotion>" _sdl "${_sdl}")
file(WRITE "${SDL_DIR}/CMakeLists.txt" "${_sdl}")
