#include "VulkanCommandList.h"
#include "VulkanDevice.h"
#include "VulkanResources.h"

using namespace TNgine;
using namespace TNgine::Vulkan;

namespace
{
	struct LayoutSync
	{
		vk::PipelineStageFlags Stage;
		vk::AccessFlags Access;
	};

	// Where/what a layout is used for, used both as barrier source and destination.
	LayoutSync GetLayoutSync(vk::ImageLayout layout, bool asSource)
	{
		switch (layout)
		{
		case vk::ImageLayout::eUndefined:
		case vk::ImageLayout::ePresentSrcKHR:
			// As a source, chain on COLOR_ATTACHMENT_OUTPUT so the transition waits for
			// the swapchain acquire semaphore (which is waited at that stage).
			return asSource
				? LayoutSync{ vk::PipelineStageFlagBits::eColorAttachmentOutput, {} }
				: LayoutSync{ vk::PipelineStageFlagBits::eBottomOfPipe, {} };
		case vk::ImageLayout::eColorAttachmentOptimal:
			return { vk::PipelineStageFlagBits::eColorAttachmentOutput, vk::AccessFlagBits::eColorAttachmentWrite | vk::AccessFlagBits::eColorAttachmentRead };
		case vk::ImageLayout::eDepthStencilAttachmentOptimal:
		case vk::ImageLayout::eDepthAttachmentOptimal:
			return { vk::PipelineStageFlagBits::eEarlyFragmentTests | vk::PipelineStageFlagBits::eLateFragmentTests,
				vk::AccessFlagBits::eDepthStencilAttachmentWrite | vk::AccessFlagBits::eDepthStencilAttachmentRead };
		case vk::ImageLayout::eShaderReadOnlyOptimal:
			return { vk::PipelineStageFlagBits::eVertexShader | vk::PipelineStageFlagBits::eFragmentShader, vk::AccessFlagBits::eShaderRead };
		case vk::ImageLayout::eTransferSrcOptimal:
			return { vk::PipelineStageFlagBits::eTransfer, vk::AccessFlagBits::eTransferRead };
		case vk::ImageLayout::eTransferDstOptimal:
			return { vk::PipelineStageFlagBits::eTransfer, vk::AccessFlagBits::eTransferWrite };
		case vk::ImageLayout::eGeneral:
			return { vk::PipelineStageFlagBits::eAllCommands, vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite };
		default:
			return { vk::PipelineStageFlagBits::eAllCommands, vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite };
		}
	}
}

void VulkanCommandList::Reset(vk::raii::CommandBuffer* commandBuffer)
{
	m_Cmd = commandBuffer;
	m_BoundPipeline = nullptr;
	m_InsideRendering = false;
	m_SampledAttachments.clear();

	// Bound once for the whole frame: every pipeline shares this layout.
	VulkanBindless& bindless = m_Device.GetBindless();
	m_Cmd->bindDescriptorSets(vk::PipelineBindPoint::eGraphics, bindless.GetPipelineLayout(), 0, bindless.GetSet(), {});
}

void VulkanCommandList::TransitionTexture(VulkanTexture& texture, vk::ImageLayout newLayout)
{
	RecordTextureTransition(*m_Cmd, texture, newLayout);
}

void TNgine::Vulkan::RecordTextureTransition(vk::raii::CommandBuffer& cmd, VulkanTexture& texture, vk::ImageLayout newLayout)
{
	const vk::ImageLayout oldLayout = texture.GetLayout();

	// Depth targets are reused every frame while previous frames may still be in
	// flight: transitioning from UNDEFINED must still wait for their writes.
	const bool depth = IsDepthFormat(texture.GetFormat());

	if (oldLayout == newLayout && !(depth && newLayout == vk::ImageLayout::eDepthStencilAttachmentOptimal))
	{
		return;
	}

	LayoutSync src = GetLayoutSync(oldLayout, true);
	if (depth && oldLayout == vk::ImageLayout::eUndefined)
	{
		src = GetLayoutSync(vk::ImageLayout::eDepthStencilAttachmentOptimal, true);
	}
	const LayoutSync dst = GetLayoutSync(newLayout, false);

	const vk::ImageMemoryBarrier barrier{
		.srcAccessMask = src.Access,
		.dstAccessMask = dst.Access,
		.oldLayout = oldLayout,
		.newLayout = newLayout,
		.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
		.image = texture.GetImage(),
		.subresourceRange = {
			.aspectMask = GetAspect(texture.GetFormat()),
			.baseMipLevel = 0,
			.levelCount = VK_REMAINING_MIP_LEVELS,
			.baseArrayLayer = 0,
			.layerCount = VK_REMAINING_ARRAY_LAYERS
		}
	};

	cmd.pipelineBarrier(src.Stage, dst.Stage, {}, {}, {}, barrier);
	texture.SetLayout(newLayout);
}

void VulkanCommandList::BeginRendering(const RenderingInfo& info)
{
	TNGINE_ASSERT(!m_InsideRendering, "BeginRendering called twice without EndRendering");

	std::vector<vk::RenderingAttachmentInfo> colors;
	colors.reserve(info.Colors.size());

	Extent2D area = info.RenderArea;

	for (const ColorAttachment& attachment : info.Colors)
	{
		auto* texture = static_cast<VulkanTexture*>(attachment.Texture ? attachment.Texture : m_Device.GetBackBuffer());
		TNGINE_ASSERT(texture != nullptr, "No render target (BeginRendering outside of a frame?)");

		// Discarding loads may start from UNDEFINED (cheaper on tilers).
		if (attachment.Load != LoadOp::Load)
		{
			texture->SetLayout(vk::ImageLayout::eUndefined);
		}
		TransitionTexture(*texture, vk::ImageLayout::eColorAttachmentOptimal);

		if (HasFlag(texture->GetDesc().Usage, TextureUsage::Sampled))
		{
			m_SampledAttachments.push_back(texture);
		}

		if (area.Width == 0 || area.Height == 0)
		{
			area = { texture->GetWidth(), texture->GetHeight() };
		}

		vk::ClearValue clear;
		clear.color = vk::ClearColorValue(std::array<float, 4>{ attachment.Clear.R, attachment.Clear.G, attachment.Clear.B, attachment.Clear.A });

		colors.push_back(vk::RenderingAttachmentInfo{
			.imageView = texture->GetView(),
			.imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
			.loadOp = ToVk(attachment.Load),
			.storeOp = ToVk(attachment.Store),
			.clearValue = clear
		});
	}

	vk::RenderingAttachmentInfo depthInfo;
	bool hasDepth = false;
	bool hasStencil = false;

	if (info.Depth.Texture)
	{
		auto* depth = static_cast<VulkanTexture*>(info.Depth.Texture);
		if (info.Depth.Load != LoadOp::Load)
		{
			depth->SetLayout(vk::ImageLayout::eUndefined);
		}
		TransitionTexture(*depth, vk::ImageLayout::eDepthStencilAttachmentOptimal);

		if (HasFlag(depth->GetDesc().Usage, TextureUsage::Sampled))
		{
			m_SampledAttachments.push_back(depth);
		}

		if (area.Width == 0 || area.Height == 0)
		{
			area = { depth->GetWidth(), depth->GetHeight() };
		}

		vk::ClearValue clear;
		clear.depthStencil = vk::ClearDepthStencilValue{ info.Depth.Clear.Depth, info.Depth.Clear.Stencil };

		depthInfo = vk::RenderingAttachmentInfo{
			.imageView = depth->GetView(),
			.imageLayout = vk::ImageLayout::eDepthStencilAttachmentOptimal,
			.loadOp = ToVk(info.Depth.Load),
			.storeOp = ToVk(info.Depth.Store),
			.clearValue = clear
		};
		hasDepth = true;
		hasStencil = HasStencil(depth->GetFormat());
	}

	const vk::RenderingInfo renderingInfo{
		.renderArea = vk::Rect2D{ { 0, 0 }, { area.Width, area.Height } },
		.layerCount = 1,
		.colorAttachmentCount = static_cast<uint32>(colors.size()),
		.pColorAttachments = colors.data(),
		.pDepthAttachment = hasDepth ? &depthInfo : nullptr,
		.pStencilAttachment = hasStencil ? &depthInfo : nullptr
	};

	if (m_Device.UseKHRDynamicRendering())
	{
		m_Cmd->beginRenderingKHR(renderingInfo);
	}
	else
	{
		m_Cmd->beginRendering(renderingInfo);
	}

	m_InsideRendering = true;

	// Sensible defaults so a simple draw works without extra calls.
	SetViewport(Viewport{ 0.0f, 0.0f, static_cast<float32>(area.Width), static_cast<float32>(area.Height), 0.0f, 1.0f });
	SetScissor(ScissorRect{ 0, 0, area.Width, area.Height });
}

void VulkanCommandList::EndRendering()
{
	TNGINE_ASSERT(m_InsideRendering, "EndRendering without BeginRendering");

	if (m_Device.UseKHRDynamicRendering())
	{
		m_Cmd->endRenderingKHR();
	}
	else
	{
		m_Cmd->endRendering();
	}

	m_InsideRendering = false;

	// Offscreen targets (editor viewport, shadow maps, post-process inputs) become
	// readable by the next passes without any user-written barrier.
	for (VulkanTexture* texture : m_SampledAttachments)
	{
		TransitionTexture(*texture, vk::ImageLayout::eShaderReadOnlyOptimal);
	}
	m_SampledAttachments.clear();
}

void VulkanCommandList::BindPipeline(RHIPipeline* pipeline)
{
	auto* vkPipeline = static_cast<VulkanPipeline*>(pipeline);
	if (!vkPipeline || vkPipeline == m_BoundPipeline)
	{
		return;
	}

	m_Cmd->bindPipeline(vk::PipelineBindPoint::eGraphics, vkPipeline->GetHandle());
	m_BoundPipeline = vkPipeline;
}

void VulkanCommandList::BindVertexBuffer(RHIBuffer* buffer, uint32 binding, DeviceSize offset)
{
	auto* vkBuffer = static_cast<VulkanBuffer*>(buffer);
	m_Cmd->bindVertexBuffers(binding, vkBuffer->GetHandle(), offset);
}

void VulkanCommandList::BindIndexBuffer(RHIBuffer* buffer, IndexType type, DeviceSize offset)
{
	auto* vkBuffer = static_cast<VulkanBuffer*>(buffer);
	m_Cmd->bindIndexBuffer(vkBuffer->GetHandle(), offset, type == IndexType::UInt16 ? vk::IndexType::eUint16 : vk::IndexType::eUint32);
}

void VulkanCommandList::PushConstants(const void* data, uint32 size, uint32 offset)
{
	TNGINE_ASSERT(m_BoundPipeline != nullptr, "PushConstants requires a bound pipeline");
	TNGINE_ASSERT(offset + size <= m_BoundPipeline->GetPushConstantSize(), "Push constants exceed pipeline PushConstantSize");

	const DeviceDispatcher* disp = m_Device.GetDispatcher();
	disp->vkCmdPushConstants(static_cast<VkCommandBuffer>(**m_Cmd), static_cast<VkPipelineLayout>(m_Device.GetBindless().GetPipelineLayout()),
		VK_SHADER_STAGE_ALL, offset, size, data);
}

void VulkanCommandList::SetViewport(const Viewport& viewport)
{
	// Negative height (core since Vulkan 1.1) flips Y so NDC is Y-up like D3D/OpenGL.
	const vk::Viewport vp{
		.x = viewport.X,
		.y = viewport.Y + viewport.Height,
		.width = viewport.Width,
		.height = -viewport.Height,
		.minDepth = viewport.MinDepth,
		.maxDepth = viewport.MaxDepth
	};
	m_Cmd->setViewport(0, vp);
}

void VulkanCommandList::SetScissor(const ScissorRect& scissor)
{
	m_Cmd->setScissor(0, vk::Rect2D{ { scissor.X, scissor.Y }, { scissor.Width, scissor.Height } });
}

void VulkanCommandList::Draw(uint32 vertexCount, uint32 instanceCount, uint32 firstVertex, uint32 firstInstance)
{
	m_Cmd->draw(vertexCount, instanceCount, firstVertex, firstInstance);
}

void VulkanCommandList::DrawIndexed(uint32 indexCount, uint32 instanceCount, uint32 firstIndex, int32 vertexOffset, uint32 firstInstance)
{
	m_Cmd->drawIndexed(indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
}

void VulkanCommandList::CopyBuffer(RHIBuffer* src, RHIBuffer* dst, DeviceSize size, DeviceSize srcOffset, DeviceSize dstOffset)
{
	TNGINE_ASSERT(!m_InsideRendering, "CopyBuffer is not allowed inside BeginRendering/EndRendering");

	auto* s = static_cast<VulkanBuffer*>(src);
	auto* d = static_cast<VulkanBuffer*>(dst);
	m_Cmd->copyBuffer(s->GetHandle(), d->GetHandle(), vk::BufferCopy{ .srcOffset = srcOffset, .dstOffset = dstOffset, .size = size });

	// Make the copy visible to the following vertex/index/uniform reads.
	const vk::MemoryBarrier barrier{
		.srcAccessMask = vk::AccessFlagBits::eTransferWrite,
		.dstAccessMask = vk::AccessFlagBits::eVertexAttributeRead | vk::AccessFlagBits::eIndexRead | vk::AccessFlagBits::eUniformRead | vk::AccessFlagBits::eShaderRead
	};
	m_Cmd->pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eVertexInput | vk::PipelineStageFlagBits::eVertexShader | vk::PipelineStageFlagBits::eFragmentShader,
		{}, barrier, {}, {});
}

void VulkanCommandList::BeginDebugLabel(const char* name, const ClearColor& color)
{
	m_Device.BeginGpuTimer(name);
	if (!m_Device.HasDebugUtils())
	{
		return;
	}

	m_Cmd->beginDebugUtilsLabelEXT(vk::DebugUtilsLabelEXT{
		.pLabelName = name,
		.color = std::array<float, 4>{ color.R, color.G, color.B, color.A }
	});
}

void VulkanCommandList::EndDebugLabel()
{
	if (m_Device.HasDebugUtils())
	{
		m_Cmd->endDebugUtilsLabelEXT();
	}
	m_Device.EndGpuTimer();
}

void* VulkanCommandList::GetNativeHandle() const
{
	return m_Cmd ? static_cast<void*>(static_cast<VkCommandBuffer>(**m_Cmd)) : nullptr;
}
