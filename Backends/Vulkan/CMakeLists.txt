tngine_add_module(VulkanBackend
    PUBLIC_DEPS
        TNgine::Core
        TNgine::Platform
        TNgine::RHI
    PRIVATE_DEPS
        Vulkan::Headers
        VulkanMemoryAllocator
    PRIVATE_DEFINES
        # Function pointers are loaded at runtime (vk::raii::Context): no link-time
        # dependency on the loader, and a missing driver is a recoverable error.
        VK_NO_PROTOTYPES
)

set_target_properties(VulkanBackend PROPERTIES FOLDER "Engine/Backends")
