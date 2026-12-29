#include "VoxelRenderer.h"

#include <algorithm>

#include <glm/gtc/matrix_transform.hpp>

using namespace TNgine;

namespace Strates
{
	VoxelRenderer::VoxelRenderer(RHIDevice& device, ShaderLibrary& shaders) : m_Device(device)
	{
		GraphicsPipelineDesc desc;
		desc.Vertex.Buffers.push_back({ 0, std::uint32_t(sizeof(VoxelVertex)), VertexInputRate::PerVertex });
		desc.Vertex.Attributes = { { 0, 0, RHIFormat::RG32_UINT, 0 }, { 1, 0, RHIFormat::R32_UINT, 8 } };
		desc.DepthFormat = RHIFormat::D32_FLOAT;
		desc.PushConstantSize = sizeof(PushConstants);
		desc.Depth = { true, true, CompareOp::Less };

		desc.DebugName = "Strates solid";
		m_Passes[0] = shaders.CreatePipeline(desc, "Strates://Shaders/voxel.vert", "Strates://Shaders/voxel.frag");
		desc.DebugName = "Strates cutout";
		m_Passes[1] = shaders.CreatePipeline(desc, "Strates://Shaders/voxel.vert", "Strates://Shaders/voxel_cutout.frag");
		desc.DebugName = "Strates water";
		desc.Blend = BlendMode::AlphaBlend;
		desc.Rasterizer.Cull = CullMode::None;   // seen from below too
		desc.Depth.WriteEnable = false;
		m_Passes[2] = shaders.CreatePipeline(desc, "Strates://Shaders/voxel.vert", "Strates://Shaders/voxel_water.frag");

		desc.Vertex = {};
		desc.DebugName = "Strates outline";
		desc.Topology = PrimitiveTopology::LineList;
		desc.Depth.Compare = CompareOp::LessEqual;
		m_Outline = shaders.CreatePipeline(desc, "Strates://Shaders/outline.vert", "Strates://Shaders/outline.frag");

		GraphicsPipelineDesc body = desc;
		body.DebugName = "Strates creatures";
		body.Topology = PrimitiveTopology::TriangleList;
		body.Blend = BlendMode::Opaque;
		body.Depth = { true, true, CompareOp::Less };
		m_Creatures = shaders.CreatePipeline(body, "Strates://Shaders/body.vert", "Strates://Shaders/voxel.frag");

		GraphicsPipelineDesc corner = body;
		corner.DebugName = "Strates map";
		corner.Depth = { false, false, CompareOp::Always };
		m_Corner = shaders.CreatePipeline(corner, "Strates://Shaders/map.vert", "Strates://Shaders/map.frag");

		desc.DebugName = "Strates sky";
		desc.Topology = PrimitiveTopology::TriangleList;
		desc.Blend = BlendMode::Opaque;
		m_Sky = shaders.CreatePipeline(desc, "Strates://Shaders/sky.vert", "Strates://Shaders/sky.frag");

		SamplerDesc sampler;
		sampler.MagFilter = Filter::Nearest;
		sampler.MinFilter = Filter::Nearest;      // inside a tile only: tiles never bleed into each other
		sampler.MipFilter = MipmapMode::Linear;
		sampler.AddressU = sampler.AddressV = AddressMode::ClampToEdge;
		sampler.DebugName = "Strates tiles";
		m_Sampler = device.CreateSampler(sampler);
	}

	void VoxelRenderer::SetTiles(const TileSet& tiles)
	{
		const auto levels = tiles.BuildAtlas();
		TextureDesc desc;
		desc.Width = desc.Height = kAtlasSize;
		desc.MipLevels = kTileLevels;
		desc.Format = RHIFormat::RGBA8_SRGB;
		desc.Usage = TextureUsage::Sampled | TextureUsage::TransferDst;
		desc.InitialData = levels[0].data();
		desc.DebugName = "Strates tiles";
		m_Atlas = m_Device.CreateTexture(desc);
		for (std::uint32_t level = 1; m_Atlas && level < desc.MipLevels; ++level)
		{
			TextureRegion region;
			region.MipLevel = level;
			m_Device.UploadTexture(m_Atlas.get(), levels[level].data(), region);
		}
	}

	std::uint32_t VoxelRenderer::AddPicture(const std::vector<Pixel>& pixels, int size)
	{
		TextureDesc desc;
		desc.Width = desc.Height = std::uint32_t(size);
		desc.Format = RHIFormat::RGBA8_SRGB;
		desc.Usage = TextureUsage::Sampled | TextureUsage::TransferDst;
		desc.InitialData = pixels.data();
		desc.DebugName = "Strates picture";
		m_Pictures.push_back(m_Device.CreateTexture(desc));
		return m_Pictures.back() ? m_Pictures.back()->GetBindlessIndex() : 0u;
	}

	void VoxelRenderer::Clear()
	{
		m_Sections.clear();
		m_Visible.clear();
		m_Pictures.clear();
		m_Stats = {};
		m_HasView = m_HasMap = false;
	}

	void VoxelRenderer::SetSection(const glm::ivec3& place, const SectionMesh& mesh)
	{
		if (const auto old = m_Sections.find(place); old != m_Sections.end())
		{
			m_Stats.Bytes -= std::size_t(old->second.Vertices->GetSize());
			m_Sections.erase(old);
		}
		if (!mesh.Empty())
		{
			// Written by the processor where the graphics card reads it (they share their memory on small
			// computers): no copy to wait for.
			BufferDesc desc;
			desc.Size = mesh.VertexCount() * sizeof(VoxelVertex);
			desc.Usage = BufferUsage::Vertex;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Strates section";
			Section section;
			section.Vertices = m_Device.CreateBuffer(desc);
			if (!section.Vertices) return;
			std::uint32_t face = 0;
			for (std::size_t pass = 0; pass < kRenderPasses; ++pass)
			{
				const auto& vertices = mesh.Passes[pass];
				section.First[pass] = face;
				section.Count[pass] = std::uint32_t(vertices.size() / 4);
				if (!vertices.empty()) section.Vertices->Upload(vertices.data(), vertices.size() * sizeof(VoxelVertex), DeviceSize(face) * 4 * sizeof(VoxelVertex));
				face += section.Count[pass];
				EnsureIndices(section.Count[pass]);
			}
			m_Stats.Bytes += std::size_t(desc.Size);
			m_Sections.emplace(place, std::move(section));
		}
		m_Stats.Sections = int(m_Sections.size());
	}

	void VoxelRenderer::EnsureIndices(std::uint32_t faces)
	{
		if (faces <= m_IndexedFaces) return;
		m_IndexedFaces = std::max(faces, std::max(m_IndexedFaces * 2, 16384u));
		std::vector<std::uint32_t> indices;
		indices.reserve(std::size_t(m_IndexedFaces) * 6);
		for (std::uint32_t face = 0; face < m_IndexedFaces; ++face)
			for (std::uint32_t corner : { 0u, 1u, 2u, 2u, 3u, 0u }) indices.push_back(face * 4 + corner);
		BufferDesc desc;
		desc.Size = indices.size() * sizeof(std::uint32_t);
		desc.Usage = BufferUsage::Index;
		desc.Memory = MemoryUsage::GPUOnly;
		desc.InitialData = indices.data();
		desc.DebugName = "Strates faces";
		m_Indices = m_Device.CreateBuffer(desc);
	}

	void VoxelRenderer::EnsureDepth(Extent2D size)
	{
		if (m_Depth && m_Depth->GetWidth() == size.Width && m_Depth->GetHeight() == size.Height) return;
		TextureDesc desc;
		desc.Width = size.Width;
		desc.Height = size.Height;
		desc.Format = RHIFormat::D32_FLOAT;
		desc.Usage = TextureUsage::DepthStencil;
		desc.DebugName = "Strates depth";
		m_Depth = m_Device.CreateTexture(desc);
	}

	void VoxelRenderer::Collect(const glm::mat4& viewProjection)
	{
		// The planes of the view: a section entirely behind one of them is not drawn.
		glm::vec4 planes[5];
		const glm::mat4 rows = glm::transpose(viewProjection);
		planes[0] = rows[3] + rows[0]; planes[1] = rows[3] - rows[0];
		planes[2] = rows[3] + rows[1]; planes[3] = rows[3] - rows[1];
		planes[4] = rows[2];

		m_Visible.clear();
		constexpr float size = float(kSectionSize);
		for (const auto& [place, section] : m_Sections)
		{
			const glm::vec3 origin = glm::vec3(place) * size - m_View.Eye;
			const glm::vec3 center = origin + size * 0.5f;
			if (glm::length(glm::vec2(center.x, center.z)) > m_View.ViewDistance + size * 0.75f) continue;
			bool seen = true;
			for (const glm::vec4& plane : planes)
			{
				const glm::vec3 farthest(plane.x > 0 ? size : 0.0f, plane.y > 0 ? size : 0.0f, plane.z > 0 ? size : 0.0f);
				if (glm::dot(glm::vec3(plane), origin + farthest) + plane.w < 0.0f) { seen = false; break; }
			}
			if (seen) m_Visible.push_back({ &section, origin, glm::dot(center, center) });
		}
		std::sort(m_Visible.begin(), m_Visible.end(), [](const Visible& a, const Visible& b) { return a.Distance < b.Distance; });
	}

	void VoxelRenderer::DrawPass(RHICommandList& cmd, RenderPass pass, PushConstants& constants)
	{
		const std::size_t index = std::size_t(pass);
		if (!m_Passes[index] || !m_Passes[index]->IsValid()) return;
		cmd.BindPipeline(m_Passes[index]->Get());
		cmd.BindIndexBuffer(m_Indices.get());
		constants.Pass = std::uint32_t(index);
		auto draw = [&](const Visible& visible)
		{
			const std::uint32_t faces = visible.What->Count[index];
			if (!faces) return;
			constants.Origin = glm::vec4(visible.Origin, 0.0f);
			cmd.PushConstants(constants);
			cmd.BindVertexBuffer(visible.What->Vertices.get());
			cmd.DrawIndexed(faces * 6, 1, 0, int(visible.What->First[index] * 4));
			++m_Stats.Drawn;
			m_Stats.Triangles += std::size_t(faces) * 2;
		};
		// Solid things nearest first (what they hide costs nothing), water farthest first (it blends).
		if (pass == RenderPass::Translucent) std::for_each(m_Visible.rbegin(), m_Visible.rend(), draw);
		else std::for_each(m_Visible.begin(), m_Visible.end(), draw);
	}

	RHIBuffer* VoxelRenderer::OfFrame(std::vector<Ref<RHIBuffer>>& all, std::size_t size, const char* name)
	{
		all.resize(m_Device.GetFramesInFlight() + 1);
		auto& buffer = all[m_Device.GetFrameIndex() % all.size()];
		if (!buffer)
		{
			BufferDesc desc;
			desc.Size = size;
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = name;
			buffer = m_Device.CreateBuffer(desc);
		}
		return buffer.get();
	}

	void VoxelRenderer::DrawMap(RHICommandList& cmd, PushConstants& constants)
	{
		constexpr std::size_t kCells = std::size_t(MapPicture::kSide * MapPicture::kSide);
		if (m_Map.Cells.size() != kCells || !m_Corner || !m_Corner->IsValid()) return;
		RHIBuffer* buffer = OfFrame(m_Maps, kCells * sizeof(std::uint32_t), "Strates map");
		if (!buffer) return;
		buffer->Upload(m_Map.Cells.data(), kCells * sizeof(std::uint32_t));
		cmd.BindPipeline(m_Corner->Get());
		constants.Origin = m_Map.Where;
		constants.Extra = glm::vec4(m_Map.Middle, m_Map.Yaw, float(MapPicture::kShown));
		constants.Atlas = std::uint32_t(MapPicture::kSide);
		constants.Pass = buffer->GetBindlessIndex();
		cmd.PushConstants(constants);
		cmd.Draw(6);
	}

	void VoxelRenderer::DrawBodies(RHICommandList& cmd, PushConstants& constants)
	{
		constexpr std::size_t kMostParts = 1024;
		const std::size_t count = std::min(m_View.Bodies.size(), kMostParts);
		if (count == 0 || !m_Creatures || !m_Creatures->IsValid()) return;
		RHIBuffer* buffer = OfFrame(m_Parts, kMostParts * sizeof(PartData), "Strates creatures");
		if (!buffer) return;
		std::vector<PartData> parts(count);
		for (std::size_t i = 0; i < count; ++i)
		{
			const BodyPart& part = m_View.Bodies[i];
			parts[i] = { glm::vec4(part.Center - m_View.Eye, float(part.Tile)), glm::vec4(part.Turn[0] * part.Half.x, part.Sky), glm::vec4(part.Turn[1] * part.Half.y, part.Lamp),
				glm::vec4(part.Turn[2] * part.Half.z, part.Glow), glm::vec4(part.Color, part.Grain) };
		}
		buffer->Upload(parts.data(), parts.size() * sizeof(PartData));
		cmd.BindPipeline(m_Creatures->Get());
		constants.Pass = buffer->GetBindlessIndex();
		cmd.PushConstants(constants);
		cmd.Draw(36, std::uint32_t(count));
	}

	bool VoxelRenderer::Render(RHICommandList& cmd, Extent2D size, RHITexture* target, bool alone)
	{
		if (!m_HasView || !m_Atlas || size.Width == 0 || size.Height == 0) return false;
		EnsureDepth(size);

		FrameData frame;
		const glm::mat4 projection = glm::perspective(m_View.FovY, float(size.Width) / float(size.Height), 0.08f, m_View.ViewDistance * 2.0f + 200.0f);
		frame.ViewProjection = projection * m_View.Rotation;
		frame.InverseViewProjection = glm::inverse(frame.ViewProjection);
		const float fogEnd = m_View.Underwater ? m_View.WaterSight : m_View.ViewDistance, fogStart = m_View.Underwater ? 1.0f : m_View.ViewDistance * 0.55f;
		frame.Eye = glm::vec4(m_View.Eye, m_View.Time);
		frame.SunDirection = glm::vec4(m_View.SunDirection, m_View.Night);
		frame.SunLight = glm::vec4(m_View.SunLight, fogStart);
		frame.SkyLight = glm::vec4(m_View.SkyLight, fogEnd);
		frame.Zenith = glm::vec4(m_View.Zenith, m_View.Molten ? 2.0f : m_View.Underwater ? 1.0f : 0.0f);
		frame.Horizon = glm::vec4(m_View.Horizon, m_View.Embers);

		RHIBuffer* buffer = OfFrame(m_Frames, sizeof(FrameData), "Strates frame");
		if (!buffer) return false;
		buffer->Upload(&frame, sizeof(frame));

		Collect(frame.ViewProjection);
		m_Stats.Drawn = 0;
		m_Stats.Triangles = 0;

		RenderingInfo info;
		info.Colors[0].Texture = target;
		info.Colors[0].Load = LoadOp::DontCare;   // the sky covers what the blocks leave
		info.Depth.Texture = m_Depth.get();
		info.RenderArea = size;
		TNGINE_GPU_SCOPE(cmd, "Strates");
		cmd.BeginRendering(info);
		cmd.SetViewport({ 0.0f, 0.0f, float(size.Width), float(size.Height), 0.0f, 1.0f });
		cmd.SetScissor({ 0, 0, size.Width, size.Height });

		PushConstants constants{};
		constants.Frame = buffer->GetBindlessIndex();
		constants.Atlas = m_Atlas->GetBindlessIndex();
		constants.Sampler = m_Sampler->GetBindlessIndex();
		if (m_Indices)
		{
			DrawPass(cmd, RenderPass::Opaque, constants);
			DrawPass(cmd, RenderPass::Cutout, constants);
		}
		DrawBodies(cmd, constants);
		if (m_Sky && m_Sky->IsValid())
		{
			cmd.BindPipeline(m_Sky->Get());
			cmd.PushConstants(constants);
			cmd.Draw(3);
		}
		if (m_Indices) DrawPass(cmd, RenderPass::Translucent, constants);
		if (m_View.HasTarget && m_View.Outline && m_Outline && m_Outline->IsValid())
		{
			cmd.BindPipeline(m_Outline->Get());
			for (const Edge& edge : *m_View.Outline)
			{
				constants.Origin = glm::vec4(m_View.Target + edge.From - m_View.Eye, 0.0f);
				constants.Extra = glm::vec4(edge.To - edge.From, m_View.Breaking);
				cmd.PushConstants(constants);
				cmd.Draw(2);
			}
		}
		if (m_HasMap && !alone) DrawMap(cmd, constants);
		if (!target) m_HasMap = false;   // given again with each interface
		cmd.EndRendering();
		return true;
	}
}
