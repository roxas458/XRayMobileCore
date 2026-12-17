add_subdirectory(xrAPI)

if (IOS)
    # iOS has OpenGL ES 3.0 at most (deprecated, no 3.1/3.2), which the GL
    # renderer cannot run on. Only the Vulkan renderers, via MoltenVK.
    add_subdirectory(xrRenderPC_VK)
    add_subdirectory(xrRenderPC_R1)
    return()
endif()

if (ANDROID)
    add_subdirectory(xrRenderPC_GL)
    add_subdirectory(xrRenderPC_VK)
    add_subdirectory(xrRenderPC_R1)
    return()
endif()

if (WIN32)
    add_subdirectory(xrRenderPC_R4)
endif()

add_subdirectory(xrRenderPC_GL)
