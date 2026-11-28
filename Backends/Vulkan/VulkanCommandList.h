#ifndef VULKAN_COMMAND_LIST_H__INCLUDED
#define VULKAN_COMMAND_LIST_H__INCLUDED

#include "VulkanCommon.h"

namespace TNgine::Vulkan
{
	class VulkanDevice;
	class VulkanTexture;
	class VulkanPipeline;

	// Records a layout transition with the right stages/access masks and updates the tracked layout.
	void RecordTextureTransition(vk::raii::CommandBuffer& cmd, VulkanTexture& texture, vk::ImageLayout newLayout);

	class VulkanCommandList final : public RHICommandList
	{
	public:
		explicit VulkanCommandList(VulkanDevice& device) : m_Device(device) {}

		void Reset(vk::raii::CommandBuffer* commandBuffer);

		void BeginRendering(const RenderingInfo& info) override;
		void EndRendering() override;

		void BindPipeline(RHIPipeline* pipeline) override;
		void BindVertexBuffer(RHIBuffer* buffer, uint32 binding = 0, DeviceSize offset = 0) override;
		void BindIndexBuffer(RHIBuffer* buffer, IndexType type = IndexType::UInt32, DeviceSize offset = 0) override;
		void PushConstants(const void* data, uint32 size, uint32 offset = 0) override;

		void SetViewport(const Viewport& viewport) override;
		void SetScissor(const ScissorRect& scissor) override;

		void Draw(uint32 vertexCount, uint32 instanceCount = 1, uint32 firstVertex = 0, uint32 firstInstance = 0) override;
		void DrawIndexed(uint32 indexCount, uint32 instanceCount = 1, uint32 firstIndex = 0, int32 vertexOffset = 0, uint32 firstInstance = 0) override;

		void CopyBuffer(RHIBuffer* src, RHIBuffer* dst, DeviceSize size, DeviceSize srcOffset = 0, DeviceSize dstOffset = 0) override;

		void BeginDebugLabel(const char* name, const ClearColor& color = { 1, 1, 1, 1 }) override;
		void EndDebugLabel() override;

		void* GetNativeHandle() const override;

		// Backend internal.
		void TransitionTexture(VulkanTexture& texture, vk::ImageLayout newLayout);
		vk::raii::CommandBuffer& Raw() { return *m_Cmd; }

	private:
		VulkanDevice& m_Device;
		vk::raii::CommandBuffer* m_Cmd = nullptr;
		VulkanPipeline* m_BoundPipeline = nullptr;
		bool m_InsideRendering = false;
		// Sampled render targets of the current pass, made shader-readable at EndRendering.
		std::vector<VulkanTexture*> m_SampledAttachments;
	};
}

#endif // !VULKAN_COMMAND_LIST_H__INCLUDED
