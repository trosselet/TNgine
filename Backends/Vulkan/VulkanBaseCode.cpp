#include "VulkanBaseCode.h"

#include <GLFW/glfw3.h>

#include <Platform/Window/WindowFactory.hpp>
#include <Platform/Window/GLFW/GLFWWindow.h>
#include <Platform/FileSystem/VirtualFileSystem.h>

#include <limits>
#include <algorithm>
#include <ranges>
#include <iostream>
#include <vector>
#include <map>

#ifdef _DEBUG
#define VULKAN_DEBUG_INFO
#endif // _DEBUG

void TNgine::VulkanInit::Init(Window* pWindow)
{
#ifdef VULKAN_DEBUG_INFO
	std::cout << "|--------------------------------------------------VULKAN---------------------------------------------------|"<< std::endl;
#endif // VULKAN_DEBUG_INFO

	InitVulkan();
	SetupDebugMessenger();
    CreateSurface(pWindow);
    PickPhysicalDevice();
    CreateLogicalDevice();
    CreateSwapchain(pWindow);
    CreateImageViews();
    CreateGraphicsPipeline();

#ifdef VULKAN_DEBUG_INFO
	std::cout << "|-----------------------------------------------------------------------------------------------------------|" << std::endl;
#endif // VULKAN_DEBUG_INFO
}

void TNgine::VulkanInit::InitVulkan()
{
	CreateInstance();
}

/*Create the vk instance*/
void TNgine::VulkanInit::CreateInstance()
{
    constexpr vk::ApplicationInfo appInfo{
        .pApplicationName = "TNgine",
        .applicationVersion = VK_MAKE_VERSION(1, 0, 0),
        .pEngineName = "TNgine",
        .engineVersion = VK_MAKE_VERSION(0, 1, 0),
        .apiVersion = vk::ApiVersion14
    };

    // Validation layers
    const std::vector<const char*> validationLayers = { "VK_LAYER_KHRONOS_validation" };
    std::vector<char const*> requiredLayers;

#ifdef VULKAN_DEBUG_INFO
    requiredLayers.assign(validationLayers.begin(), validationLayers.end());
#endif

    auto layerProperties = m_Context.enumerateInstanceLayerProperties();
    auto unsupportedLayerIt = std::ranges::find_if(requiredLayers, [&layerProperties](auto const& requiredLayer)
        {
            return std::ranges::none_of(layerProperties, [requiredLayer](auto const& layerProperty)
                {
                    return strcmp(layerProperty.layerName, requiredLayer) == 0;
                });
        });

    if (unsupportedLayerIt != requiredLayers.end())
    {
        CLOG_ERROR("Required layer not supported: {}", std::string(*unsupportedLayerIt));
        return;
    }

    // Extensions
    auto requiredExtensions = GetRequiredInstanceExtensions();
    auto extensionProperties = m_Context.enumerateInstanceExtensionProperties();

#ifdef VULKAN_DEBUG_INFO
    CLOG_INFO("Available extensions:");
    for (auto& extension : extensionProperties)
    {
        CLOG_INFO("\t[VULKAN]  {}", extension.extensionName.data());
    }
#endif

    auto unsupportedExtIt = std::ranges::find_if(requiredExtensions, [&extensionProperties](auto const& requiredExtension)
        {
            return std::ranges::none_of(extensionProperties, [requiredExtension](auto const& extensionProperty)
                {
                    return strcmp(extensionProperty.extensionName, requiredExtension) == 0;
                });
        });

    if (unsupportedExtIt != requiredExtensions.end())
    {
        CLOG_ERROR("Required extension not supported: {}", std::string(*unsupportedExtIt));
        return;
    }

    vk::InstanceCreateInfo createInstanceInfo
    {
#ifdef TNGINE_OS_MAC
        .flags = vk::InstanceCreateFlagBits::eEnumeratePortabilityKHR,
        .pApplicationInfo = &appInfo,
        .enabledLayerCount = static_cast<uint32>(requiredLayers.size()),
        .ppEnabledLayerNames = requiredLayers.data(),
        .ppEnabledExtensionNames = { vk::KHRPortabilityEnumerationExtensionName }
#else
        .pApplicationInfo = &appInfo,
        .enabledLayerCount = static_cast<uint32>(requiredLayers.size()),
        .ppEnabledLayerNames = requiredLayers.data(),
        .enabledExtensionCount = static_cast<uint32>(requiredExtensions.size()),
        .ppEnabledExtensionNames = requiredExtensions.data()
#endif
    };

    m_Instance = vk::raii::Instance(m_Context, createInstanceInfo);
}

void TNgine::VulkanInit::SetupDebugMessenger()
{
#ifndef VULKAN_DEBUG_INFO
	return;
#endif // !VULAN_DEBUG_INFO

	vk::DebugUtilsMessageSeverityFlagsEXT severityFlags(vk::DebugUtilsMessageSeverityFlagBitsEXT::eInfo | vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning | vk::DebugUtilsMessageSeverityFlagBitsEXT::eError);

	vk::DebugUtilsMessageTypeFlagsEXT     messageTypeFlags(vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral | vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance | vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation);
	vk::DebugUtilsMessengerCreateInfoEXT debugUtilsMessengerCreateInfoEXT
	{ 
		.messageSeverity = severityFlags, 
		.messageType = messageTypeFlags,
		.pfnUserCallback = &DebugCallback 
	};

	m_DebugMessenger = m_Instance.createDebugUtilsMessengerEXT(debugUtilsMessengerCreateInfoEXT);
}

std::vector<const char*> TNgine::VulkanInit::GetRequiredInstanceExtensions()
{
	uint32 glfwExtensionCount = 0;
	auto glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);

	std::vector extensions(glfwExtensions, glfwExtensions + glfwExtensionCount);

#ifdef VULKAN_DEBUG_INFO
	extensions.push_back(vk::EXTDebugUtilsExtensionName);
#endif // VULKAN_DEBUG_INFO


	return extensions;
}

VKAPI_ATTR VkBool32 VKAPI_CALL TNgine::VulkanInit::DebugCallback(vk::DebugUtilsMessageSeverityFlagBitsEXT messageSeverity, vk::DebugUtilsMessageTypeFlagsEXT messageType, const vk::DebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData)
{
	if (messageSeverity >= vk::DebugUtilsMessageSeverityFlagBitsEXT::eError)
	{
		CLOG_ERROR("[VULKAN] validation layer : type {}, msg: {}", vk::to_string(messageType), pCallbackData->pMessage);
	}
	else if (messageSeverity >= vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning)
	{
		CLOG_WARN("[VULKAN] validation layer : type {}, msg: {}", vk::to_string(messageType), pCallbackData->pMessage);
	}
	else
	{
		//CLOG_INFO("[VULKAN] validation layer : type {}, msg: {}", vk::to_string(messageType), pCallbackData->pMessage);
	}


	return vk::False;
}


void TNgine::VulkanInit::PickPhysicalDevice()
{
	auto physicalDevices = m_Instance.enumeratePhysicalDevices();

    if (physicalDevices.empty())
    { 
        TNGINE_ASSERT(false, "Failed to find GPUs with Vulkan support!");
    }

    std::multimap<int32, uint64> candidates;
     
    for (uint64 i = 0; i < physicalDevices.size(); i++)
	{
		auto properties = physicalDevices[i].getProperties();
		auto features = physicalDevices[i].getFeatures();
		CLOG_INFO("Found GPU: {}", properties.deviceName.data());

        uint32 score = 0;

        if (properties.deviceType == vk::PhysicalDeviceType::eDiscreteGpu) 
        {
            score += 1000;
        }

        score += properties.limits.maxImageDimension2D;

        if (!features.geometryShader)
        {
            continue;
        }
        candidates.insert(std::make_pair(score, i));

	}

    if (!candidates.empty() && candidates.rbegin()->first > 0)
    {
        uint64 bestIndex = candidates.rbegin()->second;

        m_PhysicalDevice = std::move(physicalDevices[bestIndex]);

		if (IsDeviceSuitable(m_PhysicalDevice))
		{
			CLOG_INFO("Selected GPU: {}", m_PhysicalDevice.getProperties().deviceName.data());
		}
		else
		{
			TNGINE_ASSERT(false, "Selected GPU is not suitable!");
		} 
    }
    else
    {
        TNGINE_ASSERT(false, "Failed to find a suitable GPU!");
    }

    
     
}

bool TNgine::VulkanInit::IsDeviceSuitable(const vk::raii::PhysicalDevice& device)
{
    bool supportsVulkan1_3 = device.getProperties().apiVersion >= vk::ApiVersion13;

    auto queueFamilies = device.getQueueFamilyProperties();
    bool queueSupportsGraphics = std::ranges::any_of(queueFamilies, [](auto const& qfp)
        { return !!(qfp.queueFlags & vk::QueueFlagBits::eGraphics); });

    std::vector<const char*> requiredDeviceExtension =
    {
        vk::KHRSwapchainExtensionName,
        vk::EXTExtendedDynamicStateExtensionName 
    };

    auto availableExtensions = device.enumerateDeviceExtensionProperties();

    bool supportsAllRequiredExtensions = std::ranges::all_of(requiredDeviceExtension,
        [&availableExtensions](auto const& requiredDeviceExtension)
        {
            return std::ranges::any_of(availableExtensions,
                [requiredDeviceExtension](auto const& availableDeviceExtension)
                { return strcmp(availableDeviceExtension.extensionName, requiredDeviceExtension) == 0; });
        });
     
    if (!supportsVulkan1_3 || !queueSupportsGraphics || !supportsAllRequiredExtensions)
    {
        return false;
    }

    auto features = device.template getFeatures2<
        vk::PhysicalDeviceFeatures2,
        vk::PhysicalDeviceVulkan11Features,
        vk::PhysicalDeviceVulkan13Features,
        vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT
    >();

    bool supportsRequiredFeatures =
        features.template get<vk::PhysicalDeviceVulkan11Features>().shaderDrawParameters &&
        features.template get<vk::PhysicalDeviceVulkan13Features>().dynamicRendering &&
        features.template get<vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>().extendedDynamicState;

    return supportsRequiredFeatures;
}

void TNgine::VulkanInit::CreateLogicalDevice()
{
	std::vector<vk::QueueFamilyProperties> queueFamilies = m_PhysicalDevice.getQueueFamilyProperties();

    uint32 queueIndex = ~0;

    for (uint32 qfpIndex = 0; qfpIndex < static_cast<uint32>(queueFamilies.size()); qfpIndex++)
    {
        if ((queueFamilies[qfpIndex].queueFlags & vk::QueueFlagBits::eGraphics) && m_PhysicalDevice.getSurfaceSupportKHR(qfpIndex, m_Surface))
        {
            queueIndex = qfpIndex;
            break;
        }
    }

    if (queueIndex == ~0)
    {
        TNGINE_ASSERT(false, "Could not find a queue for Graphics and Present");
    }
 
    vk::StructureChain< vk::PhysicalDeviceFeatures2,
                        vk::PhysicalDeviceVulkan11Features,
                        vk::PhysicalDeviceVulkan13Features,
                        vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>
        featureChain = {
                        {},
                        {.shaderDrawParameters = true   },
                        {.dynamicRendering = true       },
                        {.extendedDynamicState = true   }
        };

    std::vector<const char*> requiredDeviceExtension = { vk::KHRSwapchainExtensionName };

    float32 queuePriority = 0.5f;
    vk::DeviceQueueCreateInfo info{ .queueFamilyIndex = queueIndex, .queueCount = 1, .pQueuePriorities = &queuePriority };
    vk::DeviceCreateInfo createInfo{
        .pNext = &featureChain.get<vk::PhysicalDeviceFeatures2>(),
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &info,
        .enabledExtensionCount = static_cast<uint32>(requiredDeviceExtension.size()),
        .ppEnabledExtensionNames = requiredDeviceExtension.data()
    };

    m_LogicalDevice = vk::raii::Device{ m_PhysicalDevice, createInfo };

    m_GraphicsQueue = vk::raii::Queue{ m_LogicalDevice, queueIndex, 0 };
}

void TNgine::VulkanInit::CreateSurface(Window* pWindow)
{
    VkSurfaceKHR surface;

    GLFWwindow* native = static_cast<GLFWwindow*>(pWindow->GetNativeWindow());

    if (glfwCreateWindowSurface(*m_Instance, native, nullptr, &surface) != 0)
    {
        TNGINE_ASSERT(false, "Failed to create Window Surface");
        TNGINE_ERROR("Failed to create Window Surface");
    }

    m_Surface = vk::raii::SurfaceKHR{ m_Instance, surface };
}

vk::SurfaceCapabilitiesKHR TNgine::VulkanInit::GetSurfaceCapabilities()
{
    return m_PhysicalDevice.getSurfaceCapabilitiesKHR(*m_Surface);
}

std::vector<vk::SurfaceFormatKHR> TNgine::VulkanInit::GetAvailableSurfaceFormats()
{
    return m_PhysicalDevice.getSurfaceFormatsKHR(*m_Surface);
}

std::vector<vk::PresentModeKHR> TNgine::VulkanInit::GetAvailableSurfacePresentModes()
{
    return m_PhysicalDevice.getSurfacePresentModesKHR(*m_Surface);
}

vk::SurfaceFormatKHR TNgine::VulkanInit::ChooseSwapSurfaceFormat(std::vector<vk::SurfaceFormatKHR> const& availableFormats)
{
    const auto formatIT = std::ranges::find_if(
        availableFormats,
        [](const auto& format) {return format.format == vk::Format::eB8G8R8A8Srgb && format.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear;});

    return formatIT != availableFormats.end() ? *formatIT : availableFormats[0];
}

vk::PresentModeKHR TNgine::VulkanInit::ChooseSwapPresentMode(std::vector<vk::PresentModeKHR> const& availablePresentModes)
{
    TNGINE_ASSERT(std::ranges::any_of(availablePresentModes, [](auto presentMode) {return presentMode == vk::PresentModeKHR::eFifo;}));

    return std::ranges::any_of(availablePresentModes, [](const vk::PresentModeKHR value) { return vk::PresentModeKHR::eMailbox == value; }) ? vk::PresentModeKHR::eMailbox : vk::PresentModeKHR::eFifo;
}

vk::Extent2D TNgine::VulkanInit::ChooseSwapExtent(vk::SurfaceCapabilitiesKHR const& capabilities, Window* pWindow)
{
    if (capabilities.currentExtent.width != std::numeric_limits<uint32>::max())
    {
        return capabilities.currentExtent;
    }

    int32 width, height;
    GLFWwindow* native = static_cast<GLFWwindow*>(pWindow->GetNativeWindow());
    glfwGetFramebufferSize(native, &width, &height);

    return {
        std::clamp<uint32>(width, capabilities.minImageExtent.width, capabilities.maxImageExtent.width),
        std::clamp<uint32>(height, capabilities.minImageExtent.height, capabilities.maxImageExtent.height)
    }; 
}

uint32 TNgine::VulkanInit::ChooseSwapchainMinImageCount(vk::SurfaceCapabilitiesKHR const& surfaceCapabilities)
{
    auto minImageCount = std::max(3u, surfaceCapabilities.minImageCount);

    if ((0 < surfaceCapabilities.maxImageCount) && (surfaceCapabilities.maxImageCount < minImageCount))
    {
        minImageCount = surfaceCapabilities.maxImageCount;
    }

    return minImageCount;
}

void TNgine::VulkanInit::CreateSwapchain(Window* pWindow)
{
    auto surfaceCapabilities = GetSurfaceCapabilities();
    m_SwapchainExtent = ChooseSwapExtent(surfaceCapabilities, pWindow);
    uint32 minImageCount = ChooseSwapchainMinImageCount(surfaceCapabilities);

    auto surfaceFormats = GetAvailableSurfaceFormats();
    m_SwapchainFormatKHR = ChooseSwapSurfaceFormat(surfaceFormats); 

    auto availablePresentModes = GetAvailableSurfacePresentModes();

    vk::SwapchainCreateInfoKHR swapChainCreateInfo
    {
        .surface = *m_Surface,
        .minImageCount = minImageCount,
        .imageFormat = m_SwapchainFormatKHR.format,
        .imageColorSpace = m_SwapchainFormatKHR.colorSpace,
        .imageExtent = m_SwapchainExtent,
        .imageArrayLayers = 1,
        .imageUsage = vk::ImageUsageFlagBits::eColorAttachment, // if we want to use post process must be set to eTransferDst
        .imageSharingMode = vk::SharingMode::eExclusive,
        .preTransform = surfaceCapabilities.currentTransform,
        .compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eOpaque,
        .presentMode = ChooseSwapPresentMode(availablePresentModes),
        .clipped = true
    };

    m_Swapchain = vk::raii::SwapchainKHR(m_LogicalDevice, swapChainCreateInfo);
    m_SwapchainImages = m_Swapchain.getImages();
}

void TNgine::VulkanInit::CreateImageViews()
{
    TNGINE_ASSERT(m_SwapchainImageViews.empty(), "Vector Image Views must be empty");

    vk::ImageViewCreateInfo imageViewCreateInfo
    {
        .viewType = vk::ImageViewType::e2D,
        .format = m_SwapchainFormatKHR.format
    };

    imageViewCreateInfo.components = { vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eIdentity };
    imageViewCreateInfo.subresourceRange = {.aspectMask = vk::ImageAspectFlagBits::eColor, .levelCount = 1, .layerCount = 1 };

    for (auto& image : m_SwapchainImages)
    {
        imageViewCreateInfo.image = image;
        m_SwapchainImageViews.emplace_back(m_LogicalDevice, imageViewCreateInfo);
    } 
}
 

void TNgine::VulkanInit::CreateGraphicsPipeline()
{
    auto shaderCodeVert = CreateShaderModule(ReadFile("Shaders://triangle.vert.spv"));
    auto shaderCodeFrag = CreateShaderModule(ReadFile("Shaders://triangle.frag.spv"));
     

    vk::PipelineShaderStageCreateInfo vertShaderStageInfo{ .stage = vk::ShaderStageFlagBits::eVertex    , .module = shaderCodeVert,  .pName = "main" };
    vk::PipelineShaderStageCreateInfo fragShaderStageInfo{ .stage = vk::ShaderStageFlagBits::eFragment  , .module = shaderCodeFrag,  .pName = "main" };

    vk::PipelineShaderStageCreateInfo shaderStages[] = { vertShaderStageInfo, fragShaderStageInfo };

    // Fixed functions
    std::vector<vk::DynamicState> dynamicStates = { vk::DynamicState::eViewport, vk::DynamicState::eScissor }; 
    vk::PipelineDynamicStateCreateInfo dynamicState{ .dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()), .pDynamicStates = dynamicStates.data() };
    vk::PipelineViewportStateCreateInfo viewportState{ .viewportCount = 1, .scissorCount = 1 };

    vk::PipelineVertexInputStateCreateInfo vertexInputInfo;

    vk::PipelineInputAssemblyStateCreateInfo inputAssembly{ .topology = vk::PrimitiveTopology::eTriangleList };

    vk::PipelineRasterizationStateCreateInfo rasterizer
    { 
        .depthClampEnable = vk::False,
        .rasterizerDiscardEnable = vk::False,
        .polygonMode = vk::PolygonMode::eFill,
        .cullMode = vk::CullModeFlagBits::eBack,
        .frontFace = vk::FrontFace::eClockwise,
        .depthBiasEnable = vk::False,
        .lineWidth = 1.0f 
    };

    vk::PipelineMultisampleStateCreateInfo multisampling{ .rasterizationSamples = vk::SampleCountFlagBits::e1, .sampleShadingEnable = vk::False };

    vk::PipelineColorBlendAttachmentState colorBlendAttachment
    {
        .blendEnable = vk::True,
        .srcColorBlendFactor = vk::BlendFactor::eSrcAlpha,
        .dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
        .colorBlendOp = vk::BlendOp::eAdd,
        .srcAlphaBlendFactor = vk::BlendFactor::eOne,
        .dstAlphaBlendFactor = vk::BlendFactor::eZero,
        .alphaBlendOp = vk::BlendOp::eAdd,
        .colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA
    };

    vk::PipelineColorBlendStateCreateInfo colorBlending{ .logicOpEnable = vk::False, .logicOp = vk::LogicOp::eCopy, .attachmentCount = 1, .pAttachments = &colorBlendAttachment };
    
    vk::PipelineLayoutCreateInfo pipelineLayoutInfo{ .setLayoutCount = 0, .pushConstantRangeCount = 0 };

    m_PipelineLayout = vk::raii::PipelineLayout(m_LogicalDevice, pipelineLayoutInfo); 

    vk::StructureChain<vk::GraphicsPipelineCreateInfo, vk::PipelineRenderingCreateInfo> pipelineCreateInfoChain = 
    {
        {   .stageCount                 = 2,
            .pStages                    = shaderStages,
            .pVertexInputState          = &vertexInputInfo,
            .pInputAssemblyState        = &inputAssembly,
            .pViewportState             = &viewportState,
            .pRasterizationState        = &rasterizer,
            .pMultisampleState          = &multisampling,
            .pColorBlendState           = &colorBlending,
            .pDynamicState              = &dynamicState,
            .layout                     = m_PipelineLayout,
            .renderPass                 = nullptr
        },
        {   
            .colorAttachmentCount       = 1,
            .pColorAttachmentFormats    = &m_SwapchainFormatKHR.format
        } 
    };
     
    m_GraphicsPipeline = vk::raii::Pipeline(m_LogicalDevice, nullptr, pipelineCreateInfoChain.get<vk::GraphicsPipelineCreateInfo>());
}

vk::raii::ShaderModule TNgine::VulkanInit::CreateShaderModule(const std::vector<char>& code) const
{
    vk::ShaderModuleCreateInfo createInfo{ .codeSize = code.size() * sizeof(char), .pCode = reinterpret_cast<const uint32_t*>(code.data()) };
    vk::raii::ShaderModule shaderModule{ m_LogicalDevice, createInfo };
    return shaderModule;
}

std::vector<char> TNgine::VulkanInit::ReadFile(const std::string& filename)
{
    auto handle = FileSystem::VirtualFileSystem::Instance().Open(filename, FileSystem::FileMode::Read);

    std::vector<char> buffer(handle->Size());

    handle->Read(buffer.data(), handle->Size());

    handle->Close();

    return buffer;
}