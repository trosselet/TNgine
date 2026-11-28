#include "UIRenderer.h"

#include <cstddef>
#include <cstring>

using namespace TNgine;
using namespace TNgine::UI;

namespace
{
	constexpr uint32 kFlagLinearizeColors = 1u << 0;
}

UIRenderer::UIRenderer(RHIDevice& device, ShaderLibrary& shaders) : m_Device(device)
{
	SamplerDesc samplerDesc;
	samplerDesc.AddressU = AddressMode::ClampToEdge;
	samplerDesc.AddressV = AddressMode::ClampToEdge;
	samplerDesc.AddressW = AddressMode::ClampToEdge;
	samplerDesc.DebugName = "UI Sampler";
	m_Sampler = device.CreateSampler(samplerDesc);

	GraphicsPipelineDesc desc;
	desc.DebugName = "UI";
	desc.Vertex.Buffers.push_back({ 0, static_cast<uint32>(sizeof(UIVertex)), VertexInputRate::PerVertex });
	desc.Vertex.Attributes = {
		{ 0, 0, RHIFormat::RG32_FLOAT,   static_cast<uint32>(offsetof(UIVertex, Pos)) },
		{ 1, 0, RHIFormat::RG32_FLOAT,   static_cast<uint32>(offsetof(UIVertex, UV)) },
		{ 2, 0, RHIFormat::RG32_FLOAT,   static_cast<uint32>(offsetof(UIVertex, Local)) },
		{ 3, 0, RHIFormat::RGBA32_FLOAT, static_cast<uint32>(offsetof(UIVertex, Shape)) },
		{ 4, 0, RHIFormat::RGBA8_UNORM,  static_cast<uint32>(offsetof(UIVertex, Fill)) },
		{ 5, 0, RHIFormat::RGBA8_UNORM,  static_cast<uint32>(offsetof(UIVertex, Border)) },
		{ 6, 0, RHIFormat::R32_UINT,     static_cast<uint32>(offsetof(UIVertex, Texture)) },
		{ 7, 0, RHIFormat::R32_UINT,     static_cast<uint32>(offsetof(UIVertex, Mode)) },
	};
	desc.Rasterizer.Cull = CullMode::None;
	desc.Blend = BlendMode::AlphaBlend;
	desc.ColorFormats = { RHIFormat::Swapchain };
	desc.PushConstantSize = sizeof(PushConstants);

	m_Pipeline = shaders.CreatePipeline(desc, "Shaders://Engine/ui.vert", "Shaders://Engine/ui.frag");

	m_Frames.resize(std::max(1u, device.GetFramesInFlight()));
}

void UIRenderer::Render(const DrawList& drawList, RHICommandList& cmd)
{
	const auto& vertices = drawList.GetVertices();
	const auto& indices = drawList.GetIndices();
	const Vec2 fb = drawList.GetFramebufferSize();

	if (vertices.empty() || indices.empty() || fb.X <= 0.0f || fb.Y <= 0.0f || !m_Pipeline || !m_Pipeline->IsValid())
	{
		return;
	}

	FrameBuffers& buffers = m_Frames[m_Device.GetFrameIndex() % m_Frames.size()];

	const DeviceSize vertexBytes = vertices.size() * sizeof(UIVertex);
	const DeviceSize indexBytes = indices.size() * sizeof(uint32);

	if (!buffers.Vertices || buffers.Vertices->GetSize() < vertexBytes)
	{
		BufferDesc desc;
		desc.Size = std::max<DeviceSize>(vertexBytes + vertexBytes / 2, 128 * 1024);
		desc.Usage = BufferUsage::Vertex;
		desc.Memory = MemoryUsage::CPUToGPU;
		desc.DebugName = "UI Vertices";
		buffers.Vertices = m_Device.CreateBuffer(desc);
	}
	if (!buffers.Indices || buffers.Indices->GetSize() < indexBytes)
	{
		BufferDesc desc;
		desc.Size = std::max<DeviceSize>(indexBytes + indexBytes / 2, 64 * 1024);
		desc.Usage = BufferUsage::Index;
		desc.Memory = MemoryUsage::CPUToGPU;
		desc.DebugName = "UI Indices";
		buffers.Indices = m_Device.CreateBuffer(desc);
	}
	if (!buffers.Vertices || !buffers.Indices)
	{
		return;
	}

	std::memcpy(buffers.Vertices->GetMappedData(), vertices.data(), static_cast<size_t>(vertexBytes));
	std::memcpy(buffers.Indices->GetMappedData(), indices.data(), static_cast<size_t>(indexBytes));

	TNGINE_GPU_SCOPE(cmd, "UI");

	RenderingInfo rendering;
	rendering.Colors[0].Load = LoadOp::Load;
	cmd.BeginRendering(rendering);

	cmd.BindPipeline(m_Pipeline->Get());
	cmd.BindVertexBuffer(buffers.Vertices.get());
	cmd.BindIndexBuffer(buffers.Indices.get(), IndexType::UInt32);

	PushConstants constants{};
	constants.ScreenSize[0] = fb.X;
	constants.ScreenSize[1] = fb.Y;
	constants.Sampler = m_Sampler ? m_Sampler->GetBindlessIndex() : 0;
	const RHIFormat format = m_Device.GetSwapchainFormat();
	constants.Flags = (format == RHIFormat::BGRA8_SRGB || format == RHIFormat::RGBA8_SRGB) ? kFlagLinearizeColors : 0;
	cmd.PushConstants(constants);

	for (const UIDrawCmd& drawCmd : drawList.GetCommands())
	{
		if (drawCmd.IndexCount == 0 || drawCmd.Clip.W <= 0.0f || drawCmd.Clip.H <= 0.0f)
		{
			continue;
		}

		const float32 x0 = std::max(0.0f, drawCmd.Clip.X);
		const float32 y0 = std::max(0.0f, drawCmd.Clip.Y);
		const float32 x1 = std::min(fb.X, drawCmd.Clip.Right());
		const float32 y1 = std::min(fb.Y, drawCmd.Clip.Bottom());
		if (x1 <= x0 || y1 <= y0)
		{
			continue;
		}

		cmd.SetScissor(ScissorRect{ static_cast<int32>(x0), static_cast<int32>(y0), static_cast<uint32>(x1 - x0 + 0.5f), static_cast<uint32>(y1 - y0 + 0.5f) });
		cmd.DrawIndexed(drawCmd.IndexCount, 1, drawCmd.IndexOffset, 0, 0);
	}

	cmd.EndRendering();
}
