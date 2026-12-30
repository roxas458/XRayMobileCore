cmake_minimum_required(VERSION 3.22)
project(buildvm C)
get_filename_component(BUILDVM_ARCH_DIR "${BUILDVM_ARCH}" DIRECTORY)
separate_arguments(HOST_ACFLAGS)
separate_arguments(HOST_ALDFLAGS)
add_executable(buildvm
    "${LUAJIT_DIR}/host/buildvm.c"
    "${LUAJIT_DIR}/host/buildvm_asm.c"
    "${LUAJIT_DIR}/host/buildvm_fold.c"
    "${LUAJIT_DIR}/host/buildvm_lib.c"
    "${LUAJIT_DIR}/host/buildvm_peobj.c")
target_include_directories(buildvm PRIVATE "${LUAJIT_DIR}" "${BUILDVM_ARCH_DIR}" "${LUAJIT_DIR}/../dynasm")
target_compile_options(buildvm PRIVATE ${HOST_ACFLAGS})
target_link_options(buildvm PRIVATE ${HOST_ALDFLAGS})
if(UNIX)
    target_link_libraries(buildvm PRIVATE m)
endif()
