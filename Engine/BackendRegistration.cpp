// Registers every graphics backend compiled into this build with the RHI.
// Adding a backend = one #if block here + its CMake option.

#if defined(TNGINE_RHI_VULKAN)
#include <Backends/Vulkan/VulkanBackend.h>
#endif

#if defined(TNGINE_RHI_D3D12)
#include <Backends/D3D12/D3D12Backend.h>
#endif

#if defined(TNGINE_RHI_OPENGL)
#include <Backends/OpenGL/OpenGLBackend.h>
#endif

namespace TNgine
{
	void RegisterBuiltinBackends()
	{
#if defined(TNGINE_RHI_VULKAN)
		Vulkan::RegisterBackend();
#endif
#if defined(TNGINE_RHI_D3D12)
		D3D12::RegisterBackend();
#endif
#if defined(TNGINE_RHI_OPENGL)
		OpenGL::RegisterBackend();
#endif
	}
}
