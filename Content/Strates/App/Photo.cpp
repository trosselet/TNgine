#include "Photo.h"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>

using namespace TNgine;

namespace Strates
{
	void Photo::Take(RHICommandList& cmd, VoxelRenderer& world, const UI::DrawList* interface_, Extent2D size)
	{
		TextureDesc desc;
		desc.Width = size.Width;
		desc.Height = size.Height;
		desc.Format = m_Device.GetSwapchainFormat();
		desc.Usage = TextureUsage::RenderTarget | TextureUsage::TransferSrc | TextureUsage::Sampled;
		desc.DebugName = "Strates photo";
		m_Image = m_Device.CreateTexture(desc);
		if (!m_Image) return;
		const bool alone = !world.Render(cmd, size, m_Image.get(), !interface_);   // the main menu
		if (alone && !interface_) { m_Image.reset(); return; }
		if (interface_ && !interface_->GetIndices().empty()) DrawInterface(cmd, *interface_, size, alone);
	}

	void Photo::DrawInterface(RHICommandList& cmd, const UI::DrawList& list, Extent2D size, bool alone)
	{
		using UI::UIVertex;
		if (!m_Pipeline)
		{
			// The same as the engine's UIRenderer, which only draws to the window.
			GraphicsPipelineDesc desc;
			desc.DebugName = "Strates photo interface";
			desc.Vertex.Buffers.push_back({ 0, std::uint32_t(sizeof(UIVertex)), VertexInputRate::PerVertex });
			desc.Vertex.Attributes = {
				{ 0, 0, RHIFormat::RG32_FLOAT, std::uint32_t(offsetof(UIVertex, Pos)) }, { 1, 0, RHIFormat::RG32_FLOAT, std::uint32_t(offsetof(UIVertex, UV)) },
				{ 2, 0, RHIFormat::RG32_FLOAT, std::uint32_t(offsetof(UIVertex, Local)) }, { 3, 0, RHIFormat::RGBA32_FLOAT, std::uint32_t(offsetof(UIVertex, Shape)) },
				{ 4, 0, RHIFormat::RGBA8_UNORM, std::uint32_t(offsetof(UIVertex, Fill)) }, { 5, 0, RHIFormat::RGBA8_UNORM, std::uint32_t(offsetof(UIVertex, Border)) },
				{ 6, 0, RHIFormat::R32_UINT, std::uint32_t(offsetof(UIVertex, Texture)) }, { 7, 0, RHIFormat::R32_UINT, std::uint32_t(offsetof(UIVertex, Mode)) } };
			desc.Rasterizer.Cull = CullMode::None;
			desc.Blend = BlendMode::AlphaBlend;
			desc.PushConstantSize = 16;
			m_Pipeline = m_Shaders.CreatePipeline(desc, "Shaders://Engine/ui.vert", "Shaders://Engine/ui.frag");
			SamplerDesc sampler;
			sampler.AddressU = sampler.AddressV = AddressMode::ClampToEdge;
			m_Sampler = m_Device.CreateSampler(sampler);
		}
		if (!m_Pipeline || !m_Pipeline->IsValid() || !m_Sampler) return;

		BufferDesc desc;
		desc.Memory = MemoryUsage::CPUToGPU;
		desc.Size = list.GetVertices().size() * sizeof(UIVertex);
		desc.Usage = BufferUsage::Vertex;
		m_Vertices = m_Device.CreateBuffer(desc);
		desc.Size = list.GetIndices().size() * sizeof(std::uint32_t);
		desc.Usage = BufferUsage::Index;
		m_Indices = m_Device.CreateBuffer(desc);
		if (!m_Vertices || !m_Indices) return;
		m_Vertices->Upload(list.GetVertices().data(), list.GetVertices().size() * sizeof(UIVertex));
		m_Indices->Upload(list.GetIndices().data(), list.GetIndices().size() * sizeof(std::uint32_t));

		const RHIFormat format = m_Device.GetSwapchainFormat();
		struct { float Width, Height; std::uint32_t Sampler, Flags; } constants{ float(size.Width), float(size.Height), m_Sampler->GetBindlessIndex(),
			format == RHIFormat::BGRA8_SRGB || format == RHIFormat::RGBA8_SRGB ? 1u : 0u };
		RenderingInfo info;
		info.Colors[0].Texture = m_Image.get();
		info.Colors[0].Load = alone ? LoadOp::Clear : LoadOp::Load;
		info.RenderArea = size;
		cmd.BeginRendering(info);
		cmd.SetViewport({ 0.0f, 0.0f, float(size.Width), float(size.Height), 0.0f, 1.0f });
		cmd.BindPipeline(m_Pipeline->Get());
		cmd.BindVertexBuffer(m_Vertices.get());
		cmd.BindIndexBuffer(m_Indices.get());
		cmd.PushConstants(constants);
		for (const UI::UIDrawCmd& part : list.GetCommands())
		{
			const float left = std::max(0.0f, part.Clip.X), top = std::max(0.0f, part.Clip.Y);
			const float right = std::min(constants.Width, part.Clip.Right()), bottom = std::min(constants.Height, part.Clip.Bottom());
			if (part.IndexCount == 0 || right <= left || bottom <= top) continue;
			cmd.SetScissor({ int(left), int(top), std::uint32_t(right - left + 0.5f), std::uint32_t(bottom - top + 0.5f) });
			cmd.DrawIndexed(part.IndexCount, 1, part.IndexOffset, 0, 0);
		}
		cmd.EndRendering();
	}

	bool Photo::Write(const std::string& path)

	{
		if (!m_Image) return false;
		const Ref<RHITexture> image = std::move(m_Image);
		m_Image.reset();
		std::vector<std::uint8_t> pixels;
		const std::uint32_t width = image->GetWidth(), height = image->GetHeight();
		if (!m_Device.ReadTexture(image.get(), pixels) || pixels.size() < std::size_t(width) * height * 4) return false;

		const RHIFormat format = m_Device.GetSwapchainFormat();
		const bool redFirst = format == RHIFormat::RGBA8_SRGB || format == RHIFormat::RGBA8_UNORM;
		const std::uint32_t row = (width * 3 + 3) & ~3u, size = row * height;
		std::vector<std::uint8_t> file(54 + std::size_t(size), 0);
		const auto put = [&](std::size_t at, std::uint32_t value, int bytes) { for (int i = 0; i < bytes; ++i) file[at + i] = std::uint8_t(value >> (8 * i)); };
		file[0] = 'B'; file[1] = 'M';
		put(2, 54 + size, 4); put(10, 54, 4); put(14, 40, 4); put(18, width, 4); put(22, height, 4); put(26, 1, 2); put(28, 24, 2); put(34, size, 4);
		for (std::uint32_t y = 0; y < height; ++y)
			for (std::uint32_t x = 0; x < width; ++x)
			{
				const std::uint8_t* from = &pixels[(std::size_t(height - 1 - y) * width + x) * 4];
				std::uint8_t* to = &file[54 + std::size_t(y) * row + x * 3];
				to[0] = from[redFirst ? 2 : 0]; to[1] = from[1]; to[2] = from[redFirst ? 0 : 2];
			}
		const std::filesystem::path target(std::u8string(path.begin(), path.end()));
		std::error_code error;
		std::filesystem::create_directories(target.parent_path(), error);
		std::ofstream out(target, std::ios::binary);
		out.write(reinterpret_cast<const char*>(file.data()), std::streamsize(file.size()));
		return out.good();
	}
}
