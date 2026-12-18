#ifndef VULKAN_DEVICE_H__INCLUDED
#define VULKAN_DEVICE_H__INCLUDED

#include <deque>
#include <functional>

#include "VulkanCommon.h"
#include "VulkanBindless.h"
#include "VulkanCommandList.h"
#include "VulkanResources.h"

namespace TNgine::Vulkan
{
	class VulkanDevice final : public RHIDevice
	{
	public:
		VulkanDevice() = default;
		~VulkanDevice() override;

		// Returns false (and logs) if Vulkan is unusable on this machine.
		bool Initialize(const RHIDeviceDesc& desc);

		// ---- RHIDevice ----
		Backend GetBackend() const override { return Backend::Vulkan; }
		ShaderFormat GetShaderFormat() const override { return ShaderFormat::SPIRV; }
		const RHIAdapterInfo& GetAdapterInfo() const override { return m_AdapterInfo; }
		const RHICapabilities& GetCapabilities() const override { return m_Capabilities; }

		Ref<RHIBuffer> CreateBuffer(const BufferDesc& desc) override;
		Ref<RHITexture> CreateTexture(const TextureDesc& desc) override;
		Ref<RHISampler> CreateSampler(const SamplerDesc& desc) override;
		Ref<RHIShader> CreateShader(const ShaderDesc& desc) override;
		Ref<RHIPipeline> CreateGraphicsPipeline(const GraphicsPipelineDesc& desc) override;
		void UploadTexture(RHITexture* texture, const void* data, const TextureRegion& region = {}) override;
		bool ReadTexture(RHITexture* texture, std::vector<uint8>& out) override;

		bool BeginFrame() override;
		RHICommandList& GetCommandList() override { return m_CommandList; }
		void EndFrame() override;
		RHITexture* GetBackBuffer() override;
		RHIFormat GetSwapchainFormat() const override { return m_SwapchainFormat; }
		Extent2D GetSwapchainExtent() const override { return { m_SwapchainExtent.width, m_SwapchainExtent.height }; }
		void OnResize(uint32 width, uint32 height) override;
		void SetVSync(bool enabled) override;
		bool IsVSync() const override { return m_VSync; }
		void WaitIdle() override;
		uint64 GetFrameIndex() const override { return m_FrameIndex; }
		uint32 GetFramesInFlight() const override { return m_FramesInFlight; }
		const std::vector<GpuTiming>& GetGpuTimings() const override { return m_GpuTimings; }
		float GetGpuFrameTime() const override { return m_GpuFrameTime; }

		// ---- Backend internal ----
		const vk::raii::Device& GetDevice() const { return m_Device; }
		const DeviceDispatcher* GetDispatcher() const { return m_Device.getDispatcher(); }
		VmaAllocator GetAllocator() const { return m_Allocator; }
		VulkanBindless& GetBindless() { return m_Bindless; }
		void TransitionTextureImmediate(VulkanTexture& texture, vk::ImageLayout layout);
		vk::PipelineCache GetPipelineCache() const { return *m_PipelineCache; }
		bool UseKHRDynamicRendering() const { return m_UseKHRDynamicRendering; }
		bool HasDebugUtils() const { return m_DebugUtilsEnabled; }
		// GPU timer scopes (called by the command list's debug labels).
		void BeginGpuTimer(const char* name);
		void EndGpuTimer();
		RHIFormat ResolveFormat(RHIFormat format) const { return format == RHIFormat::Swapchain ? m_SwapchainFormat : format; }

		// Destroys GPU objects once no in-flight frame can still reference them.
		void DeferDestroy(std::function<void()>&& destroyFn);

		// Records and submits a one-off command buffer, blocking until done (uploads).
		void ImmediateSubmit(const std::function<void(vk::raii::CommandBuffer&)>& record);

		void SetObjectName(vk::ObjectType type, uint64 handle, const std::string& name) const;

	private:
		bool CreateInstance(const RHIDeviceDesc& desc);
		bool CreateSurface();
		bool PickPhysicalDevice();
		bool CreateLogicalDevice();
		bool CreateAllocator();
		bool CreateBindless();
		void CreateFrameResources();
		bool CreateSwapchain();
		void DestroySwapchainResources();
		bool RecreateSwapchain();
		void LoadPipelineCache();
		void SavePipelineCache();
		void FlushDeletionQueue(bool force);

		static VKAPI_ATTR vk::Bool32 VKAPI_CALL DebugCallback(vk::DebugUtilsMessageSeverityFlagBitsEXT severity, vk::DebugUtilsMessageTypeFlagsEXT type,
			const vk::DebugUtilsMessengerCallbackDataEXT* callbackData, void* userData);

	private:
		struct FrameData
		{
			vk::raii::CommandPool CommandPool = nullptr;
			vk::raii::CommandBuffer CommandBuffer = nullptr;
			vk::raii::Fence InFlight = nullptr;
			vk::raii::Semaphore ImageAvailable = nullptr;

			// Timestamps: query 0 = frame start, 1 = frame end, then two per scope.
			vk::raii::QueryPool Timestamps = nullptr;
			uint32 QueryCount = 0;
			struct TimerScope { std::string Name; uint32 Depth = 0; uint32 Begin = 0; uint32 End = 0; };
			std::vector<TimerScope> Scopes;
			std::vector<uint32> OpenScopes;   // indices into Scopes
		};

		void ReadTimestamps(FrameData& frame);
		void WriteTimestamp(FrameData& frame, uint32 query);

		struct PendingDeletion
		{
			uint64 FrameIndex;
			std::function<void()> Destroy;
		};

		IWindow* m_Window = nullptr;

		vk::raii::Context m_Context;
		vk::raii::Instance m_Instance = nullptr;
		vk::raii::DebugUtilsMessengerEXT m_DebugMessenger = nullptr;
		vk::raii::SurfaceKHR m_Surface = nullptr;
		vk::raii::PhysicalDevice m_PhysicalDevice = nullptr;
		vk::raii::Device m_Device = nullptr;
		vk::raii::Queue m_GraphicsQueue = nullptr;
		uint32 m_GraphicsQueueFamily = ~0u;
		vk::raii::PipelineCache m_PipelineCache = nullptr;
		VmaAllocator m_Allocator = nullptr;
		VulkanBindless m_Bindless;              // destroyed before m_Device (declared after it)
		Ref<RHITexture> m_WhiteTexture;         // occupies bindless slot 0

		uint32 m_InstanceApiVersion = VK_API_VERSION_1_2;
		uint32 m_DeviceApiVersion = VK_API_VERSION_1_2;
		bool m_ValidationEnabled = false;
		bool m_DebugUtilsEnabled = false;
		bool m_PortabilityEnumeration = false;
		bool m_PortabilitySubset = false;
		bool m_UseKHRDynamicRendering = false;

		// Swapchain
		vk::raii::SwapchainKHR m_Swapchain = nullptr;
		std::vector<std::unique_ptr<VulkanTexture>> m_BackBuffers;
		std::vector<vk::raii::Semaphore> m_RenderFinished; // one per swapchain image
		vk::Extent2D m_SwapchainExtent{};
		RHIFormat m_SwapchainFormat = RHIFormat::Unknown;
		vk::SurfaceFormatKHR m_SurfaceFormat{};
		bool m_VSync = true;
		bool m_SwapchainDirty = false;
		uint32 m_ImageIndex = 0;

		// Frames
		std::vector<FrameData> m_Frames;
		uint32 m_FramesInFlight = 2;
		uint32 m_CurrentFrame = 0;
		uint64 m_FrameIndex = 0;
		bool m_FrameActive = false;

		// GPU timing
		static constexpr uint32 kMaxTimestamps = 256;
		bool m_Timestamps = false;
		float m_TimestampPeriod = 1.0f;   // ns per tick
		uint64 m_TimestampMask = ~0ull;
		std::vector<GpuTiming> m_GpuTimings;
		float m_GpuFrameTime = 0.0f;
		VulkanCommandList m_CommandList{ *this };

		// Uploads
		vk::raii::CommandPool m_UploadPool = nullptr;
		vk::raii::Fence m_UploadFence = nullptr;

		std::deque<PendingDeletion> m_DeletionQueue;

		RHIAdapterInfo m_AdapterInfo;
		RHICapabilities m_Capabilities;
		std::string m_PipelineCachePath;
	};
}

#endif // !VULKAN_DEVICE_H__INCLUDED
