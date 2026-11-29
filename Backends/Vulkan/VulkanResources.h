#ifndef VULKAN_RESOURCES_H__INCLUDED
#define VULKAN_RESOURCES_H__INCLUDED

#include "VulkanCommon.h"

namespace TNgine::Vulkan
{
	class VulkanDevice;

	class VulkanBuffer final : public RHIBuffer
	{
	public:
		VulkanBuffer(VulkanDevice& device, const BufferDesc& desc);
		~VulkanBuffer() override;

		DeviceSize GetSize() const override { return m_Size; }
		BufferUsage GetUsage() const override { return m_Usage; }
		MemoryUsage GetMemoryUsage() const override { return m_Memory; }
		void* GetMappedData() override { return m_Mapped; }
		void Upload(const void* data, DeviceSize size, DeviceSize offset = 0) override;
		uint32 GetBindlessIndex() const override { return m_BindlessIndex; }

		vk::Buffer GetHandle() const { return m_Buffer; }
		bool IsValid() const { return m_Buffer != VK_NULL_HANDLE; }

	private:
		VulkanDevice& m_Device;
		VkBuffer m_Buffer = VK_NULL_HANDLE;
		VmaAllocation m_Allocation = nullptr;
		void* m_Mapped = nullptr;
		DeviceSize m_Size = 0;
		BufferUsage m_Usage = BufferUsage::None;
		MemoryUsage m_Memory = MemoryUsage::GPUOnly;
		uint32 m_BindlessIndex = InvalidBindlessIndex;
	};

	class VulkanTexture final : public RHITexture
	{
	public:
		// Owning texture (VMA allocated).
		VulkanTexture(VulkanDevice& device, const TextureDesc& desc);
		// Non-owning wrapper (swapchain image).
		VulkanTexture(VulkanDevice& device, vk::Image image, const TextureDesc& desc);
		~VulkanTexture() override;

		const TextureDesc& GetDesc() const override { return m_Desc; }
		uint32 GetBindlessIndex() const override { return m_BindlessIndex; }

		vk::Image GetImage() const { return m_Image; }
		vk::ImageView GetView() const { return m_View; }
		bool IsValid() const { return m_Image != VK_NULL_HANDLE && m_View != VK_NULL_HANDLE; }

		// Automatic layout tracking (single queue): the command list transitions
		// textures to what each operation needs.
		vk::ImageLayout GetLayout() const { return m_Layout; }
		void SetLayout(vk::ImageLayout layout) { m_Layout = layout; }

	private:
		void CreateView();

	private:
		VulkanDevice& m_Device;
		TextureDesc m_Desc;
		VkImage m_Image = VK_NULL_HANDLE;
		VkImageView m_View = VK_NULL_HANDLE;
		VmaAllocation m_Allocation = nullptr;
		bool m_Owned = true;
		vk::ImageLayout m_Layout = vk::ImageLayout::eUndefined;
		uint32 m_BindlessIndex = InvalidBindlessIndex;
	};

	class VulkanSampler final : public RHISampler
	{
	public:
		VulkanSampler(VulkanDevice& device, const SamplerDesc& desc);
		~VulkanSampler() override;

		uint32 GetBindlessIndex() const override { return m_BindlessIndex; }
		bool IsValid() const { return m_Sampler != VK_NULL_HANDLE && m_BindlessIndex != InvalidBindlessIndex; }

	private:
		VulkanDevice& m_Device;
		VkSampler m_Sampler = VK_NULL_HANDLE;
		uint32 m_BindlessIndex = InvalidBindlessIndex;
	};

	class VulkanShader final : public RHIShader
	{
	public:
		VulkanShader(VulkanDevice& device, const ShaderDesc& desc);
		~VulkanShader() override;

		ShaderStage GetStage() const override { return m_Stage; }
		const std::string& GetEntryPoint() const override { return m_EntryPoint; }

		vk::ShaderModule GetModule() const { return m_Module; }
		bool IsValid() const { return m_Module != VK_NULL_HANDLE; }

	private:
		VulkanDevice& m_Device;
		VkShaderModule m_Module = VK_NULL_HANDLE;
		ShaderStage m_Stage = ShaderStage::None;
		std::string m_EntryPoint;
	};

	class VulkanPipeline final : public RHIPipeline
	{
	public:
		VulkanPipeline(VulkanDevice& device, const GraphicsPipelineDesc& desc);
		~VulkanPipeline() override;

		vk::Pipeline GetHandle() const { return m_Pipeline; }
		uint32 GetPushConstantSize() const { return m_PushConstantSize; }
		bool IsValid() const { return m_Pipeline != VK_NULL_HANDLE; }

	private:
		VulkanDevice& m_Device;
		VkPipeline m_Pipeline = VK_NULL_HANDLE;
		uint32 m_PushConstantSize = 0;
		// Keep the modules alive as long as the pipeline (cheap, simplifies hot reload).
		Ref<RHIShader> m_VertexShader;
		Ref<RHIShader> m_FragmentShader;
	};
}

#endif // !VULKAN_RESOURCES_H__INCLUDED
