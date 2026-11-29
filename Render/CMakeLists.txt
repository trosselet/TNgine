set(_render_private_defines)

if(Vulkan_GLSLC_EXECUTABLE)
    # Development fallback location of the runtime shader compiler.
    list(APPEND _render_private_defines "TNGINE_GLSLC_PATH=\"${Vulkan_GLSLC_EXECUTABLE}\"")
endif()

tngine_add_module(Render
    PUBLIC_DEPS
        TNgine::Core
        TNgine::Platform
        TNgine::Assets
        TNgine::RHI
        glm_headers
    PRIVATE_DEPS
        stb
        tinygltf
        nlohmann_json_headers
    PRIVATE_DEFINES
        ${_render_private_defines}
)
