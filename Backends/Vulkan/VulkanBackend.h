#ifndef VULKAN_BACKEND_H__INCLUDED
#define VULKAN_BACKEND_H__INCLUDED

// Public entry point of the Vulkan backend. Deliberately free of Vulkan headers.

namespace TNgine::Vulkan
{
	// Adds Backend::Vulkan to the RHIBackendRegistry.
	void RegisterBackend();
}

#endif // !VULKAN_BACKEND_H__INCLUDED
