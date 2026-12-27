#include "VulkanDevice.h"
#include "VulkanBackend.h"

#include <Platform/Window/IWindow.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <filesystem>

// vulkan.hpp's default dynamic dispatcher storage (required once when VK_NO_PROTOTYPES is set).
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE

namespace TNgine::Vulkan
{
	namespace
	{
		constexpr const char* kValidationLayer = "VK_LAYER_KHRONOS_validation";
		constexpr const char* kPortabilitySubsetExtension = "VK_KHR_portability_subset";

		bool HasExtension(const std::vector<vk::ExtensionProperties>& available, const char* name)
		{
			return std::any_of(available.begin(), available.end(), [name](const vk::ExtensionProperties& p) { return std::strcmp(p.extensionName, name) == 0; });
		}

		std::string VersionString(uint32 version)
		{
			return std::to_string(VK_API_VERSION_MAJOR(version)) + "." + std::to_string(VK_API_VERSION_MINOR(version)) + "." + std::to_string(VK_API_VERSION_PATCH(version));
		}

		Scope<RHIDevice> CreateVulkanDevice(const RHIDeviceDesc& desc)
		{
			try
			{
				auto device = std::make_unique<VulkanDevice>();
				if (device->Initialize(desc))
				{
					return device;
				}
			}
			catch (const std::exception& e)
			{
				// The loader itself (vulkan-1.dll) is opened by the constructor: no driver, no loader.
				CLOG_ERROR("[Vulkan] not available: {}", e.what());
			}
			return nullptr;
		}
	}

	void RegisterBackend()
	{
		RHIBackendRegistry::Register(Backend::Vulkan, &CreateVulkanDevice);
	}
}

using namespace TNgine;
using namespace TNgine::Vulkan;

VulkanDevice::~VulkanDevice()
{
	if (!*m_Device)
	{
		return;
	}

	WaitIdle();
	SavePipelineCache();

	m_BackBuffers.clear();
	m_WhiteTexture.reset();
	FlushDeletionQueue(true);

	if (m_Allocator)
	{
		vmaDestroyAllocator(m_Allocator);
		m_Allocator = nullptr;
	}
	// raii members are destroyed in reverse declaration order (swapchain -> device -> surface -> instance).
}

bool VulkanDevice::Initialize(const RHIDeviceDesc& desc)
{
	if (!desc.Window)
	{
		CLOG_ERROR("[Vulkan] a window is required");
		return false;
	}

	m_Window = desc.Window;
	m_VSync = desc.VSync;
	m_FramesInFlight = std::clamp(desc.FramesInFlight, 1u, 4u);
	m_PipelineCachePath = desc.PipelineCachePath;

	try
	{
		if (!CreateInstance(desc)) return false;
		if (!CreateSurface()) return false;
		if (!PickPhysicalDevice()) return false;
		if (!CreateLogicalDevice()) return false;
		if (!CreateAllocator()) return false;
		if (!CreateBindless()) return false;

		LoadPipelineCache();
		CreateFrameResources();

		// Bindless slot 0: 1x1 white texture (safe default for "no texture").
		const uint32 white = 0xFFFFFFFFu;
		TextureDesc whiteDesc;
		whiteDesc.Format = RHIFormat::RGBA8_UNORM;
		whiteDesc.Usage = TextureUsage::Sampled | TextureUsage::TransferDst;
		whiteDesc.InitialData = &white;
		whiteDesc.DebugName = "Default White";
		m_WhiteTexture = CreateTexture(whiteDesc);

		if (!CreateSwapchain())
		{
			// Minimized at startup is fine: the swapchain is created on the first visible frame.
			m_SwapchainDirty = true;
		}
	}
	catch (const std::exception& e)
	{
		// Vulkan loader missing, driver too old, ...: let the RHI fall back to another backend.
		CLOG_ERROR("[Vulkan] initialization failed: {}", e.what());
		return false;
	}

	CLOG_INFO("[Vulkan] {} | Vulkan {} | {} frames in flight", m_AdapterInfo.Name, m_AdapterInfo.APIVersion, m_FramesInFlight);
	return true;
}

// ------------------------------------------------------------------------------------------------
// Instance / device
// ------------------------------------------------------------------------------------------------

bool VulkanDevice::CreateInstance(const RHIDeviceDesc& desc)
{
	const uint32 loaderVersion = m_Context.enumerateInstanceVersion();
	if (loaderVersion < VK_API_VERSION_1_2)
	{
		CLOG_ERROR("[Vulkan] loader version {} is too old (1.2 required)", VersionString(loaderVersion));
		return false;
	}
	m_InstanceApiVersion = std::min(loaderVersion, static_cast<uint32>(VK_API_VERSION_1_3));

	const auto availableExtensions = m_Context.enumerateInstanceExtensionProperties();
	const auto availableLayers = m_Context.enumerateInstanceLayerProperties();

	std::vector<const char*> extensions = m_Window->GetRequiredVulkanInstanceExtensions();
	if (extensions.empty())
	{
		CLOG_ERROR("[Vulkan] the window system cannot present with Vulkan");
		return false;
	}

	for (const char* ext : extensions)
	{
		if (!HasExtension(availableExtensions, ext))
		{
			CLOG_ERROR("[Vulkan] required instance extension missing: {}", ext);
			return false;
		}
	}

	std::vector<const char*> layers;

	if (desc.EnableValidation)
	{
		const bool hasLayer = std::any_of(availableLayers.begin(), availableLayers.end(),
			[](const vk::LayerProperties& l) { return std::strcmp(l.layerName, kValidationLayer) == 0; });

		if (hasLayer)
		{
			layers.push_back(kValidationLayer);
			m_ValidationEnabled = true;
		}
		else
		{
			CLOG_WARN("[Vulkan] validation requested but {} is not installed (install the Vulkan SDK)", kValidationLayer);
		}
	}

	// Debug utils also gives object names and command labels in RenderDoc/Nsight.
	if (HasExtension(availableExtensions, vk::EXTDebugUtilsExtensionName))
	{
		extensions.push_back(vk::EXTDebugUtilsExtensionName);
		m_DebugUtilsEnabled = true;
	}

	// MoltenVK (macOS/iOS) only exposes its devices with portability enumeration.
	vk::InstanceCreateFlags flags;
	if (HasExtension(availableExtensions, vk::KHRPortabilityEnumerationExtensionName))
	{
		extensions.push_back(vk::KHRPortabilityEnumerationExtensionName);
		flags |= vk::InstanceCreateFlagBits::eEnumeratePortabilityKHR;
		m_PortabilityEnumeration = true;
	}

	const vk::ApplicationInfo appInfo{
		.pApplicationName = "TNgine Application",
		.applicationVersion = VK_MAKE_API_VERSION(0, 1, 0, 0),
		.pEngineName = "TNgine",
		.engineVersion = VK_MAKE_API_VERSION(0, 0, 1, 0),
		.apiVersion = m_InstanceApiVersion
	};

	const vk::InstanceCreateInfo createInfo{
		.flags = flags,
		.pApplicationInfo = &appInfo,
		.enabledLayerCount = static_cast<uint32>(layers.size()),
		.ppEnabledLayerNames = layers.data(),
		.enabledExtensionCount = static_cast<uint32>(extensions.size()),
		.ppEnabledExtensionNames = extensions.data()
	};

	m_Instance = vk::raii::Instance(m_Context, createInfo);

	if (m_ValidationEnabled && m_DebugUtilsEnabled)
	{
		const vk::DebugUtilsMessengerCreateInfoEXT messengerInfo{
			.messageSeverity = vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning | vk::DebugUtilsMessageSeverityFlagBitsEXT::eError,
			.messageType = vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral | vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation | vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance,
			.pfnUserCallback = &DebugCallback
		};
		m_DebugMessenger = m_Instance.createDebugUtilsMessengerEXT(messengerInfo);
	}

	return true;
}

VKAPI_ATTR vk::Bool32 VKAPI_CALL VulkanDevice::DebugCallback(vk::DebugUtilsMessageSeverityFlagBitsEXT severity, vk::DebugUtilsMessageTypeFlagsEXT type,
	const vk::DebugUtilsMessengerCallbackDataEXT* callbackData, void* /*userData*/)
{
	if (severity >= vk::DebugUtilsMessageSeverityFlagBitsEXT::eError)
	{
		CLOG_ERROR("[Vulkan] {}: {}", vk::to_string(type), callbackData->pMessage);
	}
	else if (severity >= vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning)
	{
		CLOG_WARN("[Vulkan] {}: {}", vk::to_string(type), callbackData->pMessage);
	}
	return vk::False;
}

bool VulkanDevice::CreateSurface()
{
	VkSurfaceKHR surface = VK_NULL_HANDLE;

	if (!m_Window->CreateVulkanSurface(static_cast<void*>(static_cast<VkInstance>(*m_Instance)), &surface))
	{
		CLOG_ERROR("[Vulkan] failed to create window surface");
		return false;
	}

	m_Surface = vk::raii::SurfaceKHR(m_Instance, surface);
	return true;
}

bool VulkanDevice::PickPhysicalDevice()
{
	std::vector<vk::raii::PhysicalDevice> devices = m_Instance.enumeratePhysicalDevices();

	if (devices.empty())
	{
		CLOG_ERROR("[Vulkan] no GPU with Vulkan support found");
		return false;
	}

	int64 bestScore = -1;
	size_t bestIndex = 0;
	uint32 bestQueueFamily = ~0u;

	for (size_t i = 0; i < devices.size(); ++i)
	{
		const vk::raii::PhysicalDevice& device = devices[i];
		const vk::PhysicalDeviceProperties props = device.getProperties();
		const auto extensions = device.enumerateDeviceExtensionProperties();
		const std::string version = VersionString(props.apiVersion);

		auto reject = [&](const char* reason)
		{
			CLOG_WARN("[Vulkan] GPU '{}' (its driver gives Vulkan {}) cannot be used: {}", props.deviceName.data(), version, reason);
		};

		if (props.apiVersion < VK_API_VERSION_1_2)
		{
			reject("Vulkan 1.2 required");
			continue;
		}

		if (!HasExtension(extensions, vk::KHRSwapchainExtensionName))
		{
			reject("no swapchain support");
			continue;
		}

		// Dynamic rendering: core in 1.3, extension on 1.2 drivers (e.g. older MoltenVK).
		const bool core13 = props.apiVersion >= VK_API_VERSION_1_3 && m_InstanceApiVersion >= VK_API_VERSION_1_3;
		if (!core13 && !HasExtension(extensions, vk::KHRDynamicRenderingExtensionName))
		{
			reject("dynamic rendering not supported");
			continue;
		}

		auto features = device.getFeatures2<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceDynamicRenderingFeatures, vk::PhysicalDeviceVulkan12Features>();
		if (!features.get<vk::PhysicalDeviceDynamicRenderingFeatures>().dynamicRendering)
		{
			reject("dynamic rendering feature disabled");
			continue;
		}

		// Bindless resources (descriptor indexing, core 1.2 but optional features).
		const auto& v12 = features.get<vk::PhysicalDeviceVulkan12Features>();
		std::string missing;
		auto need = [&](vk::Bool32 available, const char* name)
		{
			if (!available) missing += (missing.empty() ? "" : ", ") + std::string(name);
		};
		need(v12.descriptorIndexing, "descriptorIndexing");
		need(v12.runtimeDescriptorArray, "runtimeDescriptorArray");
		need(v12.descriptorBindingPartiallyBound, "descriptorBindingPartiallyBound");
		need(v12.descriptorBindingSampledImageUpdateAfterBind, "descriptorBindingSampledImageUpdateAfterBind");
		need(v12.descriptorBindingUpdateUnusedWhilePending, "descriptorBindingUpdateUnusedWhilePending");
		need(v12.shaderSampledImageArrayNonUniformIndexing, "shaderSampledImageArrayNonUniformIndexing");
		need(v12.descriptorBindingStorageBufferUpdateAfterBind, "descriptorBindingStorageBufferUpdateAfterBind");
		if (!missing.empty())
		{
			reject(("bindless not supported, missing " + missing).c_str());
			continue;
		}

		// One queue family able to do graphics and present (true on every desktop GPU).
		uint32 queueFamily = ~0u;
		const auto families = device.getQueueFamilyProperties();
		for (uint32 f = 0; f < static_cast<uint32>(families.size()); ++f)
		{
			if ((families[f].queueFlags & vk::QueueFlagBits::eGraphics) && device.getSurfaceSupportKHR(f, *m_Surface))
			{
				queueFamily = f;
				break;
			}
		}

		if (queueFamily == ~0u)
		{
			reject("no graphics+present queue");
			continue;
		}

		int64 score = 0;
		switch (props.deviceType)
		{
		case vk::PhysicalDeviceType::eDiscreteGpu:   score += 100000; break;
		case vk::PhysicalDeviceType::eIntegratedGpu: score += 10000; break;
		case vk::PhysicalDeviceType::eVirtualGpu:    score += 1000; break;
		default: break;
		}
		score += props.limits.maxImageDimension2D;

		CLOG_INFO("[Vulkan] found GPU '{}' (score {})", props.deviceName.data(), score);

		if (score > bestScore)
		{
			bestScore = score;
			bestIndex = i;
			bestQueueFamily = queueFamily;
		}
	}

	if (bestScore < 0)
	{
		CLOG_ERROR("[Vulkan] no suitable GPU found");
		return false;
	}

	m_PhysicalDevice = std::move(devices[bestIndex]);
	m_GraphicsQueueFamily = bestQueueFamily;

	const vk::PhysicalDeviceProperties props = m_PhysicalDevice.getProperties();
	const vk::PhysicalDeviceFeatures features = m_PhysicalDevice.getFeatures();
	const vk::PhysicalDeviceMemoryProperties memory = m_PhysicalDevice.getMemoryProperties();

	m_DeviceApiVersion = std::min({ props.apiVersion, m_InstanceApiVersion, static_cast<uint32>(VK_API_VERSION_1_3) });
	m_UseKHRDynamicRendering = m_DeviceApiVersion < VK_API_VERSION_1_3;

	m_AdapterInfo.Name = props.deviceName.data();
	m_AdapterInfo.APIVersion = VersionString(props.apiVersion);
	m_AdapterInfo.DriverVersion = std::to_string(props.driverVersion);
	m_AdapterInfo.VendorID = props.vendorID;
	m_AdapterInfo.DeviceID = props.deviceID;
	switch (props.deviceType)
	{
	case vk::PhysicalDeviceType::eDiscreteGpu:   m_AdapterInfo.Type = AdapterType::Discrete; break;
	case vk::PhysicalDeviceType::eIntegratedGpu: m_AdapterInfo.Type = AdapterType::Integrated; break;
	case vk::PhysicalDeviceType::eVirtualGpu:    m_AdapterInfo.Type = AdapterType::Virtual; break;
	case vk::PhysicalDeviceType::eCpu:           m_AdapterInfo.Type = AdapterType::CPU; break;
	default:                                     m_AdapterInfo.Type = AdapterType::Unknown; break;
	}
	for (uint32 h = 0; h < memory.memoryHeapCount; ++h)
	{
		if (memory.memoryHeaps[h].flags & vk::MemoryHeapFlagBits::eDeviceLocal)
		{
			m_AdapterInfo.DedicatedVideoMemory += memory.memoryHeaps[h].size;
		}
	}

	m_Capabilities.MaxTextureSize = props.limits.maxImageDimension2D;
	m_Capabilities.MaxPushConstantSize = props.limits.maxPushConstantsSize;
	m_Capabilities.SamplerAnisotropy = features.samplerAnisotropy == VK_TRUE;
	m_Capabilities.MaxSamplerAnisotropy = props.limits.maxSamplerAnisotropy;
	m_Capabilities.WireframeFill = features.fillModeNonSolid == VK_TRUE;
	m_Capabilities.MultiDrawIndirect = features.multiDrawIndirect == VK_TRUE;
	m_Capabilities.BlockCompression = features.textureCompressionBC == VK_TRUE;

	return true;
}

bool VulkanDevice::CreateLogicalDevice()
{
	const auto available = m_PhysicalDevice.enumerateDeviceExtensionProperties();
	const vk::PhysicalDeviceFeatures supported = m_PhysicalDevice.getFeatures();
	const auto supported12 = m_PhysicalDevice.getFeatures2<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan12Features>()
		.get<vk::PhysicalDeviceVulkan12Features>();

	std::vector<const char*> extensions = { vk::KHRSwapchainExtensionName };

	if (m_UseKHRDynamicRendering)
	{
		extensions.push_back(vk::KHRDynamicRenderingExtensionName);
	}

	// Must be enabled when exposed (MoltenVK).
	if (HasExtension(available, kPortabilitySubsetExtension))
	{
		extensions.push_back(kPortabilitySubsetExtension);
		m_PortabilitySubset = true;
	}

	vk::StructureChain<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceDynamicRenderingFeatures, vk::PhysicalDeviceVulkan12Features> featureChain = {
		vk::PhysicalDeviceFeatures2{
			.features = vk::PhysicalDeviceFeatures{
				.multiDrawIndirect = supported.multiDrawIndirect,
				.fillModeNonSolid = supported.fillModeNonSolid,
				.samplerAnisotropy = supported.samplerAnisotropy,
				.textureCompressionBC = supported.textureCompressionBC,
			}
		},
		vk::PhysicalDeviceDynamicRenderingFeatures{ .dynamicRendering = vk::True },
		vk::PhysicalDeviceVulkan12Features{
			.descriptorIndexing = vk::True,
			.shaderSampledImageArrayNonUniformIndexing = vk::True,
			.shaderStorageBufferArrayNonUniformIndexing = supported12.shaderStorageBufferArrayNonUniformIndexing,
			.descriptorBindingSampledImageUpdateAfterBind = vk::True,
			.descriptorBindingStorageBufferUpdateAfterBind = vk::True,
			.descriptorBindingUpdateUnusedWhilePending = vk::True,
			.descriptorBindingPartiallyBound = vk::True,
			.runtimeDescriptorArray = vk::True
		}
	};

	const float32 priority = 1.0f;
	const vk::DeviceQueueCreateInfo queueInfo{
		.queueFamilyIndex = m_GraphicsQueueFamily,
		.queueCount = 1,
		.pQueuePriorities = &priority
	};

	const vk::DeviceCreateInfo createInfo{
		.pNext = &featureChain.get<vk::PhysicalDeviceFeatures2>(),
		.queueCreateInfoCount = 1,
		.pQueueCreateInfos = &queueInfo,
		.enabledExtensionCount = static_cast<uint32>(extensions.size()),
		.ppEnabledExtensionNames = extensions.data()
	};

	m_Device = vk::raii::Device(m_PhysicalDevice, createInfo);
	m_GraphicsQueue = m_Device.getQueue(m_GraphicsQueueFamily, 0);

	return true;
}

bool VulkanDevice::CreateAllocator()
{
	VmaVulkanFunctions functions{};
	functions.vkGetInstanceProcAddr = m_Context.getDispatcher()->vkGetInstanceProcAddr;
	functions.vkGetDeviceProcAddr = m_Instance.getDispatcher()->vkGetDeviceProcAddr;

	VmaAllocatorCreateInfo info{};
	info.vulkanApiVersion = m_DeviceApiVersion;
	info.physicalDevice = static_cast<VkPhysicalDevice>(*m_PhysicalDevice);
	info.device = static_cast<VkDevice>(*m_Device);
	info.instance = static_cast<VkInstance>(*m_Instance);
	info.pVulkanFunctions = &functions;

	if (vmaCreateAllocator(&info, &m_Allocator) != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] failed to create memory allocator");
		return false;
	}
	return true;
}

bool VulkanDevice::CreateBindless()
{
	auto props = m_PhysicalDevice.getProperties2<vk::PhysicalDeviceProperties2, vk::PhysicalDeviceVulkan12Properties>();
	const auto& v12 = props.get<vk::PhysicalDeviceVulkan12Properties>();

	uint32 maxTextures = std::min({ 16384u, v12.maxDescriptorSetUpdateAfterBindSampledImages, v12.maxPerStageDescriptorUpdateAfterBindSampledImages });
	uint32 maxSamplers = std::min({ 256u, v12.maxDescriptorSetUpdateAfterBindSamplers, v12.maxPerStageDescriptorUpdateAfterBindSamplers });
	uint32 maxBuffers = std::min({ 4096u, v12.maxDescriptorSetUpdateAfterBindStorageBuffers, v12.maxPerStageDescriptorUpdateAfterBindStorageBuffers });

	// All tables count against the per-stage resource limit.
	if (maxTextures + maxSamplers + maxBuffers > v12.maxPerStageUpdateAfterBindResources)
	{
		maxTextures = v12.maxPerStageUpdateAfterBindResources - maxSamplers - maxBuffers;
	}

	if (!m_Bindless.Initialize(m_Device, maxTextures, maxSamplers, maxBuffers))
	{
		return false;
	}

	m_Capabilities.Bindless = true;
	m_Capabilities.MaxBindlessTextures = maxTextures;
	m_Capabilities.MaxBindlessSamplers = maxSamplers;
	m_Capabilities.MaxBindlessBuffers = maxBuffers;
	m_Capabilities.MaxPushConstantSize = kPushConstantSize;
	return true;
}

void VulkanDevice::CreateFrameResources()
{
	m_Frames.clear();
	m_Frames.resize(m_FramesInFlight);

	// Timestamps need a queue that supports them and a non-zero tick period.
	{
		const auto families = m_PhysicalDevice.getQueueFamilyProperties();
		const uint32 validBits = m_GraphicsQueueFamily < families.size() ? families[m_GraphicsQueueFamily].timestampValidBits : 0;
		const float period = m_PhysicalDevice.getProperties().limits.timestampPeriod;
		m_Timestamps = validBits > 0 && period > 0.0f;
		m_TimestampPeriod = period;
		m_TimestampMask = validBits >= 64 ? ~0ull : ((1ull << validBits) - 1ull);
		m_Capabilities.Timestamps = m_Timestamps;
	}

	for (FrameData& frame : m_Frames)
	{
		frame.CommandPool = vk::raii::CommandPool(m_Device, vk::CommandPoolCreateInfo{
			.flags = vk::CommandPoolCreateFlagBits::eTransient,
			.queueFamilyIndex = m_GraphicsQueueFamily
		});

		vk::raii::CommandBuffers buffers(m_Device, vk::CommandBufferAllocateInfo{
			.commandPool = *frame.CommandPool,
			.level = vk::CommandBufferLevel::ePrimary,
			.commandBufferCount = 1
		});
		frame.CommandBuffer = std::move(buffers[0]);

		frame.InFlight = vk::raii::Fence(m_Device, vk::FenceCreateInfo{ .flags = vk::FenceCreateFlagBits::eSignaled });
		frame.ImageAvailable = vk::raii::Semaphore(m_Device, vk::SemaphoreCreateInfo{});
		if (m_Timestamps)
		{
			frame.Timestamps = vk::raii::QueryPool(m_Device, vk::QueryPoolCreateInfo{
				.queryType = vk::QueryType::eTimestamp,
				.queryCount = kMaxTimestamps
			});
		}
	}

	m_UploadPool = vk::raii::CommandPool(m_Device, vk::CommandPoolCreateInfo{
		.flags = vk::CommandPoolCreateFlagBits::eTransient,
		.queueFamilyIndex = m_GraphicsQueueFamily
	});
	m_UploadFence = vk::raii::Fence(m_Device, vk::FenceCreateInfo{});
}

// ------------------------------------------------------------------------------------------------
// Swapchain
// ------------------------------------------------------------------------------------------------

bool VulkanDevice::CreateSwapchain()
{
	uint32 width = 0, height = 0;
	m_Window->GetFramebufferSize(width, height);

	if (width == 0 || height == 0)
	{
		return false;
	}

	const vk::SurfaceCapabilitiesKHR caps = m_PhysicalDevice.getSurfaceCapabilitiesKHR(*m_Surface);
	const auto formats = m_PhysicalDevice.getSurfaceFormatsKHR(*m_Surface);
	const auto presentModes = m_PhysicalDevice.getSurfacePresentModesKHR(*m_Surface);

	// sRGB back buffer: shaders output linear colour, the hardware encodes.
	m_SurfaceFormat = formats[0];
	for (vk::Format preferred : { vk::Format::eB8G8R8A8Srgb, vk::Format::eR8G8B8A8Srgb })
	{
		auto it = std::find_if(formats.begin(), formats.end(), [preferred](const vk::SurfaceFormatKHR& f)
		{
			return f.format == preferred && f.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear;
		});
		if (it != formats.end())
		{
			m_SurfaceFormat = *it;
			break;
		}
	}
	m_SwapchainFormat = FromVkFormat(m_SurfaceFormat.format);

	auto hasMode = [&](vk::PresentModeKHR mode) { return std::find(presentModes.begin(), presentModes.end(), mode) != presentModes.end(); };

	vk::PresentModeKHR presentMode = vk::PresentModeKHR::eFifo; // always supported, vsync
	if (!m_VSync)
	{
		if (hasMode(vk::PresentModeKHR::eMailbox))        presentMode = vk::PresentModeKHR::eMailbox;
		else if (hasMode(vk::PresentModeKHR::eImmediate)) presentMode = vk::PresentModeKHR::eImmediate;
	}

	if (caps.currentExtent.width != std::numeric_limits<uint32>::max())
	{
		m_SwapchainExtent = caps.currentExtent;
	}
	else
	{
		m_SwapchainExtent = vk::Extent2D{
			std::clamp(width, caps.minImageExtent.width, caps.maxImageExtent.width),
			std::clamp(height, caps.minImageExtent.height, caps.maxImageExtent.height)
		};
	}

	if (m_SwapchainExtent.width == 0 || m_SwapchainExtent.height == 0)
	{
		return false;
	}

	uint32 imageCount = std::max(3u, caps.minImageCount);
	if (caps.maxImageCount > 0)
	{
		imageCount = std::min(imageCount, caps.maxImageCount);
	}

	vk::CompositeAlphaFlagBitsKHR compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque;
	for (vk::CompositeAlphaFlagBitsKHR candidate : { vk::CompositeAlphaFlagBitsKHR::eOpaque, vk::CompositeAlphaFlagBitsKHR::eInherit,
		vk::CompositeAlphaFlagBitsKHR::ePreMultiplied, vk::CompositeAlphaFlagBitsKHR::ePostMultiplied })
	{
		if (caps.supportedCompositeAlpha & candidate)
		{
			compositeAlpha = candidate;
			break;
		}
	}

	vk::ImageUsageFlags usage = vk::ImageUsageFlagBits::eColorAttachment;
	if (caps.supportedUsageFlags & vk::ImageUsageFlagBits::eTransferDst)
	{
		usage |= vk::ImageUsageFlagBits::eTransferDst;
	}

	const vk::SwapchainCreateInfoKHR createInfo{
		.surface = *m_Surface,
		.minImageCount = imageCount,
		.imageFormat = m_SurfaceFormat.format,
		.imageColorSpace = m_SurfaceFormat.colorSpace,
		.imageExtent = m_SwapchainExtent,
		.imageArrayLayers = 1,
		.imageUsage = usage,
		.imageSharingMode = vk::SharingMode::eExclusive,
		.preTransform = caps.currentTransform,
		.compositeAlpha = compositeAlpha,
		.presentMode = presentMode,
		.clipped = vk::True,
		.oldSwapchain = *m_Swapchain
	};

	// Assigning destroys the old swapchain *after* the new one was created from it.
	m_Swapchain = vk::raii::SwapchainKHR(m_Device, createInfo);

	const std::vector<vk::Image> images = m_Swapchain.getImages();

	m_BackBuffers.clear();
	m_RenderFinished.clear();

	for (size_t i = 0; i < images.size(); ++i)
	{
		TextureDesc desc;
		desc.Width = m_SwapchainExtent.width;
		desc.Height = m_SwapchainExtent.height;
		desc.Format = m_SwapchainFormat;
		desc.Usage = TextureUsage::RenderTarget | TextureUsage::TransferDst;
		desc.DebugName = "BackBuffer " + std::to_string(i);

		m_BackBuffers.push_back(std::make_unique<VulkanTexture>(*this, images[i], desc));
		m_RenderFinished.emplace_back(m_Device, vk::SemaphoreCreateInfo{});
	}

	m_SwapchainDirty = false;

	CLOG_INFO("[Vulkan] swapchain {}x{}, {} images, {}", m_SwapchainExtent.width, m_SwapchainExtent.height, images.size(), vk::to_string(presentMode));
	return true;
}

void VulkanDevice::DestroySwapchainResources()
{
	m_BackBuffers.clear();
	m_RenderFinished.clear();
}

bool VulkanDevice::RecreateSwapchain()
{
	uint32 width = 0, height = 0;
	m_Window->GetFramebufferSize(width, height);
	if (width == 0 || height == 0)
	{
		return false;
	}

	WaitIdle();
	DestroySwapchainResources();
	FlushDeletionQueue(true);

	return CreateSwapchain();
}

void VulkanDevice::OnResize(uint32 /*width*/, uint32 /*height*/)
{
	m_SwapchainDirty = true;
}

void VulkanDevice::SetVSync(bool enabled)
{
	if (m_VSync != enabled)
	{
		m_VSync = enabled;
		m_SwapchainDirty = true;
	}
}

RHITexture* VulkanDevice::GetBackBuffer()
{
	if (!m_FrameActive || m_ImageIndex >= m_BackBuffers.size())
	{
		return nullptr;
	}
	return m_BackBuffers[m_ImageIndex].get();
}

// ------------------------------------------------------------------------------------------------
// Frame
// ------------------------------------------------------------------------------------------------

bool VulkanDevice::BeginFrame()
{
	TNGINE_ASSERT(!m_FrameActive, "BeginFrame called twice without EndFrame");

	if (m_Window->IsMinimized())
	{
		return false;
	}

	if (m_SwapchainDirty || !*m_Swapchain)
	{
		if (!RecreateSwapchain())
		{
			return false;
		}
	}

	FrameData& frame = m_Frames[m_CurrentFrame];

	// Wait until the GPU finished the frame that last used this slot.
	(void)m_Device.waitForFences({ *frame.InFlight }, vk::True, std::numeric_limits<uint64>::max());

	FlushDeletionQueue(false);

	// The frame that last used this slot is done: its timestamps are ready.
	ReadTimestamps(frame);

	// Raw call: OUT_OF_DATE is an expected result here, not an exception.
	const DeviceDispatcher* disp = GetDispatcher();
	VkResult result = disp->vkAcquireNextImageKHR(static_cast<VkDevice>(*m_Device), static_cast<VkSwapchainKHR>(*m_Swapchain),
		std::numeric_limits<uint64>::max(), static_cast<VkSemaphore>(*frame.ImageAvailable), VK_NULL_HANDLE, &m_ImageIndex);

	if (result == VK_ERROR_OUT_OF_DATE_KHR)
	{
		m_SwapchainDirty = true;
		return false;
	}
	if (result == VK_SUBOPTIMAL_KHR)
	{
		m_SwapchainDirty = true; // still usable this frame
	}
	else if (result != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] vkAcquireNextImageKHR failed ({})", vk::to_string(static_cast<vk::Result>(result)));
		return false;
	}

	// Reset only once we know we will submit, otherwise the next wait would deadlock.
	m_Device.resetFences({ *frame.InFlight });

	frame.CommandPool.reset();
	frame.CommandBuffer.begin(vk::CommandBufferBeginInfo{ .flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit });

	m_CommandList.Reset(&frame.CommandBuffer);
	m_FrameActive = true;

	frame.Scopes.clear();
	frame.OpenScopes.clear();
	frame.QueryCount = 0;
	if (m_Timestamps)
	{
		frame.CommandBuffer.resetQueryPool(*frame.Timestamps, 0, kMaxTimestamps);
		WriteTimestamp(frame, 0);
		frame.QueryCount = 2;
	}
	return true;
}

void VulkanDevice::WriteTimestamp(FrameData& frame, uint32 query)
{
	frame.CommandBuffer.writeTimestamp(vk::PipelineStageFlagBits::eBottomOfPipe, *frame.Timestamps, query);
}

void VulkanDevice::BeginGpuTimer(const char* name)
{
	if (!m_Timestamps || !m_FrameActive) return;
	FrameData& frame = m_Frames[m_CurrentFrame];
	FrameData::TimerScope scope{ .Name = name, .Depth = static_cast<uint32>(frame.OpenScopes.size()) };
	if (frame.QueryCount + 2 <= kMaxTimestamps)
	{
		scope.Begin = frame.QueryCount;
		scope.End = frame.QueryCount + 1;
		frame.QueryCount += 2;
		WriteTimestamp(frame, scope.Begin);
	}
	else
	{
		scope.Begin = scope.End = ~0u;   // out of queries: kept for nesting, not timed
	}
	frame.OpenScopes.push_back(static_cast<uint32>(frame.Scopes.size()));
	frame.Scopes.push_back(std::move(scope));
}

void VulkanDevice::EndGpuTimer()
{
	if (!m_Timestamps || !m_FrameActive) return;
	FrameData& frame = m_Frames[m_CurrentFrame];
	if (frame.OpenScopes.empty()) return;
	const FrameData::TimerScope& scope = frame.Scopes[frame.OpenScopes.back()];
	frame.OpenScopes.pop_back();
	if (scope.End != ~0u) WriteTimestamp(frame, scope.End);
}

void VulkanDevice::ReadTimestamps(FrameData& frame)
{
	if (!m_Timestamps || frame.QueryCount < 2) return;

	// The slot's fence was waited on, so every query is available.
	std::vector<uint64> ticks(frame.QueryCount, 0);
	const vk::Result result = static_cast<vk::Result>(GetDispatcher()->vkGetQueryPoolResults(static_cast<VkDevice>(*m_Device),
		static_cast<VkQueryPool>(*frame.Timestamps), 0, frame.QueryCount, ticks.size() * sizeof(uint64), ticks.data(), sizeof(uint64),
		VK_QUERY_RESULT_64_BIT));
	frame.QueryCount = 0;
	if (result != vk::Result::eSuccess) return;

	const auto toMs = [&](uint32 begin, uint32 end) -> float
	{
		const uint64 delta = (ticks[end] - ticks[begin]) & m_TimestampMask;
		return static_cast<float>(static_cast<double>(delta) * m_TimestampPeriod * 1e-6);
	};
	m_GpuFrameTime = toMs(0, 1);
	m_GpuTimings.clear();
	for (const FrameData::TimerScope& scope : frame.Scopes)
	{
		if (scope.End == ~0u || scope.End >= ticks.size()) continue;
		m_GpuTimings.push_back({ scope.Name, scope.Depth, toMs(scope.Begin, scope.End) });
	}
}

void VulkanDevice::EndFrame()
{
	if (!m_FrameActive)
	{
		return;
	}

	FrameData& frame = m_Frames[m_CurrentFrame];
	VulkanTexture& backBuffer = *m_BackBuffers[m_ImageIndex];

	m_CommandList.TransitionTexture(backBuffer, vk::ImageLayout::ePresentSrcKHR);
	if (m_Timestamps)
	{
		while (!frame.OpenScopes.empty()) EndGpuTimer();   // unbalanced labels: close them
		WriteTimestamp(frame, 1);
	}
	frame.CommandBuffer.end();

	const vk::Semaphore waitSemaphore = *frame.ImageAvailable;
	const vk::Semaphore signalSemaphore = *m_RenderFinished[m_ImageIndex];
	const vk::CommandBuffer commandBuffer = *frame.CommandBuffer;
	const vk::PipelineStageFlags waitStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;

	const vk::SubmitInfo submitInfo{
		.waitSemaphoreCount = 1,
		.pWaitSemaphores = &waitSemaphore,
		.pWaitDstStageMask = &waitStage,
		.commandBufferCount = 1,
		.pCommandBuffers = &commandBuffer,
		.signalSemaphoreCount = 1,
		.pSignalSemaphores = &signalSemaphore
	};

	m_GraphicsQueue.submit(submitInfo, *frame.InFlight);

	const VkSemaphore presentWait = static_cast<VkSemaphore>(signalSemaphore);
	const VkSwapchainKHR swapchain = static_cast<VkSwapchainKHR>(*m_Swapchain);

	VkPresentInfoKHR presentInfo{};
	presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
	presentInfo.waitSemaphoreCount = 1;
	presentInfo.pWaitSemaphores = &presentWait;
	presentInfo.swapchainCount = 1;
	presentInfo.pSwapchains = &swapchain;
	presentInfo.pImageIndices = &m_ImageIndex;

	VkResult result = GetDispatcher()->vkQueuePresentKHR(static_cast<VkQueue>(*m_GraphicsQueue), &presentInfo);

	if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
	{
		m_SwapchainDirty = true;
	}
	else if (result != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] vkQueuePresentKHR failed ({})", vk::to_string(static_cast<vk::Result>(result)));
	}

	m_FrameActive = false;
	++m_FrameIndex;
	m_CurrentFrame = (m_CurrentFrame + 1) % m_FramesInFlight;
}

void VulkanDevice::WaitIdle()
{
	if (*m_Device)
	{
		m_Device.waitIdle();
	}
}

// ------------------------------------------------------------------------------------------------
// Resources
// ------------------------------------------------------------------------------------------------

Ref<RHIBuffer> VulkanDevice::CreateBuffer(const BufferDesc& desc)
{
	auto buffer = std::make_shared<VulkanBuffer>(*this, desc);
	return buffer->IsValid() ? buffer : nullptr;
}

Ref<RHITexture> VulkanDevice::CreateTexture(const TextureDesc& desc)
{
	auto texture = std::make_shared<VulkanTexture>(*this, desc);
	return texture->IsValid() ? texture : nullptr;
}

Ref<RHISampler> VulkanDevice::CreateSampler(const SamplerDesc& desc)
{
	auto sampler = std::make_shared<VulkanSampler>(*this, desc);
	return sampler->IsValid() ? sampler : nullptr;
}

void VulkanDevice::TransitionTextureImmediate(VulkanTexture& texture, vk::ImageLayout layout)
{
	ImmediateSubmit([&](vk::raii::CommandBuffer& cmd)
	{
		RecordTextureTransition(cmd, texture, layout);
	});
}

void VulkanDevice::UploadTexture(RHITexture* texture, const void* data, const TextureRegion& region)
{
	auto* vkTexture = static_cast<VulkanTexture*>(texture);
	if (!vkTexture || !data)
	{
		return;
	}

	const TextureDesc& desc = vkTexture->GetDesc();
	const uint32 mipWidth = std::max(1u, desc.Width >> region.MipLevel);
	const uint32 mipHeight = std::max(1u, desc.Height >> region.MipLevel);
	const uint32 width = region.Width ? region.Width : mipWidth;
	const uint32 height = region.Height ? region.Height : mipHeight;
	const uint32 texelSize = GetFormatSize(desc.Format);

	const uint32 blockSize = GetFormatBlockSize(desc.Format);   // (its regions: whole blocks, or up to the border)

	if ((texelSize == 0 && blockSize == 0) || IsDepthFormat(desc.Format))
	{
		CLOG_ERROR("[Vulkan] UploadTexture: unsupported format for '{}'", desc.DebugName);
		return;
	}
	if (region.X + width > mipWidth || region.Y + height > mipHeight)
	{
		CLOG_ERROR("[Vulkan] UploadTexture: region out of bounds for '{}'", desc.DebugName);
		return;
	}

	const DeviceSize size = blockSize ? static_cast<DeviceSize>((width + 3) / 4) * ((height + 3) / 4) * blockSize : static_cast<DeviceSize>(width) * height * texelSize;

	BufferDesc stagingDesc;
	stagingDesc.Size = size;
	stagingDesc.Usage = BufferUsage::TransferSrc;
	stagingDesc.Memory = MemoryUsage::CPUToGPU;
	stagingDesc.InitialData = data;
	stagingDesc.DebugName = desc.DebugName + " (upload)";

	VulkanBuffer staging(*this, stagingDesc);
	if (!staging.IsValid())
	{
		return;
	}

	const bool sampled = HasFlag(desc.Usage, TextureUsage::Sampled);
	const vk::ImageLayout finalLayout = sampled ? vk::ImageLayout::eShaderReadOnlyOptimal : vk::ImageLayout::eTransferDstOptimal;

	ImmediateSubmit([&](vk::raii::CommandBuffer& cmd)
	{
		RecordTextureTransition(cmd, *vkTexture, vk::ImageLayout::eTransferDstOptimal);

		cmd.copyBufferToImage(staging.GetHandle(), vkTexture->GetImage(), vk::ImageLayout::eTransferDstOptimal, vk::BufferImageCopy{
			.bufferOffset = 0,
			.bufferRowLength = 0,
			.bufferImageHeight = 0,
			.imageSubresource = { .aspectMask = vk::ImageAspectFlagBits::eColor, .mipLevel = region.MipLevel, .baseArrayLayer = region.ArrayLayer, .layerCount = 1 },
			.imageOffset = { static_cast<int32>(region.X), static_cast<int32>(region.Y), 0 },
			.imageExtent = { width, height, 1 }
		});

		RecordTextureTransition(cmd, *vkTexture, finalLayout);
	});
}

bool VulkanDevice::ReadTexture(RHITexture* texture, std::vector<uint8>& out)
{
	auto* vkTexture = static_cast<VulkanTexture*>(texture);
	if (!vkTexture) return false;
	const TextureDesc& desc = vkTexture->GetDesc();
	const uint32 texelSize = GetFormatSize(desc.Format);
	if (texelSize == 0 || IsDepthFormat(desc.Format) || !HasFlag(desc.Usage, TextureUsage::TransferSrc)) return false;
	WaitIdle();   // what renders into it is done

	BufferDesc stagingDesc;
	stagingDesc.Size = static_cast<DeviceSize>(desc.Width) * desc.Height * texelSize;
	stagingDesc.Usage = BufferUsage::TransferDst;
	stagingDesc.Memory = MemoryUsage::GPUToCPU;
	stagingDesc.DebugName = desc.DebugName + " (read back)";
	VulkanBuffer staging(*this, stagingDesc);
	if (!staging.IsValid() || !staging.GetMappedData()) return false;

	const bool sampled = HasFlag(desc.Usage, TextureUsage::Sampled);
	ImmediateSubmit([&](vk::raii::CommandBuffer& cmd)
	{
		RecordTextureTransition(cmd, *vkTexture, vk::ImageLayout::eTransferSrcOptimal);
		cmd.copyImageToBuffer(vkTexture->GetImage(), vk::ImageLayout::eTransferSrcOptimal, staging.GetHandle(), vk::BufferImageCopy{
			.bufferOffset = 0,
			.bufferRowLength = 0,
			.bufferImageHeight = 0,
			.imageSubresource = { .aspectMask = vk::ImageAspectFlagBits::eColor, .mipLevel = 0, .baseArrayLayer = 0, .layerCount = 1 },
			.imageOffset = { 0, 0, 0 },
			.imageExtent = { desc.Width, desc.Height, 1 }
		});
		if (sampled) RecordTextureTransition(cmd, *vkTexture, vk::ImageLayout::eShaderReadOnlyOptimal);
	});
	const auto* bytes = static_cast<const uint8*>(staging.GetMappedData());
	out.assign(bytes, bytes + stagingDesc.Size);
	return true;
}

Ref<RHIShader> VulkanDevice::CreateShader(const ShaderDesc& desc)
{
	auto shader = std::make_shared<VulkanShader>(*this, desc);
	return shader->IsValid() ? shader : nullptr;
}

Ref<RHIPipeline> VulkanDevice::CreateGraphicsPipeline(const GraphicsPipelineDesc& desc)
{
	auto pipeline = std::make_shared<VulkanPipeline>(*this, desc);
	return pipeline->IsValid() ? pipeline : nullptr;
}

void VulkanDevice::DeferDestroy(std::function<void()>&& destroyFn)
{
	m_DeletionQueue.push_back({ m_FrameIndex, std::move(destroyFn) });
}

void VulkanDevice::FlushDeletionQueue(bool force)
{
	// An object released while recording frame F may be used by F; it is safe once
	// frame F has completed, i.e. F + FramesInFlight <= the frame being started.
	while (!m_DeletionQueue.empty())
	{
		PendingDeletion& entry = m_DeletionQueue.front();
		if (!force && entry.FrameIndex + m_FramesInFlight > m_FrameIndex)
		{
			break;
		}
		entry.Destroy();
		m_DeletionQueue.pop_front();
	}
}

void VulkanDevice::ImmediateSubmit(const std::function<void(vk::raii::CommandBuffer&)>& record)
{
	vk::raii::CommandBuffers buffers(m_Device, vk::CommandBufferAllocateInfo{
		.commandPool = *m_UploadPool,
		.level = vk::CommandBufferLevel::ePrimary,
		.commandBufferCount = 1
	});
	vk::raii::CommandBuffer& cmd = buffers[0];

	cmd.begin(vk::CommandBufferBeginInfo{ .flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit });
	record(cmd);
	cmd.end();

	const vk::CommandBuffer raw = *cmd;
	m_GraphicsQueue.submit(vk::SubmitInfo{ .commandBufferCount = 1, .pCommandBuffers = &raw }, *m_UploadFence);
	(void)m_Device.waitForFences({ *m_UploadFence }, vk::True, std::numeric_limits<uint64>::max());
	m_Device.resetFences({ *m_UploadFence });
}

void VulkanDevice::SetObjectName(vk::ObjectType type, uint64 handle, const std::string& name) const
{
	if (!m_DebugUtilsEnabled || name.empty() || handle == 0)
	{
		return;
	}

	m_Device.setDebugUtilsObjectNameEXT(vk::DebugUtilsObjectNameInfoEXT{
		.objectType = type,
		.objectHandle = handle,
		.pObjectName = name.c_str()
	});
}

// ------------------------------------------------------------------------------------------------
// Pipeline cache (persisted: second launch compiles pipelines much faster)
// ------------------------------------------------------------------------------------------------

void VulkanDevice::LoadPipelineCache()
{
	std::vector<char> data;

	if (!m_PipelineCachePath.empty())
	{
		std::ifstream file(m_PipelineCachePath, std::ios::binary | std::ios::ate);
		if (file)
		{
			data.resize(static_cast<size_t>(file.tellg()));
			file.seekg(0);
			file.read(data.data(), static_cast<std::streamsize>(data.size()));
		}
	}

	try
	{
		m_PipelineCache = vk::raii::PipelineCache(m_Device, vk::PipelineCacheCreateInfo{
			.initialDataSize = data.size(),
			.pInitialData = data.empty() ? nullptr : data.data()
		});
		if (!data.empty())
		{
			CLOG_INFO("[Vulkan] pipeline cache loaded ({} KB)", data.size() / 1024);
		}
	}
	catch (const std::exception&)
	{
		// Corrupt / foreign cache: start empty.
		m_PipelineCache = vk::raii::PipelineCache(m_Device, vk::PipelineCacheCreateInfo{});
	}
}

void VulkanDevice::SavePipelineCache()
{
	if (m_PipelineCachePath.empty() || !*m_PipelineCache)
	{
		return;
	}

	try
	{
		const std::vector<uint8_t> data = m_PipelineCache.getData();

		std::error_code ec;
		std::filesystem::create_directories(std::filesystem::path(m_PipelineCachePath).parent_path(), ec);

		std::ofstream file(m_PipelineCachePath, std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
	}
	catch (const std::exception& e)
	{
		CLOG_WARN("[Vulkan] could not save pipeline cache: {}", e.what());
	}
}
