set(_platform_private_deps glfw)
set(_platform_private_defines)

if(ENGINE_ENABLE_VULKAN)
    # Lets the window create Vulkan surfaces without the backend knowing about GLFW.
    list(APPEND _platform_private_deps Vulkan::Headers)
    list(APPEND _platform_private_defines TNGINE_HAS_VULKAN_HEADERS)
endif()

tngine_add_module(Platform
    PUBLIC_DEPS
        TNgine::Core
    PRIVATE_DEPS
        ${_platform_private_deps}
    PRIVATE_DEFINES
        ${_platform_private_defines}
)

if(APPLE)
    # FSEvents (file watcher)
    target_link_libraries(Platform PRIVATE "-framework CoreServices")
endif()
