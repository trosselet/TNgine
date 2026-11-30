set(_engine_backends)
set(_engine_private_defines)
set(_engine_public_defines)

if(ENGINE_ENABLE_VULKAN)
    list(APPEND _engine_backends TNgine::VulkanBackend)
    list(APPEND _engine_private_defines TNGINE_RHI_VULKAN)
endif()

if(ENGINE_ENABLE_OPENGL)
    list(APPEND _engine_backends TNgine::OpenGLBackend)
    list(APPEND _engine_private_defines TNGINE_RHI_OPENGL)
endif()

if(ENGINE_ENABLE_D3D12)
    list(APPEND _engine_backends TNgine::D3D12Backend)
    list(APPEND _engine_private_defines TNGINE_RHI_D3D12)
endif()

if(ENGINE_ENABLE_HOT_RELOAD)
    list(APPEND _engine_public_defines TNGINE_ENABLE_HOT_RELOAD)
    # Dev builds read Content/ directly from the repository (live edits).
    list(APPEND _engine_private_defines "TNGINE_SOURCE_CONTENT_DIR=\"${PROJECT_SOURCE_DIR}/Content/Assets\"")
endif()

tngine_add_module(Engine
    PUBLIC_DEPS
        TNgine::Core
        TNgine::Platform
        TNgine::RHI
        TNgine::Assets
        TNgine::Scene
        TNgine::Render
        TNgine::UI
        TNgine::Scripting
        TNgine::Audio
    PRIVATE_DEPS
        ${_engine_backends}
    PUBLIC_DEFINES
        ${_engine_public_defines}
    PRIVATE_DEFINES
        ${_engine_private_defines}
)

# EntryPoint.h defines main(): it must not be compiled into the library.
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/EntryPoint.h PROPERTIES HEADER_FILE_ONLY ON)
