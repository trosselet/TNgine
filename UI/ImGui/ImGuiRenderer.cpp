#include "ImGuiRenderer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace TNgine::UI
{
	namespace
	{
		constexpr uint32 kFlagLinearizeVertexColors = 1u << 0;

		// Standard draw callbacks: empty on purpose, used as identifiers by the render loop.
		void DrawCallbackResetRenderState(const ImDrawList*, const ImDrawCmd*) {}
		void DrawCallbackSetSamplerLinear(const ImDrawList*, const ImDrawCmd*) {}
		void DrawCallbackSetSamplerNearest(const ImDrawList*, const ImDrawCmd*) {}

		bool IsSrgb(RHIFormat format)
		{
			return format == RHIFormat::BGRA8_SRGB || format == RHIFormat::RGBA8_SRGB;
		}

		// Copies a rectangle of an ImGui texture as tightly packed RGBA8.
		// Alpha8 is expanded to (255, 255, 255, a) so no backend needs a channel swizzle.
		std::vector<byte> ExtractRGBA(ImTextureData* texture, int x, int y, int w, int h)
		{
			std::vector<byte> out(static_cast<size_t>(w) * h * 4);
			byte* dst = out.data();

			for (int row = 0; row < h; ++row)
			{
				const byte* src = static_cast<const byte*>(texture->GetPixelsAt(x, y + row));
				if (texture->Format == ImTextureFormat_Alpha8)
				{
					for (int col = 0; col < w; ++col)
					{
						*dst++ = 255; *dst++ = 255; *dst++ = 255; *dst++ = src[col];
					}
				}
				else
				{
					std::memcpy(dst, src, static_cast<size_t>(w) * 4);
					dst += static_cast<size_t>(w) * 4;
				}
			}

			return out;
		}
	}
}

TNgine::UI::ImGuiRenderer::ImGuiRenderer(RHIDevice& device, ShaderLibrary& shaders) : m_Device(device)
{
	ImGuiIO& io = ImGui::GetIO();
	io.BackendRendererName = "TNgine RHI";
	io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;   // large meshes with 16-bit indices
	io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;    // dynamic font atlas

	ImGuiPlatformIO& platformIO = ImGui::GetPlatformIO();
	platformIO.Renderer_TextureMaxWidth = static_cast<int>(device.GetCapabilities().MaxTextureSize);
	platformIO.Renderer_TextureMaxHeight = static_cast<int>(device.GetCapabilities().MaxTextureSize);
	platformIO.DrawCallback_ResetRenderState = DrawCallbackResetRenderState;
	platformIO.DrawCallback_SetSamplerLinear = DrawCallbackSetSamplerLinear;
	platformIO.DrawCallback_SetSamplerNearest = DrawCallbackSetSamplerNearest;

	SamplerDesc samplerDesc;
	samplerDesc.MinFilter = Filter::Linear;
	samplerDesc.MagFilter = Filter::Linear;
	samplerDesc.AddressU = AddressMode::ClampToEdge;
	samplerDesc.AddressV = AddressMode::ClampToEdge;
	samplerDesc.AddressW = AddressMode::ClampToEdge;
	samplerDesc.DebugName = "ImGui Sampler Linear";
	m_Sampler = device.CreateSampler(samplerDesc);

	samplerDesc.MinFilter = Filter::Nearest;
	samplerDesc.MagFilter = Filter::Nearest;
	samplerDesc.MipFilter = MipmapMode::Nearest;
	samplerDesc.DebugName = "ImGui Sampler Nearest";
	m_SamplerNearest = device.CreateSampler(samplerDesc);

	GraphicsPipelineDesc desc;
	desc.DebugName = "ImGui";
	desc.Vertex.Buffers.push_back({ 0, static_cast<uint32>(sizeof(ImDrawVert)), VertexInputRate::PerVertex });
	desc.Vertex.Attributes = {
		{ 0, 0, RHIFormat::RG32_FLOAT,  static_cast<uint32>(offsetof(ImDrawVert, pos)) },
		{ 1, 0, RHIFormat::RG32_FLOAT,  static_cast<uint32>(offsetof(ImDrawVert, uv)) },
		{ 2, 0, RHIFormat::RGBA8_UNORM, static_cast<uint32>(offsetof(ImDrawVert, col)) },
	};
	desc.Rasterizer.Cull = CullMode::None;
	desc.Depth = { false, false, CompareOp::Always };
	desc.Blend = BlendMode::AlphaBlend;
	desc.ColorFormats = { RHIFormat::Swapchain };
	desc.PushConstantSize = sizeof(PushConstants);

	// Hot reloadable like any other engine shader.
	m_Pipeline = shaders.CreatePipeline(desc, "Shaders://Engine/imgui.vert", "Shaders://Engine/imgui.frag");

	m_Frames.resize(std::max(1u, device.GetFramesInFlight()));
}

TNgine::UI::ImGuiRenderer::~ImGuiRenderer()
{
	// Release every texture ImGui asked us to create (font atlas, ...).
	for (ImTextureData* texture : ImGui::GetPlatformIO().Textures)
	{
		if (texture->RefCount == 1)
		{
			DestroyTexture(texture);
		}
	}

	ImGuiPlatformIO& platformIO = ImGui::GetPlatformIO();
	platformIO.DrawCallback_ResetRenderState = nullptr;
	platformIO.DrawCallback_SetSamplerLinear = nullptr;
	platformIO.DrawCallback_SetSamplerNearest = nullptr;

	ImGuiIO& io = ImGui::GetIO();
	io.BackendRendererName = nullptr;
	io.BackendFlags &= ~(ImGuiBackendFlags_RendererHasVtxOffset | ImGuiBackendFlags_RendererHasTextures);
}

void TNgine::UI::ImGuiRenderer::UpdateTexture(ImTextureData* texture)
{
	if (texture->Status == ImTextureStatus_WantCreate)
	{
		TNGINE_ASSERT(texture->TexID == ImTextureID_Invalid && texture->BackendUserData == nullptr);

		const std::vector<byte> pixels = ExtractRGBA(texture, 0, 0, texture->Width, texture->Height);

		TextureDesc desc;
		desc.Width = static_cast<uint32>(texture->Width);
		desc.Height = static_cast<uint32>(texture->Height);
		desc.Format = RHIFormat::RGBA8_UNORM;
		desc.Usage = TextureUsage::Sampled | TextureUsage::TransferDst;
		desc.InitialData = pixels.data();
		desc.DebugName = "ImGui Texture " + std::to_string(texture->UniqueID);

		Ref<RHITexture> rhiTexture = m_Device.CreateTexture(desc);
		if (!rhiTexture)
		{
			return;
		}

		texture->SetTexID(static_cast<ImTextureID>(rhiTexture->GetBindlessIndex()));
		texture->BackendUserData = new Ref<RHITexture>(std::move(rhiTexture));
		texture->SetStatus(ImTextureStatus_OK);
		return;
	}

	if (texture->Status == ImTextureStatus_WantUpdates)
	{
		auto* rhiTexture = static_cast<Ref<RHITexture>*>(texture->BackendUserData);
		if (!rhiTexture)
		{
			return;
		}

		// Upload the bounding box of all queued updates (rows repacked tightly).
		const ImTextureRect& rect = texture->UpdateRect;
		const std::vector<byte> pixels = ExtractRGBA(texture, rect.x, rect.y, rect.w, rect.h);

		TextureRegion region;
		region.X = rect.x;
		region.Y = rect.y;
		region.Width = rect.w;
		region.Height = rect.h;
		m_Device.UploadTexture(rhiTexture->get(), pixels.data(), region);

		texture->SetStatus(ImTextureStatus_OK);
		return;
	}

	if (texture->Status == ImTextureStatus_WantDestroy)
	{
		// The RHI defers the GPU destruction until no in-flight frame uses it.
		DestroyTexture(texture);
	}
}

void TNgine::UI::ImGuiRenderer::DestroyTexture(ImTextureData* texture)
{
	if (auto* rhiTexture = static_cast<Ref<RHITexture>*>(texture->BackendUserData))
	{
		delete rhiTexture;
	}

	texture->BackendUserData = nullptr;
	texture->SetTexID(ImTextureID_Invalid);
	texture->SetStatus(ImTextureStatus_Destroyed);
}

void TNgine::UI::ImGuiRenderer::EnsureCapacity(FrameBuffers& buffers, size_t vertexCount, size_t indexCount)
{
	const DeviceSize vertexBytes = static_cast<DeviceSize>(vertexCount) * sizeof(ImDrawVert);
	const DeviceSize indexBytes = static_cast<DeviceSize>(indexCount) * sizeof(ImDrawIdx);

	// Grow geometrically; released buffers are destroyed once the GPU is done with them.
	if (!buffers.Vertices || buffers.Vertices->GetSize() < vertexBytes)
	{
		BufferDesc desc;
		desc.Size = std::max<DeviceSize>(vertexBytes + vertexBytes / 2, 64 * 1024);
		desc.Usage = BufferUsage::Vertex;
		desc.Memory = MemoryUsage::CPUToGPU;
		desc.DebugName = "ImGui Vertices";
		buffers.Vertices = m_Device.CreateBuffer(desc);
	}

	if (!buffers.Indices || buffers.Indices->GetSize() < indexBytes)
	{
		BufferDesc desc;
		desc.Size = std::max<DeviceSize>(indexBytes + indexBytes / 2, 32 * 1024);
		desc.Usage = BufferUsage::Index;
		desc.Memory = MemoryUsage::CPUToGPU;
		desc.DebugName = "ImGui Indices";
		buffers.Indices = m_Device.CreateBuffer(desc);
	}
}

void TNgine::UI::ImGuiRenderer::SetupRenderState(ImDrawData* drawData, RHICommandList& cmd, FrameBuffers& buffers, uint32 fbWidth, uint32 fbHeight)
{
	cmd.BindPipeline(m_Pipeline->Get());

	if (drawData->TotalVtxCount > 0)
	{
		cmd.BindVertexBuffer(buffers.Vertices.get());
		cmd.BindIndexBuffer(buffers.Indices.get(), sizeof(ImDrawIdx) == 2 ? IndexType::UInt16 : IndexType::UInt32);
	}

	cmd.SetViewport(Viewport{ 0.0f, 0.0f, static_cast<float32>(fbWidth), static_cast<float32>(fbHeight), 0.0f, 1.0f });

	// ImGui space (top-left origin, Y down, in DisplayPos..DisplayPos+DisplaySize) -> Y-up NDC.
	const float L = drawData->DisplayPos.x;
	const float T = drawData->DisplayPos.y;
	const float W = drawData->DisplaySize.x;
	const float H = drawData->DisplaySize.y;

	m_Constants.Scale[0] = 2.0f / W;
	m_Constants.Scale[1] = -2.0f / H;
	m_Constants.Translate[0] = -1.0f - L * m_Constants.Scale[0];
	m_Constants.Translate[1] = 1.0f + T * (2.0f / H);
	m_Constants.Sampler = m_Sampler ? m_Sampler->GetBindlessIndex() : 0;
	// ImGui colours are authored in sRGB; an sRGB back buffer expects linear values.
	m_Constants.Flags = IsSrgb(m_Device.GetSwapchainFormat()) ? kFlagLinearizeVertexColors : 0;
	m_Constants.Texture = 0;

	cmd.PushConstants(m_Constants);
}

void TNgine::UI::ImGuiRenderer::Render(ImDrawData* drawData, RHICommandList& cmd)
{
	if (!drawData)
	{
		return;
	}

	// Texture requests must be honoured even when nothing is drawn.
	if (drawData->Textures)
	{
		for (ImTextureData* texture : *drawData->Textures)
		{
			if (texture->Status != ImTextureStatus_OK)
			{
				UpdateTexture(texture);
			}
		}
	}

	const uint32 fbWidth = static_cast<uint32>(drawData->DisplaySize.x * drawData->FramebufferScale.x);
	const uint32 fbHeight = static_cast<uint32>(drawData->DisplaySize.y * drawData->FramebufferScale.y);

	if (fbWidth == 0 || fbHeight == 0 || drawData->CmdLists.Size == 0 || !m_Pipeline || !m_Pipeline->IsValid())
	{
		return;
	}

	FrameBuffers& buffers = m_Frames[m_Device.GetFrameIndex() % m_Frames.size()];

	// One upload for the whole frame: every command list is packed back to back.
	if (drawData->TotalVtxCount > 0)
	{
		EnsureCapacity(buffers, static_cast<size_t>(drawData->TotalVtxCount), static_cast<size_t>(drawData->TotalIdxCount));
		if (!buffers.Vertices || !buffers.Indices)
		{
			return;
		}

		auto* vertexDst = static_cast<ImDrawVert*>(buffers.Vertices->GetMappedData());
		auto* indexDst = static_cast<ImDrawIdx*>(buffers.Indices->GetMappedData());

		for (const ImDrawList* list : drawData->CmdLists)
		{
			std::memcpy(vertexDst, list->VtxBuffer.Data, list->VtxBuffer.Size * sizeof(ImDrawVert));
			std::memcpy(indexDst, list->IdxBuffer.Data, list->IdxBuffer.Size * sizeof(ImDrawIdx));
			vertexDst += list->VtxBuffer.Size;
			indexDst += list->IdxBuffer.Size;
		}
	}

	TNGINE_GPU_SCOPE(cmd, "ImGui");

	RenderingInfo rendering;
	rendering.Colors[0].Load = LoadOp::Load;   // draw over the scene
	cmd.BeginRendering(rendering);

	SetupRenderState(drawData, cmd, buffers, fbWidth, fbHeight);

	const ImVec2 clipOffset = drawData->DisplayPos;
	const ImVec2 clipScale = drawData->FramebufferScale;

	uint32 globalVertexOffset = 0;
	uint32 globalIndexOffset = 0;

	for (const ImDrawList* list : drawData->CmdLists)
	{
		for (const ImDrawCmd& drawCmd : list->CmdBuffer)
		{
			if (drawCmd.UserCallback)
			{
				if (drawCmd.UserCallback == DrawCallbackResetRenderState)
				{
					SetupRenderState(drawData, cmd, buffers, fbWidth, fbHeight);
				}
				else if (drawCmd.UserCallback == DrawCallbackSetSamplerLinear || drawCmd.UserCallback == DrawCallbackSetSamplerNearest)
				{
					// Bindless: switching sampler is just a push constant.
					const Ref<RHISampler>& sampler = drawCmd.UserCallback == DrawCallbackSetSamplerLinear ? m_Sampler : m_SamplerNearest;
					m_Constants.Sampler = sampler ? sampler->GetBindlessIndex() : 0;
					cmd.PushConstants(&m_Constants.Sampler, sizeof(uint32), static_cast<uint32>(offsetof(PushConstants, Sampler)));
				}
				else
				{
					drawCmd.UserCallback(list, &drawCmd);
				}
				continue;
			}

			// Clip rectangle in framebuffer pixels, clamped to the target.
			const float minX = std::max(0.0f, (drawCmd.ClipRect.x - clipOffset.x) * clipScale.x);
			const float minY = std::max(0.0f, (drawCmd.ClipRect.y - clipOffset.y) * clipScale.y);
			const float maxX = std::min(static_cast<float>(fbWidth), (drawCmd.ClipRect.z - clipOffset.x) * clipScale.x);
			const float maxY = std::min(static_cast<float>(fbHeight), (drawCmd.ClipRect.w - clipOffset.y) * clipScale.y);

			if (maxX <= minX || maxY <= minY)
			{
				continue;
			}

			cmd.SetScissor(ScissorRect{ static_cast<int32>(minX), static_cast<int32>(minY),
				static_cast<uint32>(maxX - minX), static_cast<uint32>(maxY - minY) });

			const uint32 textureIndex = static_cast<uint32>(drawCmd.GetTexID());
			if (textureIndex != m_Constants.Texture)
			{
				m_Constants.Texture = textureIndex;
				cmd.PushConstants(&m_Constants.Texture, sizeof(uint32), static_cast<uint32>(offsetof(PushConstants, Texture)));
			}

			cmd.DrawIndexed(drawCmd.ElemCount, 1, drawCmd.IdxOffset + globalIndexOffset, static_cast<int32>(drawCmd.VtxOffset + globalVertexOffset), 0);
		}

		globalIndexOffset += static_cast<uint32>(list->IdxBuffer.Size);
		globalVertexOffset += static_cast<uint32>(list->VtxBuffer.Size);
	}

	cmd.EndRendering();
}
