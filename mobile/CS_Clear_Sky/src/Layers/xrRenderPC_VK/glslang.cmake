# glslang из Android NDK: GLSL -> SPIR-V во время работы Vulkan-рендера.
#
# Те же исходники, что прогоняет android/tools/vkshc на хосте, -- чтобы проверка
# на ПК и сборка на планшете видели один и тот же компилятор.

set(XR_GLSLANG_NDK "${ANDROID_NDK}")
if (NOT XR_GLSLANG_NDK)
    set(XR_GLSLANG_NDK "$ENV{ANDROID_NDK_HOME}")
endif()
set(XR_GLSLANG_DIR "${XR_GLSLANG_NDK}/sources/third_party/shaderc/third_party/glslang")
if (NOT EXISTS "${XR_GLSLANG_DIR}/glslang/Public/ShaderLang.h")
    message(FATAL_ERROR "glslang не найден в NDK: ${XR_GLSLANG_DIR}")
endif()

# build_info.h glslang порождает из CHANGES.md своим скриптом.
set(XR_GLSLANG_GEN "${CMAKE_CURRENT_BINARY_DIR}/glslang-gen")
if (NOT EXISTS "${XR_GLSLANG_GEN}/glslang/build_info.h")
    find_program(XR_PYTHON3 python3 REQUIRED)
    file(MAKE_DIRECTORY "${XR_GLSLANG_GEN}/glslang")
    execute_process(
        COMMAND "${XR_PYTHON3}" "${XR_GLSLANG_DIR}/build_info.py" "${XR_GLSLANG_DIR}"
                -i "${XR_GLSLANG_DIR}/build_info.h.tmpl" -o "${XR_GLSLANG_GEN}/glslang/build_info.h"
        RESULT_VARIABLE XR_GLSLANG_INFO_RESULT
    )
    if (NOT XR_GLSLANG_INFO_RESULT EQUAL 0)
        message(FATAL_ERROR "glslang build_info.h: ${XR_GLSLANG_INFO_RESULT}")
    endif()
endif()

file(GLOB XR_GLSLANG_SOURCES
    "${XR_GLSLANG_DIR}/glslang/GenericCodeGen/*.cpp"
    "${XR_GLSLANG_DIR}/glslang/MachineIndependent/*.cpp"
    "${XR_GLSLANG_DIR}/glslang/MachineIndependent/preprocessor/*.cpp"
    "${XR_GLSLANG_DIR}/glslang/OSDependent/Unix/ossource.cpp"
    "${XR_GLSLANG_DIR}/OGLCompilersDLL/InitializeDll.cpp"
    "${XR_GLSLANG_DIR}/SPIRV/GlslangToSpv.cpp"
    "${XR_GLSLANG_DIR}/SPIRV/InReadableOrder.cpp"
    "${XR_GLSLANG_DIR}/SPIRV/Logger.cpp"
    "${XR_GLSLANG_DIR}/SPIRV/SpvBuilder.cpp"
    "${XR_GLSLANG_DIR}/SPIRV/SpvPostProcess.cpp"
    "${XR_GLSLANG_DIR}/SPIRV/SpvTools.cpp"
)

add_library(xrGlslang STATIC ${XR_GLSLANG_SOURCES})
target_include_directories(xrGlslang PUBLIC "${XR_GLSLANG_DIR}" "${XR_GLSLANG_GEN}")
target_compile_definitions(xrGlslang PUBLIC GLSLANG_OSINCLUDE_UNIX)
# Чужой код: предупреждения глушим, <cstdint> glslang 2022 года ждёт даром.
target_compile_options(xrGlslang PRIVATE -w -include cstdint)
