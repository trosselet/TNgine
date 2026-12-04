#include "UIRenderer.h"

#include <cstddef>
#include <algorithm>
#include <cstring>

using namespace TNgine;
using namespace TNgine::UI;

namespace
{
	constexpr uint32 kFlagLinearizeColors = 1u << 0;
	constexpr uint32 kFlagPremultiplied = 1u << 1;
	constexpr uint32 kFlagHole = 1u << 2;
	constexpr uint32 kRefreshFrames = 240;   // all redrawn at least this often anyway (a thumbnail re-rendered in place)
	constexpr float32 kFullShare = 0.6f;     // a damaged rectangle bigger than this share of the screen: all redrawn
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

	// The cache: the back buffer's format (blending in the same space), premultiplied layers.
	desc.DebugName = "UI Cache";
	desc.Blend = BlendMode::Premultiplied;
	desc.ColorFormats = { device.GetSwapchainFormat() };
	m_CachePipeline = shaders.CreatePipeline(desc, "Shaders://Engine/ui.vert", "Shaders://Engine/ui.frag");
	desc.DebugName = "UI Cache Hole";
	desc.Blend = BlendMode::Opaque;
	m_HolePipeline = shaders.CreatePipeline(desc, "Shaders://Engine/ui.vert", "Shaders://Engine/ui.frag");

	GraphicsPipelineDesc composite;
	composite.DebugName = "UI Composite";
	composite.Rasterizer.Cull = CullMode::None;
	composite.Blend = BlendMode::Premultiplied;
	composite.ColorFormats = { RHIFormat::Swapchain };
	composite.PushConstantSize = sizeof(CompositeConstants);
	m_CompositePipeline = shaders.CreatePipeline(composite, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/ui_composite.frag");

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

	// One extra quad at the end: the damaged rectangle, cleared before it is redrawn.
	const DeviceSize vertexBytes = (vertices.size() + 4) * sizeof(UIVertex);
	const DeviceSize indexBytes = (indices.size() + 6) * sizeof(uint32);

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

	std::memcpy(buffers.Vertices->GetMappedData(), vertices.data(), vertices.size() * sizeof(UIVertex));
	std::memcpy(buffers.Indices->GetMappedData(), indices.data(), indices.size() * sizeof(uint32));

	TNGINE_GPU_SCOPE(cmd, "UI");
	const RHIFormat format = m_Device.GetSwapchainFormat();
	const uint32 linearize = (format == RHIFormat::BGRA8_SRGB || format == RHIFormat::RGBA8_SRGB) ? kFlagLinearizeColors : 0;
	if (++m_Stats.Frames >= 120)
	{
		m_Stats.LastFrames = m_Stats.Frames;
		m_Stats.LastRedraws = m_Stats.Redraws;
		m_Stats.LastFullRedraws = m_Stats.FullRedraws;
		m_Stats.LastDamagedShare = static_cast<float>(m_Stats.DamagedArea / m_Stats.Frames);
		m_Stats.Frames = 0;
		m_Stats.Redraws = 0;
		m_Stats.FullRedraws = 0;
		m_Stats.DamagedArea = 0.0;
	}

	const bool cacheReady = m_Stats.Cached && m_CachePipeline && m_CachePipeline->IsValid() && m_HolePipeline && m_HolePipeline->IsValid() &&
		m_CompositePipeline && m_CompositePipeline->IsValid() && m_Sampler;
	if (!cacheReady)
	{
		// Every element straight to the screen.
		++m_Stats.Redraws;
		RenderingInfo rendering;
		rendering.Colors[0].Load = LoadOp::Load;
		cmd.BeginRendering(rendering);
		cmd.BindVertexBuffer(buffers.Vertices.get());
		cmd.BindIndexBuffer(buffers.Indices.get(), IndexType::UInt32);
		cmd.BindPipeline(m_Pipeline->Get());
		for (size_t i = 0; i < drawList.GetCommands().size(); ++i) DrawCommandRange(drawList, cmd, i, linearize);   // in order
		cmd.EndRendering();
		return;
	}

	// ---- The cache: drawn again only when the UI changed ----
	const uint32 width = static_cast<uint32>(fb.X + 0.5f), height = static_cast<uint32>(fb.Y + 0.5f);
	if (!m_Cache || m_Cache->GetWidth() != width || m_Cache->GetHeight() != height)
	{
		TextureDesc desc;
		desc.Width = width;
		desc.Height = height;
		desc.Format = format;
		desc.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
		desc.DebugName = "UI Cache";
		m_Cache = m_Device.CreateTexture(desc);
		m_CacheValid = false;
	}
	if (!m_Cache) return;
	++m_FramesSinceRedraw;

	// What to draw again: all (first frame, resize, refresh), nothing (the same geometry), or the
	// rectangle round the elements that changed.
	bool full = !m_CacheValid || m_FramesSinceRedraw >= kRefreshFrames || fb.X != m_LastSize.X || fb.Y != m_LastSize.Y;
	bool partial = false;
	Rect damage;
	if (!full && !SameAsLast(drawList))
	{
		ComputeQuads(drawList, m_Quads);
		float32 x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
		auto grow = [&](const Rect& r) { x0 = std::min(x0, r.X); y0 = std::min(y0, r.Y); x1 = std::max(x1, r.Right()); y1 = std::max(y1, r.Bottom()); };
		// Both sorted by fingerprint: what is in one and not the other changed.
		size_t a = 0, b = 0;
		while (a < m_Quads.size() || b < m_LastQuads.size())
		{
			if (b >= m_LastQuads.size() || (a < m_Quads.size() && m_Quads[a].Hash < m_LastQuads[b].Hash)) grow(m_Quads[a++].Box);
			else if (a >= m_Quads.size() || m_LastQuads[b].Hash < m_Quads[a].Hash) grow(m_LastQuads[b++].Box);
			else { ++a; ++b; }
		}
		if (x1 > x0 && y1 > y0)
		{
			// A pixel round it for anti-aliased edges, inside the screen.
			x0 = std::max(0.0f, std::floor(x0) - 2.0f);
			y0 = std::max(0.0f, std::floor(y0) - 2.0f);
			x1 = std::min(fb.X, std::ceil(x1) + 2.0f);
			y1 = std::min(fb.Y, std::ceil(y1) + 2.0f);
			damage = { x0, y0, x1 - x0, y1 - y0 };
			if (damage.W * damage.H > fb.X * fb.Y * kFullShare) full = true;
			else partial = damage.W > 0.0f && damage.H > 0.0f;
		}
		if (!full) std::swap(m_LastQuads, m_Quads);
		m_LastVertices = vertices;
		m_LastIndices = indices;
		m_LastCommands = drawList.GetCommands();
	}
	if (full)
	{
		ComputeQuads(drawList, m_LastQuads);
		m_LastVertices = vertices;
		m_LastIndices = indices;
		m_LastCommands = drawList.GetCommands();
		m_LastSize = fb;
		m_FramesSinceRedraw = 0;
		m_CacheValid = true;
		damage = { 0.0f, 0.0f, fb.X, fb.Y };
	}

	if (full || partial)
	{
		++m_Stats.Redraws;
		m_Stats.FullRedraws += full ? 1 : 0;
		m_Stats.DamagedArea += (damage.W * damage.H) / std::max(fb.X * fb.Y, 1.0f);

		RenderingInfo cache;
		cache.Colors[0].Texture = m_Cache.get();
		cache.Colors[0].Load = full ? LoadOp::Clear : LoadOp::Load;
		cache.Colors[0].Clear = { 0.0f, 0.0f, 0.0f, 0.0f };
		cmd.BeginRendering(cache);
		cmd.BindVertexBuffer(buffers.Vertices.get());
		cmd.BindIndexBuffer(buffers.Indices.get(), IndexType::UInt32);
		if (partial)
		{
			// The damaged rectangle cleared (an extra quad after the UI's, written as transparent).
			UIVertex* extra = static_cast<UIVertex*>(buffers.Vertices->GetMappedData()) + vertices.size();
			const float32 corners[4][2] = { { damage.X, damage.Y }, { damage.Right(), damage.Y }, { damage.Right(), damage.Bottom() }, { damage.X, damage.Bottom() } };
			for (int i = 0; i < 4; ++i)
			{
				extra[i] = UIVertex{};
				extra[i].Pos[0] = corners[i][0];
				extra[i].Pos[1] = corners[i][1];
			}
			const uint32 base = static_cast<uint32>(vertices.size());
			const uint32 quad[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
			std::memcpy(static_cast<uint32*>(buffers.Indices->GetMappedData()) + indices.size(), quad, sizeof(quad));
			cmd.BindPipeline(m_HolePipeline->Get());
			PushConstants constants{};
			constants.ScreenSize[0] = fb.X;
			constants.ScreenSize[1] = fb.Y;
			constants.Flags = linearize | kFlagHole;
			cmd.PushConstants(constants);
			cmd.SetScissor(ScissorRect{ static_cast<int32>(damage.X), static_cast<int32>(damage.Y), static_cast<uint32>(damage.W), static_cast<uint32>(damage.H) });
			cmd.DrawIndexed(6, 1, static_cast<uint32>(indices.size()), 0, 0);
		}
		// In order: ordinary commands premultiplied, live images as holes (what is drawn after
		// them, over the viewport, still lands in the cache); only those reaching the damage.
		bool holes = false;
		cmd.BindPipeline(m_CachePipeline->Get());
		for (size_t i = 0; i < drawList.GetCommands().size(); ++i)
		{
			const UIDrawCmd& drawCmd = drawList.GetCommands()[i];
			if (partial && (drawCmd.Clip.Right() <= damage.X || drawCmd.Clip.X >= damage.Right() || drawCmd.Clip.Bottom() <= damage.Y || drawCmd.Clip.Y >= damage.Bottom())) continue;
			if (drawCmd.Live != holes)
			{
				holes = drawCmd.Live;
				cmd.BindPipeline(holes ? m_HolePipeline->Get() : m_CachePipeline->Get());
			}
			DrawCommandRange(drawList, cmd, i, linearize | (holes ? kFlagHole : kFlagPremultiplied), partial ? &damage : nullptr);
		}
		cmd.EndRendering();
	}

	// ---- The frame: the live images, then the cached UI over them ----
	RenderingInfo rendering;
	rendering.Colors[0].Load = LoadOp::Load;
	cmd.BeginRendering(rendering);
	cmd.SetScissor(ScissorRect{ 0, 0, width, height });
	cmd.BindVertexBuffer(buffers.Vertices.get());
	cmd.BindIndexBuffer(buffers.Indices.get(), IndexType::UInt32);
	cmd.BindPipeline(m_Pipeline->Get());
	DrawCommands(drawList, cmd, true, linearize);
	cmd.SetScissor(ScissorRect{ 0, 0, width, height });
	cmd.BindPipeline(m_CompositePipeline->Get());
	CompositeConstants composite{};
	composite.Source = m_Cache->GetBindlessIndex();
	composite.Sampler = m_Sampler->GetBindlessIndex();
	cmd.PushConstants(composite);
	cmd.Draw(3);
	cmd.EndRendering();
}

bool UIRenderer::SameAsLast(const DrawList& drawList) const
{
	const auto& vertices = drawList.GetVertices();
	const auto& indices = drawList.GetIndices();
	const auto& commands = drawList.GetCommands();
	if (drawList.GetFramebufferSize().X != m_LastSize.X || drawList.GetFramebufferSize().Y != m_LastSize.Y) return false;
	if (vertices.size() != m_LastVertices.size() || indices.size() != m_LastIndices.size() || commands.size() != m_LastCommands.size()) return false;
	if (std::memcmp(vertices.data(), m_LastVertices.data(), vertices.size() * sizeof(UIVertex)) != 0) return false;
	if (std::memcmp(indices.data(), m_LastIndices.data(), indices.size() * sizeof(uint32)) != 0) return false;
	for (size_t i = 0; i < commands.size(); ++i)
	{
		const UIDrawCmd& a = commands[i];
		const UIDrawCmd& b = m_LastCommands[i];
		if (a.IndexOffset != b.IndexOffset || a.IndexCount != b.IndexCount || a.Live != b.Live ||
			a.Clip.X != b.Clip.X || a.Clip.Y != b.Clip.Y || a.Clip.W != b.Clip.W || a.Clip.H != b.Clip.H)
		{
			return false;
		}
	}
	return true;
}

void UIRenderer::DrawCommandRange(const DrawList& drawList, RHICommandList& cmd, size_t index, uint32 flags, const Rect* within)
{
	const UIDrawCmd& drawCmd = drawList.GetCommands()[index];
	const Vec2 fb = drawList.GetFramebufferSize();
	if (drawCmd.IndexCount == 0 || drawCmd.Clip.W <= 0.0f || drawCmd.Clip.H <= 0.0f) return;
	float32 x0 = std::max(0.0f, drawCmd.Clip.X);
	float32 y0 = std::max(0.0f, drawCmd.Clip.Y);
	float32 x1 = std::min(fb.X, drawCmd.Clip.Right());
	float32 y1 = std::min(fb.Y, drawCmd.Clip.Bottom());
	if (within)
	{
		x0 = std::max(x0, within->X);
		y0 = std::max(y0, within->Y);
		x1 = std::min(x1, within->Right());
		y1 = std::min(y1, within->Bottom());
	}
	if (x1 <= x0 || y1 <= y0) return;

	PushConstants constants{};
	constants.ScreenSize[0] = fb.X;
	constants.ScreenSize[1] = fb.Y;
	constants.Sampler = m_Sampler ? m_Sampler->GetBindlessIndex() : 0;
	constants.Flags = flags;
	cmd.PushConstants(constants);
	cmd.SetScissor(ScissorRect{ static_cast<int32>(x0), static_cast<int32>(y0), static_cast<uint32>(x1 - x0 + 0.5f), static_cast<uint32>(y1 - y0 + 0.5f) });
	cmd.DrawIndexed(drawCmd.IndexCount, 1, drawCmd.IndexOffset, 0, 0);
}

void UIRenderer::DrawCommands(const DrawList& drawList, RHICommandList& cmd, bool live, uint32 flags)
{
	for (size_t i = 0; i < drawList.GetCommands().size(); ++i)
	{
		if (drawList.GetCommands()[i].Live == live) DrawCommandRange(drawList, cmd, i, flags);
	}
}

void UIRenderer::ComputeQuads(const DrawList& drawList, std::vector<QuadKey>& out) const
{
	out.clear();
	const auto& vertices = drawList.GetVertices();
	const auto& indices = drawList.GetIndices();
	for (const UIDrawCmd& drawCmd : drawList.GetCommands())
	{
		// Every primitive is a quad: 6 indices over 4 vertices in a row.
		for (uint32 i = drawCmd.IndexOffset; i + 6 <= drawCmd.IndexOffset + drawCmd.IndexCount; i += 6)
		{
			const uint32 first = indices[i];
			if (first + 4 > vertices.size()) continue;
			uint64 hash = 1469598103934665603ull ^ (drawCmd.Live ? 0x9E3779B97F4A7C15ull : 0ull);
			static_assert((4 * sizeof(UIVertex)) % sizeof(uint64) == 0, "a quad's vertices hash as whole 64-bit words");
			uint64 words[4 * sizeof(UIVertex) / sizeof(uint64)];
			std::memcpy(words, &vertices[first], sizeof(words));
			for (uint64 word : words) hash = (hash ^ word) * 1099511628211ull;
			const float32 clip[4] = { drawCmd.Clip.X, drawCmd.Clip.Y, drawCmd.Clip.W, drawCmd.Clip.H };
			uint64 clipWords[2];
			std::memcpy(clipWords, clip, sizeof(clip));
			hash = (hash ^ clipWords[0]) * 1099511628211ull;
			hash = (hash ^ clipWords[1]) * 1099511628211ull;

			// Where it lands: its quad, inside its clip.
			float32 qx0 = vertices[first].Pos[0], qy0 = vertices[first].Pos[1], qx1 = qx0, qy1 = qy0;
			for (uint32 v = first; v < first + 4; ++v)
			{
				qx0 = std::min(qx0, vertices[v].Pos[0]); qy0 = std::min(qy0, vertices[v].Pos[1]);
				qx1 = std::max(qx1, vertices[v].Pos[0]); qy1 = std::max(qy1, vertices[v].Pos[1]);
			}
			qx0 = std::max(qx0, drawCmd.Clip.X); qy0 = std::max(qy0, drawCmd.Clip.Y);
			qx1 = std::min(qx1, drawCmd.Clip.Right()); qy1 = std::min(qy1, drawCmd.Clip.Bottom());
			if (qx1 <= qx0 || qy1 <= qy0) continue;   // clipped away: changes nothing on screen
			out.push_back({ hash, Rect{ qx0, qy0, qx1 - qx0, qy1 - qy0 } });
		}
	}
	std::sort(out.begin(), out.end(), [](const QuadKey& a, const QuadKey& b) { return a.Hash < b.Hash; });
}
