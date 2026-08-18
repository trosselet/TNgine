#ifndef VulkanInit_H
#define VulkanInit_H

#define VULKAN_HPP_NO_STRUCT_CONSTRUCTORS
#include <vulkan/vulkan_raii.hpp>

#include <Core/include.h>

namespace TNgine
{
	class Window;


	class VulkanInit
	{
	public:

		VulkanInit() = default;
		~VulkanInit() = default;

		void Init(Window* pWindow);

	private:
		void InitVulkan();
		void CreateInstance();
		void SetupDebugMessenger();
		std::vector<const char*> GetRequiredInstanceExtensions();
		static VKAPI_ATTR VkBool32 VKAPI_CALL DebugCallback(vk::DebugUtilsMessageSeverityFlagBitsEXT messageSeverity, vk::DebugUtilsMessageTypeFlagsEXT messageType, const vk::DebugUtilsMessengerCallbackDataEXT* pCallbackData, void* pUserData);

	private:
		void PickPhysicalDevice();
		bool IsDeviceSuitable(const vk::raii::PhysicalDevice& device);

		void CreateLogicalDevice();

	private:
		void CreateSurface(Window* pWindow);

	private:
		vk::SurfaceCapabilitiesKHR GetSurfaceCapabilities();
		std::vector<vk::SurfaceFormatKHR> GetAvailableSurfaceFormats();
		std::vector<vk::PresentModeKHR> GetAvailableSurfacePresentModes();

		vk::SurfaceFormatKHR ChooseSwapSurfaceFormat(std::vector<vk::SurfaceFormatKHR> const& availableFormats);
		vk::PresentModeKHR ChooseSwapPresentMode(std::vector<vk::PresentModeKHR> const& availablePresentModes);
		vk::Extent2D ChooseSwapExtent(vk::SurfaceCapabilitiesKHR const& capabilities, Window* pWindow);
		uint32 ChooseSwapchainMinImageCount(vk::SurfaceCapabilitiesKHR const& surfaceCapabilities);

		void CreateSwapchain(Window* pWindow);
		void CreateImageViews();

	private:
		void CreateGraphicsPipeline();
		[[nodiscard]] vk::raii::ShaderModule CreateShaderModule(const std::vector<char>& code) const;
		std::vector<char> ReadFile(const std::string& filename);

	private:
		vk::raii::Context m_Context;
		vk::raii::Instance m_Instance = nullptr;
		vk::raii::DebugUtilsMessengerEXT m_DebugMessenger = nullptr;

	private:
		vk::raii::PhysicalDevice m_PhysicalDevice = nullptr;
		vk::raii::Device m_LogicalDevice = nullptr;
		vk::PhysicalDeviceFeatures m_DeviceFeatures = {};
		vk::raii::Queue m_GraphicsQueue = nullptr;

	private:
		vk::raii::SurfaceKHR m_Surface = nullptr;

	private:
		vk::Extent2D			m_SwapchainExtent;
		vk::SurfaceFormatKHR	m_SwapchainFormatKHR;
		vk::PresentModeKHR		m_SwapchainPresentModeKHR;

		vk::raii::SwapchainKHR  m_Swapchain = nullptr;
		std::vector<vk::Image>	m_SwapchainImages;

		std::vector<vk::raii::ImageView> m_SwapchainImageViews;

	private:
		vk::raii::PipelineLayout m_PipelineLayout = nullptr;
		vk::raii::Pipeline		 m_GraphicsPipeline = nullptr;
	};
}

#endif // !VulkanInit_H
