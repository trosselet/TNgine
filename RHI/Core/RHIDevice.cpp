#include "RHIDevice.h"

#include <algorithm>
#include <mutex>
#include <vector>

#include <Core/define.h>
#include <Core/Utils/Utils.hpp>

namespace TNgine
{
	namespace
	{
		struct RegistryEntry
		{
			Backend API;
			RHIDeviceFactory Factory;
		};

		std::vector<RegistryEntry>& GetEntries()
		{
			static std::vector<RegistryEntry> entries;
			return entries;
		}

		std::mutex& GetMutex()
		{
			static std::mutex mutex;
			return mutex;
		}

		// Preferred order per platform when Backend::Auto is requested.
		const std::vector<Backend>& GetPlatformPreference()
		{
#if defined(TNGINE_OS_WINDOWS)
			static const std::vector<Backend> order = { Backend::DirectX12, Backend::Vulkan, Backend::OpenGL };
#elif defined(TNGINE_OS_MAC)
			static const std::vector<Backend> order = { Backend::Metal, Backend::Vulkan, Backend::OpenGL };
#else
			static const std::vector<Backend> order = { Backend::Vulkan, Backend::OpenGL };
#endif
			return order;
		}
	}
}

void TNgine::RHIBackendRegistry::Register(Backend backend, RHIDeviceFactory factory)
{
	std::lock_guard<std::mutex> lock(GetMutex());

	auto& entries = GetEntries();
	auto it = std::find_if(entries.begin(), entries.end(), [backend](const RegistryEntry& e) { return e.API == backend; });

	if (it != entries.end())
	{
		it->Factory = factory;
	}
	else
	{
		entries.push_back({ backend, factory });
	}
}

bool TNgine::RHIBackendRegistry::IsAvailable(Backend backend)
{
	return GetFactory(backend) != nullptr;
}

TNgine::RHIDeviceFactory TNgine::RHIBackendRegistry::GetFactory(Backend backend)
{
	std::lock_guard<std::mutex> lock(GetMutex());

	for (const RegistryEntry& entry : GetEntries())
	{
		if (entry.API == backend)
		{
			return entry.Factory;
		}
	}
	return nullptr;
}

std::vector<TNgine::Backend> TNgine::RHIBackendRegistry::GetAvailableBackends()
{
	std::vector<Backend> result;

	for (Backend backend : GetPlatformPreference())
	{
		if (IsAvailable(backend))
		{
			result.push_back(backend);
		}
	}

	// Custom/unknown-order backends registered by the user come last.
	std::lock_guard<std::mutex> lock(GetMutex());
	for (const RegistryEntry& entry : GetEntries())
	{
		if (std::find(result.begin(), result.end(), entry.API) == result.end())
		{
			result.push_back(entry.API);
		}
	}

	return result;
}

TNgine::Scope<TNgine::RHIDevice> TNgine::RHIDevice::Create(const RHIDeviceDesc& desc)
{
	std::vector<Backend> candidates;

	if (desc.API == Backend::Auto)
	{
		candidates = RHIBackendRegistry::GetAvailableBackends();
	}
	else
	{
		candidates.push_back(desc.API);

		// Requested backend failing is not fatal: fall back to the others.
		for (Backend other : RHIBackendRegistry::GetAvailableBackends())
		{
			if (other != desc.API)
			{
				candidates.push_back(other);
			}
		}
	}

	if (candidates.empty())
	{
		CLOG_ERROR("RHI: no rendering backend was compiled in (enable ENGINE_ENABLE_VULKAN / _D3D12 / _OPENGL)");
		return nullptr;
	}

	for (Backend backend : candidates)
	{
		RHIDeviceFactory factory = RHIBackendRegistry::GetFactory(backend);
		if (!factory)
		{
			CLOG_WARN("RHI: backend {} is not available in this build", ToString(backend));
			continue;
		}

		CLOG_INFO("RHI: creating {} device", ToString(backend));

		RHIDeviceDesc backendDesc = desc;
		backendDesc.API = backend;

		if (Scope<RHIDevice> device = factory(backendDesc))
		{
			return device;
		}

		CLOG_WARN("RHI: {} device creation failed, trying next backend", ToString(backend));
	}

	CLOG_ERROR("RHI: could not create any rendering device");
	return nullptr;
}
