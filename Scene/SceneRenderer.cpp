#include "SceneRenderer.h"

#include "ModelAnimator.h"
#include <Core/Utils/Profiler.h>
#include "Particles.h"
#include "Frustum.h"
#include "Terrain.h"
#include "Foliage.h"
#include "Water.h"
#include "ReflectionProbes.h"
#include "RenderQuality.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/packing.hpp>

using namespace TNgine;

namespace
{
	constexpr RHIFormat kDepthFormat = RHIFormat::D32_FLOAT;
	constexpr RHIFormat kShadowFormat = RHIFormat::D32_FLOAT;
	constexpr uint32 kMostShadowMapsPerRow = 8;   // of the spot / point light atlas
	constexpr RHIFormat kHdrFormat = RHIFormat::RGBA16_FLOAT;
	constexpr uint32 kMaxBloomLevels = 6;
	constexpr RHIFormat kVelocityFormat = RHIFormat::RG16_FLOAT;
	constexpr uint32 kJitters = 16;           // places in the pixel before the same again

	// Evenly spread numbers in 0..1 (van der Corput / Halton).
	float Halton(uint32 index, uint32 base)
	{
		float result = 0.0f, part = 1.0f;
		for (; index > 0; index /= base)
		{
			part /= static_cast<float>(base);
			result += part * static_cast<float>(index % base);
		}
		return result;
	}

	// 0 is the white texture: a missing map leaves its factor alone (the normal map is tested).
	uint32 BindlessIndex(const Ref<RHITexture>& texture) { return texture ? texture->GetBindlessIndex() : 0u; }
}

const char* TNgine::ToString(SceneViewMode mode)
{
	switch (mode)
	{
	case SceneViewMode::Lit: return "Lit";
	case SceneViewMode::Unlit: return "Unlit";
	case SceneViewMode::Wireframe: return "Wireframe";
	case SceneViewMode::LightingOnly: return "Lighting only";
	case SceneViewMode::BaseColor: return "Base colour";
	case SceneViewMode::Normals: return "Normals";
	case SceneViewMode::Roughness: return "Roughness";
	case SceneViewMode::Metallic: return "Metallic";
	case SceneViewMode::AmbientOcclusion: return "Ambient occlusion";
	case SceneViewMode::LightComplexity: return "Light complexity";
	case SceneViewMode::Overdraw: return "Overdraw";
	case SceneViewMode::ShadowCascades: return "Shadow cascades";
	}
	return "Lit";
}

SceneRenderer::SceneRenderer(RHIDevice& device, ShaderLibrary& shaders) : m_Device(device)
{
	SamplerDesc samplerDesc;
	samplerDesc.MaxAnisotropy = 8.0f;
	samplerDesc.DebugName = "Scene Sampler";
	m_Sampler = device.CreateSampler(samplerDesc);

	GraphicsPipelineDesc desc;
	desc.DebugName = "Scene Mesh";
	desc.Vertex = Mesh::GetVertexLayout();
	desc.Rasterizer.Cull = CullMode::Back;
	desc.Rasterizer.Front = FrontFace::CounterClockWise;
	desc.Depth = { true, true, CompareOp::Less };
	desc.ColorFormats = { kHdrFormat };
	desc.DepthFormat = kDepthFormat;
	desc.PushConstantSize = sizeof(PushConstants);

	m_Pipeline = shaders.CreatePipeline(desc, "Shaders://Engine/mesh.vert", "Shaders://Engine/mesh.frag");
	desc.DebugName = "Scene Mesh Two-Sided";
	desc.Rasterizer.Cull = CullMode::None;
	m_PipelineTwoSided = shaders.CreatePipeline(desc, "Shaders://Engine/mesh.vert", "Shaders://Engine/mesh.frag");
	// See-through: blended over what is behind, depth tested but not written (drawn far to near).
	desc.DebugName = "Scene Mesh Blend Two-Sided";
	desc.Blend = BlendMode::AlphaBlend;
	desc.Depth = { true, false, CompareOp::Less };
	m_BlendPipelineTwoSided = shaders.CreatePipeline(desc, "Shaders://Engine/mesh.vert", "Shaders://Engine/mesh.frag");
	desc.DebugName = "Scene Mesh Blend";
	desc.Rasterizer.Cull = CullMode::Back;
	m_BlendPipeline = shaders.CreatePipeline(desc, "Shaders://Engine/mesh.vert", "Shaders://Engine/mesh.frag");
	// View modes: the edges of every triangle; every layer of every surface added up.
	desc.Blend = BlendMode::Opaque;
	desc.Depth = { true, true, CompareOp::LessEqual };
	desc.Rasterizer.Cull = CullMode::None;
	if (device.GetCapabilities().WireframeFill)
	{
		desc.DebugName = "Scene Wireframe";
		desc.Rasterizer.Polygon = PolygonMode::Line;
		m_WireframePipeline = shaders.CreatePipeline(desc, "Shaders://Engine/mesh.vert", "Shaders://Engine/mesh.frag");
		desc.Rasterizer.Polygon = PolygonMode::Fill;
	}
	desc.DebugName = "Scene Overdraw";
	desc.Blend = BlendMode::Additive;
	desc.Depth = { false, false, CompareOp::Always };
	m_OverdrawPipeline = shaders.CreatePipeline(desc, "Shaders://Engine/mesh.vert", "Shaders://Engine/mesh.frag");

	// Moving objects again, over their own depth: how far they moved (temporal anti-aliasing).
	{
		GraphicsPipelineDesc velocity;
		velocity.DebugName = "Scene Velocity";
		velocity.Vertex = Mesh::GetVertexLayout();
		velocity.Rasterizer.Cull = CullMode::None;
		velocity.Rasterizer.Front = FrontFace::CounterClockWise;
		velocity.Depth = { true, false, CompareOp::Equal };
		velocity.ColorFormats = { kVelocityFormat };
		velocity.DepthFormat = kDepthFormat;
		velocity.PushConstantSize = sizeof(VelocityConstants);
		m_VelocityPipeline = shaders.CreatePipeline(velocity, "Shaders://Engine/velocity.vert", "Shaders://Engine/velocity.frag");
	}

	// Shadow casters: depth only, biased against self-shadowing acne.
	GraphicsPipelineDesc shadow;
	shadow.DebugName = "Scene Shadows";
	shadow.Vertex = Mesh::GetVertexLayout();
	shadow.Vertex.Attributes.resize(1);   // positions only (same buffer and stride)
	shadow.Rasterizer.Cull = CullMode::Back;
	shadow.Rasterizer.Front = FrontFace::CounterClockWise;
	shadow.Rasterizer.DepthBiasConstant = 1.0f;
	shadow.Rasterizer.DepthBiasSlope = 1.5f;
	shadow.Depth = { true, true, CompareOp::Less };
	shadow.ColorFormats = {};
	shadow.DepthFormat = kShadowFormat;
	shadow.PushConstantSize = sizeof(PushConstants);
	m_ShadowPipeline = shaders.CreatePipeline(shadow, "Shaders://Engine/shadow.vert", "Shaders://Engine/shadow.frag");
	// Cut-out casters: the texture's alpha decides where the shadow has holes (leaves, fences).
	shadow.DebugName = "Scene Shadows Masked";
	shadow.Vertex = Mesh::GetVertexLayout();
	shadow.Rasterizer.Cull = CullMode::None;
	m_ShadowMaskPipeline = shaders.CreatePipeline(shadow, "Shaders://Engine/shadow_mask.vert", "Shaders://Engine/shadow_mask.frag");

	// A map of the local atlas cleared alone: a triangle over it at the far depth (by its viewport).
	GraphicsPipelineDesc clear = shadow;
	clear.DebugName = "Scene Shadow Clear";
	clear.Vertex = {};
	clear.Rasterizer.DepthBiasConstant = 0.0f;
	clear.Rasterizer.DepthBiasSlope = 0.0f;
	clear.Depth = { true, true, CompareOp::Always };
	m_ShadowClearPipeline = shaders.CreatePipeline(clear, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/shadow.frag");

	// Post-processing: full-screen triangles, no vertex input.
	GraphicsPipelineDesc post;
	post.Rasterizer.Cull = CullMode::None;
	post.PushConstantSize = sizeof(PostConstants);
	post.DebugName = "Scene Sky";
	post.ColorFormats = { kHdrFormat };
	post.DepthFormat = kDepthFormat;   // drawn in the HDR pass (which has the depth), without testing it
	post.Depth = { false, false, CompareOp::Always };
	post.PushConstantSize = sizeof(PushConstants);
	m_SkyPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/sky.frag");
	post.DepthFormat = RHIFormat::Unknown;
	post.Depth = {};
	post.PushConstantSize = sizeof(PostConstants);
	post.DebugName = "Scene Bloom Downsample";
	post.ColorFormats = { kHdrFormat };
	m_BloomDownPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/bloom_down.frag");
	post.DebugName = "Scene Temporal Anti-Aliasing";
	post.PushConstantSize = sizeof(TaaConstants);
	m_TaaPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/taa.frag");
	post.PushConstantSize = sizeof(PostConstants);
	post.DebugName = "Scene Bloom Upsample";
	post.Blend = BlendMode::Additive;   // each level adds the blurred level below
	m_BloomUpPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/bloom_up.frag");
	post.DebugName = "Scene Auto Exposure";
	post.Blend = BlendMode::Opaque;
	post.ColorFormats = { RHIFormat::R16_FLOAT };
	m_ExposurePipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/auto_exposure.frag");
	post.DebugName = "Scene Ambient Occlusion";
	post.Blend = BlendMode::Opaque;   // (the bloom upsample above adds)
	post.ColorFormats = { RHIFormat::R8_UNORM };
	post.PushConstantSize = sizeof(AoConstants);
	m_OcclusionPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/ssao.frag");
	post.DebugName = "Scene Ambient Occlusion Blur";
	m_OcclusionBlurPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/ssao_blur.frag");
	post.PushConstantSize = sizeof(PostConstants);
	post.DebugName = "Scene Tone Mapping";
	post.Blend = BlendMode::Opaque;
	post.ColorFormats = { RHIFormat::Swapchain };
	post.DepthFormat = kDepthFormat;    // shares the pass with the depth-tested debug lines
	post.Depth = { false, false, CompareOp::Always };
	m_TonemapPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/tonemap.frag");
	post.DebugName = "Scene FXAA";
	m_FxaaPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/fxaa.frag");
	post.DebugName = "Scene Upscale";
	post.DepthFormat = RHIFormat::Unknown;
	m_UpscalePipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/upscale.frag");
	post.DepthFormat = kDepthFormat;
	post.DebugName = "Scene Tone Mapping (HDR capture)";
	post.ColorFormats = { kHdrFormat };
	m_TonemapHdrPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/tonemap.frag");
	post.ColorFormats = { RHIFormat::Swapchain };
	post.DebugName = "Scene Tone Mapping (LDR)";
	post.DepthFormat = RHIFormat::Unknown;
	m_TonemapLdrPipeline = shaders.CreatePipeline(post, "Shaders://Engine/fullscreen.vert", "Shaders://Engine/tonemap.frag");

	SamplerDesc postSampler;
	postSampler.MipFilter = MipmapMode::Nearest;
	postSampler.AddressU = postSampler.AddressV = postSampler.AddressW = AddressMode::ClampToEdge;
	postSampler.DebugName = "Scene Post Sampler";
	m_PostSampler = device.CreateSampler(postSampler);
	postSampler.MinFilter = postSampler.MagFilter = Filter::Nearest;
	postSampler.DebugName = "Scene Point Sampler";
	m_PointSampler = device.CreateSampler(postSampler);

	SamplerDesc skySampler;
	skySampler.AddressU = AddressMode::Repeat;
	skySampler.AddressV = skySampler.AddressW = AddressMode::ClampToEdge;
	skySampler.DebugName = "Scene Sky Sampler";
	m_SkySampler = device.CreateSampler(skySampler);

	// Hardware PCF: each tap returns the bilinear-filtered result of 4 depth comparisons.
	SamplerDesc shadowSampler;
	shadowSampler.MipFilter = MipmapMode::Nearest;
	shadowSampler.AddressU = shadowSampler.AddressV = shadowSampler.AddressW = AddressMode::ClampToEdge;
	shadowSampler.CompareEnable = true;
	shadowSampler.Compare = CompareOp::LessEqual;   // lit when the fragment is not behind the stored depth
	shadowSampler.DebugName = "Scene Shadow Sampler";
	m_ShadowSampler = device.CreateSampler(shadowSampler);

	// Debug lines: no vertex input (bindless buffer + gl_VertexIndex), tested against the scene
	// depth but not writing it, alpha blended so grids can fade out.
	GraphicsPipelineDesc lines;
	lines.DebugName = "Scene Lines";
	lines.Topology = PrimitiveTopology::LineList;
	lines.Rasterizer.Cull = CullMode::None;
	lines.Depth = { true, false, CompareOp::LessEqual };
	lines.Blend = BlendMode::AlphaBlend;
	lines.ColorFormats = { RHIFormat::Swapchain };
	lines.DepthFormat = kDepthFormat;
	lines.PushConstantSize = sizeof(PushConstants);
	m_LinePipeline = shaders.CreatePipeline(lines, "Shaders://Engine/lines.vert", "Shaders://Engine/lines.frag");

	// Particles: camera-facing quads from a bindless buffer, in the HDR pass, depth tested without
	// writing, premultiplied blending (alpha-blended and additive particles in one sorted draw).
	GraphicsPipelineDesc particles;
	particles.DebugName = "Scene Particles";
	particles.Topology = PrimitiveTopology::TriangleList;
	particles.Rasterizer.Cull = CullMode::None;
	particles.Depth = { true, false, CompareOp::LessEqual };
	particles.Blend = BlendMode::Premultiplied;
	particles.ColorFormats = { kHdrFormat };
	particles.DepthFormat = kDepthFormat;
	particles.PushConstantSize = sizeof(PushConstants);
	m_ParticlePipeline = shaders.CreatePipeline(particles, "Shaders://Engine/particles.vert", "Shaders://Engine/particles.frag");
	// Trails: camera-facing ribbons from a bindless buffer, blended like the particles.
	particles.DebugName = "Scene Trails";
	m_TrailPipeline = shaders.CreatePipeline(particles, "Shaders://Engine/trail.vert", "Shaders://Engine/trail.frag");
	// World text: glyph quads from a bindless buffer, the SDF font atlas, blended like the trails.
	particles.DebugName = "Scene Text";
	m_TextPipeline = shaders.CreatePipeline(particles, "Shaders://Engine/text.vert", "Shaders://Engine/text.frag");
	// Water: a grid from the vertex index; it reads the scene's depth, so none is attached.
	particles.DebugName = "Scene Water";
	particles.Depth = { false, false, CompareOp::Always };
	particles.DepthFormat = RHIFormat::Unknown;
	m_WaterPipeline = shaders.CreatePipeline(particles, "Shaders://Engine/water.vert", "Shaders://Engine/water.frag");

	// Same lines, always on top (gizmos, handles).
	lines.DebugName = "Scene Overlay Lines";
	lines.Depth = { false, false, CompareOp::Always };
	m_OverlayLinePipeline = shaders.CreatePipeline(lines, "Shaders://Engine/lines.vert", "Shaders://Engine/lines.frag");

	EnsureFrames(1);
}

void SceneRenderer::EnsureFrames(uint32 passes)
{
	// A set of buffers for each frame in flight, and for each render of the same frame (a probe's
	// six faces): the GPU reads them after all of them are recorded.
	const size_t wanted = static_cast<size_t>(std::max(1u, m_Device.GetFramesInFlight())) * passes;
	while (m_Frames.size() < wanted)
	{
		FrameResources& frame = m_Frames.emplace_back();
		BufferDesc frameDesc;
		frameDesc.Size = sizeof(FrameData);
		frameDesc.Usage = BufferUsage::Storage;
		frameDesc.Memory = MemoryUsage::CPUToGPU;
		frameDesc.DebugName = "Scene FrameData";
		frame.Frame = m_Device.CreateBuffer(frameDesc);
	}
}

void SceneRenderer::EnsureDepth(Extent2D size)
{
	if (m_Depth && m_Depth->GetWidth() == size.Width && m_Depth->GetHeight() == size.Height)
	{
		return;
	}

	TextureDesc desc;
	desc.Width = size.Width;
	desc.Height = size.Height;
	desc.Format = kDepthFormat;
	desc.Usage = TextureUsage::DepthStencil | TextureUsage::Sampled;   // ambient occlusion reads it
	desc.DebugName = "Scene Depth";
	m_Depth = m_Device.CreateTexture(desc);
}

void SceneRenderer::EnsureHdr(Extent2D size)
{
	if (m_HdrColor && m_HdrColor->GetWidth() == size.Width && m_HdrColor->GetHeight() == size.Height)
	{
		return;
	}

	TextureDesc desc;
	desc.Width = size.Width;
	desc.Height = size.Height;
	desc.Format = kHdrFormat;
	desc.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
	desc.DebugName = "Scene HDR";
	m_HdrColor = m_Device.CreateTexture(desc);

	// Tone-mapped copy for FXAA, in the target's format (sRGB: sampling gives linear colour back).
	desc.Format = m_Device.GetSwapchainFormat();
	desc.DebugName = "Scene LDR";
	m_LdrColor = m_Device.CreateTexture(desc);
	desc.Format = kHdrFormat;

	// Ambient occlusion: half resolution, one channel.
	{
		TextureDesc ao;
		ao.Width = std::max(size.Width / 2, 1u);
		ao.Height = std::max(size.Height / 2, 1u);
		ao.Format = RHIFormat::R8_UNORM;
		ao.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
		ao.DebugName = "Scene Occlusion";
		m_Occlusion = m_Device.CreateTexture(ao);
		ao.DebugName = "Scene Occlusion Blurred";
		m_OcclusionBlurred = m_Device.CreateTexture(ao);
	}

	// Bloom chain: half resolution, then halving down to ~8 pixels (at most kMaxBloomLevels).
	m_BloomChain.clear();
	uint32 width = size.Width / 2, height = size.Height / 2;
	while (m_BloomChain.size() < kMaxBloomLevels && width >= 8 && height >= 8)
	{
		desc.Width = width;
		desc.Height = height;
		desc.DebugName = "Scene Bloom " + std::to_string(m_BloomChain.size());
		Ref<RHITexture> level = m_Device.CreateTexture(desc);
		if (!level) break;
		m_BloomChain.push_back(level);
		width /= 2;
		height /= 2;
	}
}

void SceneRenderer::UpdateSky(const SceneEnvironment& env, FrameResources& frame, FrameData& frameData)
{
	if (env.SkyImage != m_SkyImagePath)
	{
		m_SkyImagePath = env.SkyImage;   // (a file that fails is not tried again every frame)
		m_SkyImage = env.SkyImage.empty() ? SkyLighting::EnvironmentMap{} : SkyLighting::LoadEnvironmentMap(m_Device, env.SkyImage);
		m_SkyKey.clear();
	}
	const std::vector<float> key = { env.SkyTop.r, env.SkyTop.g, env.SkyTop.b, env.SkyHorizon.r, env.SkyHorizon.g, env.SkyHorizon.b,
		env.SkyGround.r, env.SkyGround.g, env.SkyGround.b, env.SkyIntensity, env.Fog ? env.FogDensity : 0.0f, env.FogColor.r, env.FogColor.g, env.FogColor.b };
	if (key != m_SkyKey)
	{
		m_SkyKey = key;
		const SkyLighting::Table table = SkyLighting::MakeTable(env);
		m_SkyData.assign(table.begin(), table.end());
		m_SkyData.insert(m_SkyData.end(), m_SkyImage.Harmonics.begin(), m_SkyImage.Harmonics.end());
		++m_SkyVersion;
	}
	if (!frame.Sky)
	{
		BufferDesc desc;
		desc.Size = static_cast<DeviceSize>(m_SkyData.size()) * sizeof(glm::vec4);
		desc.Usage = BufferUsage::Storage;
		desc.Memory = MemoryUsage::CPUToGPU;
		desc.DebugName = "Scene Sky Light";
		frame.Sky = m_Device.CreateBuffer(desc);
		frame.SkyVersion = 0;
	}
	if (!frame.Sky) return;
	if (frame.SkyVersion != m_SkyVersion)
	{
		frame.Sky->Upload(m_SkyData.data(), m_SkyData.size() * sizeof(glm::vec4));
		frame.SkyVersion = m_SkyVersion;
	}
	frameData.Sky = glm::uvec4(frame.Sky->GetBindlessIndex(), 0u, 0u, m_SkySampler ? m_SkySampler->GetBindlessIndex() : 0u);
	// A dim Ambient (night, indoors) dims the reflections with it.
	const float reflections = std::max(env.ReflectionIntensity, 0.0f) * std::clamp(frameData.LightColor.a / 0.2f, 0.0f, 1.0f);
	const float turn = glm::radians(env.SkyRotation);
	frameData.SkyParams = glm::vec4(reflections, std::cos(turn), std::sin(turn), 0.0f);
	if (m_SkyImage.IsValid())
	{
		frameData.Sky.y = m_SkyImage.Background->GetBindlessIndex();
		frameData.Sky.z = m_SkyImage.Reflections->GetBindlessIndex();
		frameData.SkyParams.w = static_cast<float>(m_SkyImage.Reflections->GetDesc().MipLevels - 1);
		frameData.SkyHorizon.a = 0.0f;   // the image has its own sun
	}
	if (!env.Sky) frameData.SkyHorizon.a = 0.0f;
}

uint32 SceneRenderer::UpdateExposure(RHICommandList& cmd, const SceneEnvironment& env)
{
	if (!env.AutoExposure || !m_PostSampler || !m_ExposurePipeline || !m_ExposurePipeline->IsValid())
	{
		m_ExposureValid = false;
		return 0;
	}
	for (Ref<RHITexture>& texture : m_Exposure)
	{
		if (texture) continue;
		TextureDesc desc;
		desc.Format = RHIFormat::R16_FLOAT;
		desc.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
		desc.DebugName = "Scene Exposure";
		texture = m_Device.CreateTexture(desc);
		if (!texture) return 0;
	}
	TNGINE_GPU_SCOPE(cmd, "Auto exposure");
	const float now = static_cast<float>(std::fmod(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), 3600.0));
	const float dt = std::clamp(now - m_ExposureTime, 0.0f, 0.25f);
	m_ExposureTime = now;
	const uint32 previous = m_ExposureIndex;
	m_ExposureIndex ^= 1u;

	PostConstants constants{};
	constants.Source = m_SceneColor->GetBindlessIndex();
	constants.Sampler = m_PostSampler->GetBindlessIndex();
	constants.Bloom = m_Exposure[previous]->GetBindlessIndex();
	constants.Mode = m_ExposureValid ? 0u : 1u;
	constants.Exposure = 1.0f - std::exp(-dt * std::max(env.AutoExposureSpeed, 0.0f));
	constants.Threshold = std::max(env.AutoExposureMin, 0.001f);
	constants.BloomIntensity = std::max(env.AutoExposureMax, 0.001f);
	RenderingInfo pass;
	pass.Colors[0].Texture = m_Exposure[m_ExposureIndex].get();
	pass.Colors[0].Load = LoadOp::DontCare;
	cmd.BeginRendering(pass);
	cmd.BindPipeline(m_ExposurePipeline->Get());
	cmd.PushConstants(constants);
	cmd.Draw(3);
	cmd.EndRendering();
	++m_Stats.PostPasses;
	m_ExposureValid = true;
	return m_Exposure[m_ExposureIndex]->GetBindlessIndex();
}

void SceneRenderer::RenderBloom(RHICommandList& cmd, const SceneEnvironment& environment, uint32 levels)
{
	TNGINE_GPU_SCOPE(cmd, "Bloom");

	PostConstants constants{};
	constants.Sampler = m_PostSampler->GetBindlessIndex();
	constants.Threshold = environment.BloomThreshold;

	const size_t count = std::min<size_t>(m_BloomChain.size(), std::max(levels, 1u));
	// Down: HDR -> level 0 (soft threshold, anti-firefly average) -> level 1 -> ...
	RHITexture* source = m_SceneColor;
	for (size_t i = 0; i < count; ++i)
	{
		RenderingInfo pass;
		pass.Colors[0].Texture = m_BloomChain[i].get();
		pass.Colors[0].Load = LoadOp::DontCare;
		cmd.BeginRendering(pass);
		cmd.BindPipeline(m_BloomDownPipeline->Get());
		constants.Source = source->GetBindlessIndex();
		constants.TexelSize = { 1.0f / float(source->GetWidth()), 1.0f / float(source->GetHeight()) };
		constants.Mode = i == 0 ? 1u : 0u;
		cmd.PushConstants(constants);
		cmd.Draw(3);
		cmd.EndRendering();
		++m_Stats.PostPasses;
		source = m_BloomChain[i].get();
	}

	// Up: each level adds a tent-filtered copy of the smaller one; level 0 ends up with all of them.
	for (size_t i = count - 1; i-- > 0;)
	{
		RHITexture* smaller = m_BloomChain[i + 1].get();
		RenderingInfo pass;
		pass.Colors[0].Texture = m_BloomChain[i].get();
		pass.Colors[0].Load = LoadOp::Load;
		cmd.BeginRendering(pass);
		cmd.BindPipeline(m_BloomUpPipeline->Get());
		constants.Source = smaller->GetBindlessIndex();
		constants.TexelSize = { 1.0f / float(smaller->GetWidth()), 1.0f / float(smaller->GetHeight()) };
		constants.Mode = 0u;
		cmd.PushConstants(constants);
		cmd.Draw(3);
		cmd.EndRendering();
		++m_Stats.PostPasses;
	}
}

void SceneRenderer::EnsureShadowMap(uint32 resolution)
{
	const uint32 size = resolution * 2;   // 2x2 cascades
	if (m_ShadowMap && m_ShadowMap->GetWidth() == size)
	{
		return;
	}

	TextureDesc desc;
	desc.Width = size;
	desc.Height = size;
	desc.Format = kShadowFormat;
	desc.Usage = TextureUsage::DepthStencil | TextureUsage::Sampled;
	desc.DebugName = "Scene Shadow Atlas";
	m_ShadowMap = m_Device.CreateTexture(desc);
}

void SceneRenderer::EnsureObjectCapacity(FrameResources& frame, uint32 count)
{
	if (frame.Objects && frame.ObjectCapacity >= count)
	{
		return;
	}

	const uint32 capacity = std::max(256u, count + count / 2);

	BufferDesc desc;
	desc.Size = static_cast<DeviceSize>(capacity) * sizeof(ObjectData);
	desc.Usage = BufferUsage::Storage;
	desc.Memory = MemoryUsage::CPUToGPU;
	desc.DebugName = "Scene ObjectData";
	frame.Objects = m_Device.CreateBuffer(desc);   // the old buffer is released safely (deferred)
	frame.ObjectCapacity = frame.Objects ? capacity : 0;
}

void SceneRenderer::UpdateFoliage(Scene& scene)
{
	m_Foliage.clear();
	const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
	const uint32 defaultSampler = m_Sampler ? m_Sampler->GetBindlessIndex() : 0;
	for (auto [handle, foliage, terrain] : scene.View<FoliageComponent, TerrainComponent>().each())
	{
		Entity entity = scene.Wrap(handle);
		if (!scene.IsActive(entity)) continue;
		glm::mat4 world = scene.GetWorldMatrix(entity);
		for (int i = 0; i < 3; ++i) world[i] = glm::vec4(glm::normalize(glm::vec3(world[i])), 0.0f);   // as its terrain: not scaled
		uint64 placed = 14695981039346656037ull;
		for (int c = 0; c < 4; ++c)
			for (int r = 0; r < 3; ++r) placed = (placed ^ glm::floatBitsToUint(world[c][r])) * 1099511628211ull;
		for (FoliageComponent::Type& type : foliage.Types)
		{
			if (!type.MeshAsset || !type.MeshAsset->IsValid()) continue;
			const uint64 key = Foliage::Key(terrain, type) ^ placed;
			if (key != type.PendingKey) { type.PendingKey = key; type.PendingSince = now; }
			// Wait for a pause while something is being dragged or painted (a rebuild costs milliseconds).
			if (key != type.BuiltKey && (type.BuiltKey == 0 || now - type.PendingSince > 0.12))
			{
				const Foliage::Result result = Foliage::Generate(terrain, type);
				std::vector<ObjectData> objects(result.Instances.size());
				const float height = std::max(type.MeshAsset->GetBoundsMax().y, 0.01f);
				for (size_t i = 0; i < objects.size(); ++i)
				{
					ObjectData& o = objects[i];
					o = {};
					o.Model = world * result.Instances[i].Model;
					o.Normal = glm::transpose(glm::inverse(o.Model));
					o.Color = glm::vec4(glm::min(type.Color * result.Instances[i].Tint, glm::vec3(1.0f)), 1.0f);
					o.Surface = glm::vec4(0.0f, type.Roughness, 1.0f, 1.0f);
					o.Textures0 = glm::uvec4(BindlessIndex(type.Texture), defaultSampler, 0u, 0u);
					o.Textures1 = glm::uvec4(0u, 0u, type.Texture ? 1u : 0u, glm::floatBitsToUint(type.AlphaCutoff));
					o.Skin = glm::uvec4(glm::floatBitsToUint(type.Sway), glm::floatBitsToUint(std::max(type.ViewDistance, 1.0f)), glm::floatBitsToUint(1.0f / height), 2u);
				}
				type.Tiles.clear();
				for (const Foliage::Chunk& chunk : result.Chunks) type.Tiles.push_back({ chunk.First, chunk.Count, chunk.Center, chunk.Radius + type.Sway });
				type.InstanceCount = static_cast<uint32>(objects.size());
				type.Instances.reset();
				if (!objects.empty())
				{
					BufferDesc desc;
					desc.Size = objects.size() * sizeof(ObjectData);
					desc.Usage = BufferUsage::Storage;
					desc.Memory = MemoryUsage::GPUOnly;
					desc.InitialData = objects.data();
					desc.DebugName = "Foliage " + type.Name;
					type.Instances = m_Device.CreateBuffer(desc);
				}
				type.BuiltKey = key;
			}
			if (type.Instances && !type.Tiles.empty()) m_Foliage.push_back({ &type, world });
		}
	}
}

void SceneRenderer::Render(Scene& scene, RHICommandList& cmd, RHITexture* target, Extent2D targetSize, const SceneRenderSettings& settings)
{
	TNGINE_PROFILE("Scene render");
	m_Stats = {};
	const float seconds = static_cast<float>(std::fmod(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), 3600.0));   // the wind blows in the editor too
	Terrain::UpdateMeshes(scene, &m_Device);   // sculpted or loaded terrains: their meshes again

	// A smaller picture, enlarged at the end (not for captures: their pixels are read as they are).
	const bool scaled = settings.RenderScale < 0.999f && !settings.CaptureHdr && !settings.SingleFrame && m_PostSampler &&
		m_UpscalePipeline && m_UpscalePipeline->IsValid() && targetSize.Width > 0 && targetSize.Height > 0;
	const Extent2D size = scaled ? ScaledSize(targetSize, settings.RenderScale) : targetSize;

	if (size.Width == 0 || size.Height == 0)
	{
		m_Lines.clear();
		m_OverlayLines.clear();
		return;
	}

	EnsureDepth(size);
	if (m_LastDepth && m_LastDepth == m_Depth)
	{
		// The previous frame's depth is read while this one's is drawn.
		std::swap(m_Depth, m_SpareDepth);
		EnsureDepth(size);
	}

	// ---- Camera ----
	glm::mat4 view(1.0f);
	glm::mat4 projection(1.0f);
	glm::vec3 cameraPosition(0.0f, 0.0f, 0.0f);
	const float aspect = static_cast<float>(targetSize.Width) / static_cast<float>(targetSize.Height);

	if (settings.OverrideCamera)
	{
		view = settings.View;
		projection = settings.Projection;
		cameraPosition = settings.CameraPosition;
	}
	else if (Entity camera = scene.GetPrimaryCamera())
	{
		const CameraComponent& cc = camera.GetComponent<CameraComponent>();
		const glm::mat4 cameraWorld = scene.GetWorldMatrix(camera);
		view = glm::inverse(cameraWorld);
		projection = glm::perspective(cc.FovY, aspect, cc.Near, cc.Far);   // RH, depth [0, 1], Y-up NDC
		cameraPosition = glm::vec3(cameraWorld[3]);
	}
	else
	{
		view = glm::lookAt(glm::vec3(0.0f, 2.0f, 6.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
		projection = glm::perspective(glm::radians(60.0f), aspect, 0.1f, 500.0f);
		cameraPosition = glm::vec3(0.0f, 2.0f, 6.0f);
	}

	// ---- Light (first directional light) ----
	FrameData frameData{};
	frameData.SteadyViewProjection = projection * view;
	frameData.ViewProjection = frameData.SteadyViewProjection;

	// View modes: the lit scene (with the lights shown alone or without them), or what the renderer
	// works from / what it costs, as it is (no picture effects in the way).
	const SceneViewMode viewMode = settings.ViewMode;
	const bool pictured = viewMode == SceneViewMode::Lit || viewMode == SceneViewMode::Unlit || viewMode == SceneViewMode::LightingOnly;
	const bool wireframe = viewMode == SceneViewMode::Wireframe && m_WireframePipeline && m_WireframePipeline->IsValid();
	const bool overdraw = viewMode == SceneViewMode::Overdraw && m_OverdrawPipeline && m_OverdrawPipeline->IsValid();
	frameData.Debug = glm::uvec4(static_cast<uint32>(viewMode), settings.SoftShadows ? 0u : 1u, 0u, 0u);

	// Temporal anti-aliasing: this frame a fraction of a pixel aside of the others.
	const bool temporal = pictured && settings.AntiAliasing && settings.TemporalAntiAliasing && !settings.SingleFrame && scene.GetEnvironment().Smoothing == AntiAliasing::Temporal &&
		m_TaaPipeline && m_TaaPipeline->IsValid() && m_VelocityPipeline && m_VelocityPipeline->IsValid() && m_PointSampler && m_PostSampler;
	glm::vec2 jitter(0.0f);   // pixels, right and down
	// Reflections of the scene: read from the previous frame's picture.
	const bool reflecting = pictured && !settings.SingleFrame && settings.SceneReflections && scene.GetEnvironment().SceneReflections && scene.GetEnvironment().ReflectionIntensity > 0.0f &&
		projection[2][3] != 0.0f && m_PointSampler && m_PostSampler;   // (an orthographic view has no distance to divide by)
	if (temporal || reflecting)
	{
		// Another scene, or a cut to another view: nothing to take from the previous picture.
		const glm::vec3 forward = -glm::normalize(glm::vec3(glm::inverse(view)[2]));
		const bool cut = m_LastScene != &scene || glm::length(cameraPosition - m_LastCameraPosition) > 10.0f || glm::dot(forward, m_LastCameraForward) < 0.5f;
		if (cut) m_HistoryValid = false;
		const bool sameSize = m_LastColor && m_LastDepth && m_LastColor->GetWidth() == size.Width && m_LastColor->GetHeight() == size.Height &&
			m_LastDepth->GetWidth() == size.Width && m_LastDepth->GetHeight() == size.Height;
		if (reflecting && !cut && sameSize)
		{
			frameData.Reflections = glm::uvec4(m_LastColor->GetBindlessIndex(), m_LastDepth->GetBindlessIndex(), m_PointSampler->GetBindlessIndex(), m_PostSampler->GetBindlessIndex());
			frameData.ReflectionParams = glm::vec4(-projection[2][2], projection[3][2], std::clamp(scene.GetEnvironment().SceneReflectionDistance, 0.1f, 1000.0f), 0.0f);
		}
		frameData.PreviousViewProjection = cut ? frameData.SteadyViewProjection : m_LastViewProjection;
		m_LastScene = &scene;
		m_LastCameraPosition = cameraPosition;
		m_LastCameraForward = forward;
		m_LastViewProjection = frameData.SteadyViewProjection;
		m_NoiseIndex = (m_NoiseIndex + 1) % 64;
	}
	else
	{
		m_LastScene = nullptr;
	}
	if (!reflecting)
	{
		m_LastColor.reset();
		m_LastDepth.reset();
		m_SpareColor.reset();
		m_SpareDepth.reset();
	}
	if (temporal)
	{
		m_JitterIndex = m_JitterIndex % kJitters + 1;
		jitter = glm::vec2(Halton(m_JitterIndex, 2), Halton(m_JitterIndex, 3)) - 0.5f;
		glm::mat4 aside(1.0f);
		aside[3] = glm::vec4(2.0f * jitter.x / static_cast<float>(size.Width), -2.0f * jitter.y / static_cast<float>(size.Height), 0.0f, 1.0f);
		frameData.ViewProjection = aside * frameData.SteadyViewProjection;

	}
	else
	{
		m_HistoryValid = false;
		m_History[0].reset();
		m_History[1].reset();
		m_Velocity.reset();
		m_Poses.clear();
	}
	frameData.InverseViewProjection = glm::inverse(frameData.ViewProjection);
	{
		const SceneEnvironment& env = scene.GetEnvironment();
		frameData.SkyTop = glm::vec4(env.SkyTop, std::max(env.SkyIntensity, 0.0f));
		frameData.SkyHorizon = glm::vec4(env.SkyHorizon, env.Sun ? 1.0f : 0.0f);
		frameData.SkyGround = glm::vec4(env.SkyGround, std::cos(glm::radians(std::clamp(env.SunSize, 0.05f, 20.0f) * 0.5f)));
		frameData.Fog = glm::vec4(env.FogColor, env.Fog ? std::max(env.FogDensity, 0.0f) : 0.0f);
		frameData.FogParams = glm::vec4(std::max(env.FogStart, 0.0f), std::max(env.SunIntensity, 0.0f), seconds, static_cast<float>(m_NoiseIndex));
	}
	frameData.CameraPosition = glm::vec4(cameraPosition, 1.0f);
	frameData.LightDirection = glm::vec4(glm::normalize(glm::vec3(-0.4f, -1.0f, -0.3f)), 1.0f);
	frameData.LightColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.2f);

	bool castShadows = false;
	float shadowDistance = 40.0f;
	for (auto [handle, light] : scene.View<DirectionalLightComponent>().each())
	{
		if (!scene.IsActive(scene.Wrap(handle))) continue;   // inactive entities are not drawn
		const glm::mat4 world = scene.GetWorldMatrix(scene.Wrap(handle));
		const glm::vec3 direction = glm::normalize(glm::vec3(world * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f)));
		frameData.LightDirection = glm::vec4(direction, light.Intensity);
		frameData.LightColor = glm::vec4(light.Color, light.Ambient);
		castShadows = light.CastShadows && light.ShadowDistance > 0.0f;
		shadowDistance = light.ShadowDistance;
		break;
	}

	// ---- Point and spot lights ----
	m_LightData.clear();
	m_ClusterLights.clear();
	const Frustum cameraFrustum = Frustum::FromMatrix(frameData.ViewProjection);
	bool anyCaster = false;          // in the scene, seen or not
	struct Caster
	{
		uint64 Id;
		size_t Light;                // index in m_LightData
		bool Point;
		glm::vec3 Position, Direction;
		float Range, Outer;
		float Distance;              // to the camera: the nearest get the maps
	};
	std::vector<Caster> casters;
	const glm::vec3 eye = settings.OverrideCamera ? settings.CameraPosition : glm::vec3(glm::inverse(view)[3]);
	for (auto [handle, light] : scene.View<PointLightComponent>().each())
	{
		if (!scene.IsActive(scene.Wrap(handle))) continue;   // inactive entities are not drawn
		if (light.Range <= 0.0f || light.Intensity <= 0.0f) continue;
		const glm::vec3 position = scene.GetWorldPosition(scene.Wrap(handle));
		anyCaster = anyCaster || light.CastShadows;
		if (!cameraFrustum.IntersectsSphere(position, light.Range)) continue;   // lights nothing in view
		m_ClusterLights.push_back({ position, light.Range });
		if (light.CastShadows) casters.push_back({ scene.Wrap(handle).GetUUID(), m_LightData.size(), true, position, glm::vec3(0.0f), light.Range, 0.0f, glm::length(position - eye) - light.Range });
		m_LightData.push_back({ glm::vec4(position, light.Range), glm::vec4(light.Color, light.Intensity), glm::vec4(0.0f), glm::vec4(0.0f) });
	}
	for (auto [handle, light] : scene.View<SpotLightComponent>().each())
	{
		if (!scene.IsActive(scene.Wrap(handle))) continue;   // inactive entities are not drawn
		if (light.Range <= 0.0f || light.Intensity <= 0.0f) continue;
		const glm::mat4 world = scene.GetWorldMatrix(scene.Wrap(handle));
		anyCaster = anyCaster || light.CastShadows;
		if (!cameraFrustum.IntersectsSphere(glm::vec3(world[3]), light.Range)) continue;
		const glm::vec3 direction = glm::normalize(glm::vec3(world * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f)));
		const float outer = std::clamp(light.OuterAngle, 0.001f, glm::radians(89.0f));
		const float inner = std::clamp(light.InnerAngle, 0.0f, outer);
		const float cosOuter = std::cos(outer);
		const float cosInner = std::max(std::cos(inner), cosOuter + 1e-4f);
		m_ClusterLights.push_back({ glm::vec3(world[3]), light.Range, direction, cosOuter });
		if (light.CastShadows) casters.push_back({ scene.Wrap(handle).GetUUID() ^ 1ull, m_LightData.size(), false, glm::vec3(world[3]), direction, light.Range, outer, glm::length(glm::vec3(world[3]) - eye) - light.Range });
		m_LightData.push_back({ glm::vec4(glm::vec3(world[3]), light.Range), glm::vec4(light.Color, light.Intensity),
			glm::vec4(direction, 1.0f), glm::vec4(cosOuter, 1.0f / (cosInner - cosOuter), 0.0f, 0.0f) });
	}
	m_Stats.Lights = static_cast<uint32>(m_LightData.size());

	// ---- Shadow cascades ----
	const glm::mat4 cameraWorld = glm::inverse(view);
	frameData.CameraForward = glm::vec4(-glm::normalize(glm::vec3(cameraWorld[2])), 0.0f);

	ShadowCascades cascades;
	const bool shadows = settings.Shadows && castShadows && m_ShadowPipeline && m_ShadowPipeline->IsValid() && m_ShadowSampler;
	if (shadows)
	{
		ShadowCascadeSettings cascadeSettings;
		cascadeSettings.Count = settings.ShadowCascadeCount;
		cascadeSettings.Distance = shadowDistance;
		cascadeSettings.Resolution = std::max(settings.ShadowResolution, 64u);
		cascades = ComputeShadowCascades(view, projection, glm::vec3(frameData.LightDirection), cascadeSettings);
		EnsureShadowMap(cascadeSettings.Resolution);
	}
	const bool drawShadows = shadows && m_ShadowMap;
	for (uint32 i = 0; i < kMaxShadowCascades; ++i)
	{
		frameData.ShadowMatrices[i] = cascades.ViewProjection[i];
		frameData.CascadeSplits[i] = i < cascades.Count ? cascades.SplitFar[i] : 0.0f;
		frameData.CascadeTexels[i] = i < cascades.Count ? cascades.TexelSize[i] : 0.0f;
	}
	frameData.Shadow = drawShadows
		? glm::uvec4(m_ShadowMap->GetBindlessIndex(), m_ShadowSampler->GetBindlessIndex(), cascades.Count, std::max(settings.ShadowResolution, 64u))
		: glm::uvec4(0u, m_ShadowSampler ? m_ShadowSampler->GetBindlessIndex() : 0u, 0u, 0u);   // the sampler serves the local shadows too

	// ---- Objects ----
	m_Objects.clear();
	m_LastJoints.swap(m_Joints);      // (with the poses before them at the end: not looked at)
	m_LastMorphs.swap(m_MorphWeights);
	m_LastPoses.swap(m_Poses);
	m_Poses.clear();
	m_Joints.clear();
	m_MorphWeights.clear();
	m_Motions.clear();
	m_TerrainLayers.clear();
	UpdateFoliage(scene);
	std::vector<glm::mat4> jointScratch;
	struct Draw
	{
		Mesh* MeshAsset;
		uint32 Object;
		uint32 Pass = 0;          // 0 culled, 1 two-sided (solid / cut-out); see-through ones go to `blended`
		bool Mask = false;        // cut-out: alpha-tested shadows
		float Distance = 0.0f;    // to the camera (see-through: drawn far to near; solid: near to far with FrontToBack)
		glm::vec3 Center = glm::vec3(0.0f);   // world bounding sphere (culling, spot / point shadows skip what they cannot reach)
		float Radius = 0.0f;
		bool InView = true;       // in the camera's frustum
		uint32 Entity = 0;
		uint32 Joints = 0;        // skinned: how many matrices
	};
	std::vector<Draw> draws;
	std::vector<Draw> blended;

	const uint32 defaultSampler = m_Sampler ? m_Sampler->GetBindlessIndex() : 0;

	for (auto [handle, transform, renderer] : scene.View<TransformComponent, MeshRendererComponent>().each())
	{
		if (!scene.IsActive(scene.Wrap(handle))) continue;   // inactive entities are not drawn
		if (!renderer.MeshAsset || !renderer.MeshAsset->IsValid())
		{
			continue;
		}

		ObjectData object{};
		object.Model = scene.GetWorldMatrix(scene.Wrap(handle));
		if (scene.GetRegistry().all_of<TerrainComponent>(handle))
		{
			// Terrains keep their size (Size, Height): the entity's scale is not theirs (as for physics).
			for (int i = 0; i < 3; ++i) object.Model[i] = glm::vec4(glm::normalize(glm::vec3(object.Model[i])), 0.0f);
		}
		if (const auto* billboard = scene.GetRegistry().try_get<BillboardComponent>(handle))
		{
			// Facing the camera: its +Z towards the eye (upright when locked), its scale kept.
			const glm::vec3 position(object.Model[3]);
			const glm::vec3 scale(glm::length(glm::vec3(object.Model[0])), glm::length(glm::vec3(object.Model[1])), glm::length(glm::vec3(object.Model[2])));
			glm::vec3 toEye = cameraPosition - position;
			if (billboard->LockY) toEye.y = 0.0f;
			if (glm::length(toEye) > 1e-5f)
			{
				const glm::vec3 back = glm::normalize(toEye);
				const glm::vec3 up = std::abs(back.y) > 0.999f ? glm::vec3(0.0f, 0.0f, -1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
				const glm::vec3 right = glm::normalize(glm::cross(up, back));
				const glm::mat4 facing(glm::vec4(right, 0.0f), glm::vec4(glm::cross(back, right), 0.0f), glm::vec4(back, 0.0f), glm::vec4(position, 1.0f));
				object.Model = facing * glm::mat4_cast(glm::quat(glm::radians(billboard->RotationOffset))) * glm::scale(glm::mat4(1.0f), scale);
			}
		}
		object.Normal = glm::transpose(glm::inverse(object.Model));
		object.Color = renderer.Color;
		object.Emissive = glm::vec4(renderer.Emissive, renderer.EmissiveStrength);
		object.Surface = glm::vec4(renderer.Metallic, renderer.Roughness, renderer.NormalScale, renderer.OcclusionStrength);
		object.Textures0 = glm::uvec4(BindlessIndex(renderer.Texture), defaultSampler, BindlessIndex(renderer.NormalMap), BindlessIndex(renderer.MetallicRoughnessMap));
		object.Textures1 = glm::uvec4(BindlessIndex(renderer.OcclusionMap), BindlessIndex(renderer.EmissiveMap),
			static_cast<uint32>(renderer.Alpha) | (renderer.DoubleSided ? 0x100u : 0u), glm::floatBitsToUint(renderer.AlphaCutoff));

		// A painted terrain: its layers go in this frame's layer buffer.
		if (const auto* terrain = scene.GetRegistry().try_get<TerrainComponent>(handle); terrain && terrain->PaintMap && !terrain->Layers.empty())
		{
			const size_t layers = std::min(terrain->Layers.size(), TerrainComponent::MaxLayers);
			object.Terrain = glm::uvec4(terrain->PaintMap->GetBindlessIndex(), 0u, static_cast<uint32>(m_TerrainLayers.size()), static_cast<uint32>(layers));
			const float metresPerUV = std::max(terrain->TextureTiling, 0.01f);
			const float texels = static_cast<float>(std::max(terrain->Resolution, 2u));
			for (size_t i = 0; i < layers; ++i)
			{
				const TerrainComponent::Layer& layer = terrain->Layers[i];
				m_TerrainLayers.push_back({ glm::vec4(layer.Color, layer.Roughness),
					glm::vec4(glm::uintBitsToFloat(BindlessIndex(layer.Texture)), metresPerUV / std::max(layer.Tiling, 0.01f),
						metresPerUV / std::max(terrain->Size, 0.01f) * (texels - 1.0f) / texels, metresPerUV) });
			}
		}

		const uint32 firstJoint = static_cast<uint32>(m_Joints.size());
		// Skinned: its joint matrices go in this frame's joint buffer (the shaders deform it).
		if (renderer.MeshAsset->GetSkinBuffer() && scene.GetRegistry().all_of<SkinnedMeshComponent>(handle))
		{
			ModelAnimator::JointMatrices(scene, scene.Wrap(handle), jointScratch);
			if (!jointScratch.empty())
			{
				object.Skin = glm::uvec4(renderer.MeshAsset->GetSkinBuffer()->GetBindlessIndex(), 0u, static_cast<uint32>(m_Joints.size()), renderer.MeshAsset->GetSkinPerVertex() > 1 ? 3u : 1u);
				m_Joints.insert(m_Joints.end(), jointScratch.begin(), jointScratch.end());
			}
		}

		// Morphed: the targets in use and their weights.
		float morphReach = 0.0f;
		if (const auto* morph = scene.GetRegistry().try_get<MorphTargetsComponent>(handle); morph && renderer.MeshAsset->GetMorphBuffer())
		{
			const size_t targets = std::min(morph->Weights.size(), renderer.MeshAsset->GetMorphNames().size());
			const uint32 first = static_cast<uint32>(m_MorphWeights.size());
			for (size_t t = 0; t < targets; ++t)
			{
				if (std::abs(morph->Weights[t]) < 1e-4f) continue;
				m_MorphWeights.push_back({ static_cast<uint32>(t * renderer.MeshAsset->GetVertexCount() * 2), morph->Weights[t] });
				morphReach += std::abs(morph->Weights[t]) * renderer.MeshAsset->GetMorphReach(t);
			}
			object.Morph = glm::uvec4(renderer.MeshAsset->GetMorphBuffer()->GetBindlessIndex(), 0u, first, static_cast<uint32>(m_MorphWeights.size()) - first);
		}

		Draw draw{ renderer.MeshAsset.get(), static_cast<uint32>(m_Objects.size()) };
		draw.Entity = static_cast<uint32>(entt::to_integral(handle));
		draw.Joints = static_cast<uint32>(m_Joints.size()) - firstJoint;
		draw.Pass = renderer.DoubleSided ? 1u : 0u;
		draw.Mask = renderer.Alpha == AlphaMode::Mask;
		{
			const glm::vec3 lo = renderer.MeshAsset->GetBoundsMin(), hi = renderer.MeshAsset->GetBoundsMax();
			draw.Center = glm::vec3(object.Model * glm::vec4((lo + hi) * 0.5f, 1.0f));
			const float scale = std::max({ glm::length(glm::vec3(object.Model[0])), glm::length(glm::vec3(object.Model[1])), glm::length(glm::vec3(object.Model[2])) });
			draw.Radius = (glm::length(hi - lo) * 0.5f + morphReach) * scale;
			if (object.Skin.w != 0u) draw.Radius *= 2.0f;   // animated: its pose can reach past the bind pose's bounds
			draw.InView = cameraFrustum.IntersectsSphere(draw.Center, draw.Radius);
			if (!draw.InView) ++m_Stats.Culled;
		}
		if (renderer.Alpha == AlphaMode::Blend)
		{
			const glm::vec3 centre(object.Model * glm::vec4((renderer.MeshAsset->GetBoundsMin() + renderer.MeshAsset->GetBoundsMax()) * 0.5f, 1.0f));
			draw.Distance = glm::length(centre - glm::vec3(frameData.CameraPosition));
			blended.push_back(draw);
		}
		else
		{
			draw.Distance = std::max(glm::length(draw.Center - cameraPosition) - draw.Radius, 0.0f);
			draws.push_back(draw);
		}
		m_Objects.push_back(object);
	}

	// Group by pipeline, then mesh: fewer binds. See-through ones: far to near.
	if (settings.FrontToBack)
	{
		// Copies of a mesh stay together (one instanced draw), the mesh with the nearest copy in view first.
		std::unordered_map<const Mesh*, float> nearest;
		for (const Draw& draw : draws)
		{
			const float distance = draw.InView ? draw.Distance : std::numeric_limits<float>::max();
			const auto [it, added] = nearest.try_emplace(draw.MeshAsset, distance);
			if (!added) it->second = std::min(it->second, distance);
		}
		struct Order { float Nearest; uint32 Index; };
		std::vector<Order> order(draws.size());
		for (size_t i = 0; i < draws.size(); ++i) order[i] = { nearest[draws[i].MeshAsset], static_cast<uint32>(i) };
		std::sort(order.begin(), order.end(), [&](const Order& x, const Order& y)
		{
			const Draw& a = draws[x.Index];
			const Draw& b = draws[y.Index];
			if (a.Pass != b.Pass) return a.Pass < b.Pass;
			if (x.Nearest != y.Nearest) return x.Nearest < y.Nearest;
			if (a.MeshAsset != b.MeshAsset) return a.MeshAsset < b.MeshAsset;
			if (a.InView != b.InView) return a.InView;   // those drawn next to each other: longer batches
			if (a.Distance != b.Distance) return a.Distance < b.Distance;
			return x.Index < y.Index;
		});
		std::vector<Draw> sorted;
		sorted.reserve(draws.size());
		for (const Order& entry : order) sorted.push_back(draws[entry.Index]);
		draws.swap(sorted);
	}
	else
	{
		std::sort(draws.begin(), draws.end(), [](const Draw& a, const Draw& b) { return a.Pass != b.Pass ? a.Pass < b.Pass : a.MeshAsset < b.MeshAsset; });
	}
	std::sort(blended.begin(), blended.end(), [](const Draw& a, const Draw& b) { return a.Distance > b.Distance; });

	// Objects stored in draw order: a run of the same mesh is one instanced draw (object index +
	// instance index in the shaders).
	{
		std::vector<ObjectData> ordered;
		ordered.reserve(m_Objects.size());
		for (std::vector<Draw>* list : { &draws, &blended })
		{
			for (Draw& draw : *list)
			{
				ordered.push_back(m_Objects[draw.Object]);
				draw.Object = static_cast<uint32>(ordered.size() - 1);
			}
		}
		m_Objects.swap(ordered);
	}
	// What moved since the previous frame, with where it was. Its old pose goes after this frame's.
	struct Moving { uint32 Object, Motion; Mesh* MeshAsset; };
	std::vector<Moving> moving;
	if (temporal)
	{
		for (const Draw& draw : draws)
		{
			const ObjectData& object = m_Objects[draw.Object];
			const uint32 joints = object.Skin.w == 1u || object.Skin.w == 3u ? draw.Joints : 0u;
			m_Poses[draw.Entity] = { object.Model, draw.MeshAsset, object.Skin.z, joints, object.Morph.z, object.Morph.w };
		}
		for (const Draw& draw : draws)
		{
			if (!draw.InView) continue;
			const auto found = m_LastPoses.find(draw.Entity);
			if (found == m_LastPoses.end() || found->second.MeshAsset != draw.MeshAsset) continue;   // just appeared
			const LastPose& last = found->second;
			const LastPose now = m_Poses[draw.Entity];
			if (last.Joints != now.Joints) continue;
			const bool moved = last.Model != now.Model || last.Morphs != now.Morphs ||
				(now.Joints > 0 && std::memcmp(&m_LastJoints[last.FirstJoint], &m_Joints[now.FirstJoint], now.Joints * sizeof(glm::mat4)) != 0) ||
				(now.Morphs > 0 && std::memcmp(&m_LastMorphs[last.FirstMorph], &m_MorphWeights[now.FirstMorph], now.Morphs * sizeof(MorphWeight)) != 0);
			if (!moved) continue;
			Motion motion{ last.Model, glm::uvec4(static_cast<uint32>(m_Joints.size()), static_cast<uint32>(m_MorphWeights.size()), last.Morphs, 0u) };
			m_Joints.insert(m_Joints.end(), m_LastJoints.begin() + last.FirstJoint, m_LastJoints.begin() + last.FirstJoint + last.Joints);
			m_MorphWeights.insert(m_MorphWeights.end(), m_LastMorphs.begin() + last.FirstMorph, m_LastMorphs.begin() + last.FirstMorph + last.Morphs);
			moving.push_back({ draw.Object, static_cast<uint32>(m_Motions.size()), draw.MeshAsset });
			m_Motions.push_back(motion);
		}
	}

	// Calls draw(first, instances) for each instanced draw of the kept objects: a run of the same mesh,
	// pass (and shadow kind) next to each other, all kept by `keep` (in view, in reach).
	auto forEachBatch = [](const std::vector<Draw>& list, bool shadowKind, auto&& keep, auto&& draw)
	{
		for (size_t first = 0; first < list.size();)
		{
			if (!keep(list[first])) { ++first; continue; }
			size_t end = first + 1;
			while (end < list.size() && list[end].MeshAsset == list[first].MeshAsset && list[end].Pass == list[first].Pass &&
				list[end].Object == list[end - 1].Object + 1 && (!shadowKind || list[end].Mask == list[first].Mask) && keep(list[end]))
			{
				++end;
			}
			draw(list[first], static_cast<uint32>(end - first));
			first = end;
		}
	};

	// Another render in the same frame: other buffers (those of the first are not read yet).
	const uint64 frameIndex = m_Device.GetFrameIndex();
	m_PassInFrame = frameIndex == m_LastFrameIndex ? m_PassInFrame + 1 : 0;
	m_LastFrameIndex = frameIndex;
	EnsureFrames(m_PassInFrame + 1);
	const size_t inFlight = std::max<size_t>(1, m_Device.GetFramesInFlight());
	FrameResources& frame = m_Frames[frameIndex % inFlight + inFlight * m_PassInFrame];
	EnsureObjectCapacity(frame, static_cast<uint32>(m_Objects.size()));

	// ---- Spot / point light shadow maps: the nearest casters in view get maps of the atlas ----
	uint32 mapsPerRow = 4;
	struct ShadowMapDraw { uint32 Map; glm::vec3 Position; float Range; };
	std::vector<ShadowTile> tiles;             // by map
	std::vector<ShadowMapDraw> mapDraws;       // those to draw again
	bool newAtlas = false;
	++m_FrameNumber;
	if (settings.LocalShadows && !casters.empty() && m_ShadowPipeline && m_ShadowPipeline->IsValid() && m_ShadowSampler &&
		m_ShadowClearPipeline && m_ShadowClearPipeline->IsValid())
	{
		std::sort(casters.begin(), casters.end(), [](const Caster& a, const Caster& b) { return a.Distance < b.Distance; });
		uint32 maps = 0;
		std::erase_if(casters, [&](const Caster& caster)
		{
			const uint32 needed = caster.Point ? 6u : 1u;
			if (maps + needed > kMostShadowMapsPerRow * kMostShadowMapsPerRow) return true;   // no room left: lit without shadows
			maps += needed;
			return false;
		});
		if (maps > mapsPerRow * mapsPerRow || (m_LocalShadowMap && m_ShadowAtlas.GetSize() == kMostShadowMapsPerRow * kMostShadowMapsPerRow)) mapsPerRow = kMostShadowMapsPerRow;   // (once large, it stays)
		const uint32 resolution = std::max(settings.LocalShadowResolution, 64u);
		if (!m_LocalShadowMap || m_LocalShadowMap->GetWidth() != resolution * mapsPerRow || m_ShadowAtlas.GetSize() != mapsPerRow * mapsPerRow)
		{
			TextureDesc desc;
			desc.Width = desc.Height = resolution * mapsPerRow;
			desc.Format = kShadowFormat;
			desc.Usage = TextureUsage::DepthStencil | TextureUsage::Sampled;
			desc.DebugName = "Scene Local Shadow Atlas";
			m_LocalShadowMap = m_Device.CreateTexture(desc);
			m_ShadowAtlas.Reset(mapsPerRow * mapsPerRow);
			newAtlas = true;
		}

		// What each object looks like to a shadow map.
		auto mix = [](uint64 hash, uint64 value) { hash = (hash ^ value) * 0x9E3779B97F4A7C15ull; return hash ^ (hash >> 32); };
		auto mixBytes = [&](uint64 hash, const void* data, size_t size)
		{
			for (size_t at = 0; at + 8 <= size; at += 8)
			{
				uint64 word;
				std::memcpy(&word, static_cast<const char*>(data) + at, 8);
				hash = mix(hash, word);
			}
			return hash;
		};
		std::vector<uint64> looks;
		looks.reserve(draws.size());
		for (const Draw& draw : draws)
		{
			const ObjectData& object = m_Objects[draw.Object];
			uint64 look = mixBytes(reinterpret_cast<uintptr_t>(draw.MeshAsset), &object.Model, sizeof(object.Model));
			look = mix(look, reinterpret_cast<uintptr_t>(draw.MeshAsset->GetVertexBuffer()));   // another one after a terrain edit
			if (draw.Mask) look = mix(look, (static_cast<uint64>(object.Textures0.x) << 32) | object.Textures1.w);
			for (uint32 w = 0; w < object.Morph.w; ++w) look = mixBytes(look, &m_MorphWeights[object.Morph.z + w], sizeof(MorphWeight));
			if (object.Skin.w != 0u) look = mix(look, m_FrameNumber);   // animated: always changing
			looks.push_back(look);
		}

		for (int attempt = 0; attempt < 2; ++attempt)
		{
			m_ShadowAtlas.BeginFrame();
			tiles.assign(m_ShadowAtlas.GetSize(), ShadowTile{});
			mapDraws.clear();
			m_Stats.ShadowedLights = 0;
			bool fits = true;
			for (const Caster& caster : casters)
			{
				uint64 signature = mixBytes(caster.Point ? 1u : 2u, &caster.Position, sizeof(glm::vec3) * 2);
				const float reach[2] = { caster.Range, caster.Outer };
				signature = mixBytes(signature, reach, sizeof(reach));
				uint64 reached = 0;   // (a sum: their order does not matter)
				for (size_t d = 0; d < draws.size(); ++d)
				{
					const glm::vec3 to = draws[d].Center - caster.Position;
					const float limit = caster.Range + draws[d].Radius;
					if (glm::dot(to, to) < limit * limit) reached += looks[d];
				}
				const uint32 needed = caster.Point ? 6u : 1u;
				const ShadowAtlas::Result room = m_ShadowAtlas.Acquire(caster.Id, needed, mix(signature, reached));
				if (room.First < 0)
				{
					fits = false;   // in pieces: start over from an empty atlas
					break;
				}
				uint32 map = static_cast<uint32>(room.First);
				m_LightData[caster.Light].Spot.z = static_cast<float>(map + 1);
				const float nearPlane = std::max(0.05f, caster.Range * 0.005f);
				auto addMap = [&](const glm::vec3& forward, const glm::vec3& up, float fov)
				{
					ShadowTile& tile = tiles[map];
					tile.ViewProjection = glm::perspective(fov, 1.0f, nearPlane, caster.Range) * glm::lookAt(caster.Position, caster.Position + forward, up);
					tile.Params = glm::vec4(2.0f * std::tan(fov * 0.5f) / static_cast<float>(resolution), 0.0f, 0.0f, 0.0f);
					if (room.Redraw) mapDraws.push_back({ map, caster.Position, caster.Range });
					++map;
				};
				if (caster.Point)
				{
					// Cube faces, in the order the shader picks them (+X -X +Y -Y +Z -Z).
					const float quarter = glm::half_pi<float>();
					addMap({ 1, 0, 0 }, { 0, 1, 0 }, quarter);
					addMap({ -1, 0, 0 }, { 0, 1, 0 }, quarter);
					addMap({ 0, 1, 0 }, { 0, 0, 1 }, quarter);
					addMap({ 0, -1, 0 }, { 0, 0, 1 }, quarter);
					addMap({ 0, 0, 1 }, { 0, 1, 0 }, quarter);
					addMap({ 0, 0, -1 }, { 0, 1, 0 }, quarter);
				}
				else
				{
					const glm::vec3 up = std::abs(caster.Direction.y) > 0.99f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
					addMap(caster.Direction, up, std::min(caster.Outer * 2.0f + glm::radians(4.0f), glm::radians(170.0f)));
				}
				++m_Stats.ShadowedLights;
			}
			if (fits) break;
			m_ShadowAtlas.Reset(m_ShadowAtlas.GetSize());
		}
		m_Stats.LocalShadowMaps = static_cast<uint32>(mapDraws.size());
	}
	if (m_LocalShadowMap && (!anyCaster || !settings.LocalShadows)) m_LocalShadowMap.reset();   // none in the scene: free it (deferred)

	if (!m_LightData.empty())
	{
		// The grid of the lights each part of the view needs.
		m_LightClusters.Build(view, projection, m_ClusterLights);
		const std::vector<uint32>& grid = m_LightClusters.GetData();
		m_Stats.MostLightsPerCell = m_LightClusters.GetMostInCell();
		if (!frame.LightGrid || frame.LightGridCapacity < grid.size())
		{
			const uint32 capacity = static_cast<uint32>(grid.size() + grid.size() / 2);
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(capacity) * sizeof(uint32);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Light Grid";
			frame.LightGrid = m_Device.CreateBuffer(desc);
			frame.LightGridCapacity = frame.LightGrid ? capacity : 0;
		}
		if (frame.LightGrid) frame.LightGrid->Upload(grid.data(), grid.size() * sizeof(uint32));
		frameData.Clusters = m_LightClusters.GetParams(static_cast<float>(size.Width), static_cast<float>(size.Height));

		const uint32 count = static_cast<uint32>(m_LightData.size());
		if (!frame.Lights || frame.LightCapacity < count)
		{
			const uint32 capacity = std::max(64u, count + count / 2);
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(capacity) * sizeof(LightData);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Lights";
			frame.Lights = m_Device.CreateBuffer(desc);
			frame.LightCapacity = frame.Lights ? capacity : 0;
		}
		if (frame.Lights && frame.LightGrid)
		{
			frame.Lights->Upload(m_LightData.data(), m_LightData.size() * sizeof(LightData));
			frameData.Lights = glm::uvec4(frame.Lights->GetBindlessIndex(), count, frame.LightGrid->GetBindlessIndex(), 0u);
		}
	}

	// Waters in view.
	m_Water.clear();
	for (Water::Surface surface : Water::Surfaces(scene))
	{
		const WaterComponent& water = *surface.Component;
		if (water.Size.x <= 0.0f || water.Size.y <= 0.0f) continue;
		// The scene's time, as physics (bodies ride the waves that are seen); it stands still in the
		// editor, where the waves move on their own clock.
		const float time = scene.GetTime() > 0.0f ? scene.GetTime() : seconds;
		surface.Time = time;
		// From under the surface: everything fades into the deep colour.
		float height;
		if (surface.HeightAt(cameraPosition, height) && cameraPosition.y < height)
		{
			frameData.Fog = glm::vec4(glm::mix(water.DeepColor, water.ShallowColor, 0.25f), 1.0f / std::max(water.Clarity * 1.5f, 0.1f));
			frameData.FogParams.x = 0.0f;
		}
		if (!cameraFrustum.IntersectsSphere(surface.Origin, glm::length(water.Size) * 0.5f + water.WaveHeight)) continue;
		const float cell = std::max(water.WaveHeight > 0.0f ? water.WaveLength / 14.0f : 1000.0f, 0.25f);   // the shortest wave still has its shape
		const glm::uvec2 cells(std::clamp(static_cast<uint32>(water.Size.x / cell), 1u, 300u), std::clamp(static_cast<uint32>(water.Size.y / cell), 1u, 300u));
		WaterData data;
		data.Origin = glm::vec4(surface.Origin, time);
		data.Placement = glm::vec4(surface.Cos, surface.Sin, water.Size);
		data.Shallow = glm::vec4(water.ShallowColor, water.Clarity);
		data.Deep = glm::vec4(water.DeepColor, water.Foam);
		data.Waves = glm::vec4(water.WaveHeight, water.WaveLength, water.WaveSpeed, water.Ripples);
		data.Scene = glm::uvec4(m_Depth->GetBindlessIndex(), m_PointSampler ? m_PointSampler->GetBindlessIndex() : 0u, cells.x, cells.y);
		data.Target = glm::vec4(1.0f / static_cast<float>(size.Width), 1.0f / static_cast<float>(size.Height), 0.0f, 0.0f);
		m_Water.push_back(data);
	}
	if (!m_Water.empty())
	{
		const uint32 count = static_cast<uint32>(m_Water.size());
		if (!frame.Water || frame.WaterCapacity < count)
		{
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(std::max(4u, count * 2)) * sizeof(WaterData);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Water";
			frame.Water = m_Device.CreateBuffer(desc);
			frame.WaterCapacity = frame.Water ? std::max(4u, count * 2) : 0;
		}
		if (frame.Water) frame.Water->Upload(m_Water.data(), m_Water.size() * sizeof(WaterData));
	}

	// Painted terrains' layers.
	if (!m_TerrainLayers.empty())
	{
		const uint32 count = static_cast<uint32>(m_TerrainLayers.size());
		if (!frame.TerrainLayers || frame.TerrainLayerCapacity < count)
		{
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(std::max(16u, count * 2)) * sizeof(TerrainLayerData);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Terrain Layers";
			frame.TerrainLayers = m_Device.CreateBuffer(desc);
			frame.TerrainLayerCapacity = frame.TerrainLayers ? std::max(16u, count * 2) : 0;
		}
		if (frame.TerrainLayers) frame.TerrainLayers->Upload(m_TerrainLayers.data(), m_TerrainLayers.size() * sizeof(TerrainLayerData));
		for (ObjectData& object : m_Objects)
		{
			if (object.Terrain.w == 0u) continue;
			if (frame.TerrainLayers) object.Terrain.y = frame.TerrainLayers->GetBindlessIndex();
			else object.Terrain.w = 0u;
		}
	}

	// Morph weights: one buffer for every morphed mesh of the frame.
	if (!m_MorphWeights.empty())
	{
		const uint32 count = static_cast<uint32>(m_MorphWeights.size());
		if (!frame.MorphWeights || frame.MorphCapacity < count)
		{
			const uint32 capacity = std::max(256u, count + count / 2);
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(capacity) * sizeof(MorphWeight);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Morph Weights";
			frame.MorphWeights = m_Device.CreateBuffer(desc);
			frame.MorphCapacity = frame.MorphWeights ? capacity : 0;
		}
		if (frame.MorphWeights) frame.MorphWeights->Upload(m_MorphWeights.data(), m_MorphWeights.size() * sizeof(MorphWeight));
		for (ObjectData& object : m_Objects)
		{
			if (object.Morph.w == 0u) continue;
			if (frame.MorphWeights) object.Morph.y = frame.MorphWeights->GetBindlessIndex();
			else object.Morph.w = 0u;   // no buffer: the base shape
		}
	}

	// Skinning matrices: one buffer for every skinned mesh of the frame.
	if (!m_Joints.empty())
	{
		const uint32 count = static_cast<uint32>(m_Joints.size());
		if (!frame.Joints || frame.JointCapacity < count)
		{
			const uint32 capacity = std::max(256u, count + count / 2);
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(capacity) * sizeof(glm::mat4);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Joints";
			frame.Joints = m_Device.CreateBuffer(desc);
			frame.JointCapacity = frame.Joints ? capacity : 0;
		}
		if (frame.Joints)
		{
			frame.Joints->Upload(m_Joints.data(), m_Joints.size() * sizeof(glm::mat4));
			for (ObjectData& object : m_Objects)
			{
				if (object.Skin.w) object.Skin.y = frame.Joints->GetBindlessIndex();
			}
		}
		else
		{
			for (ObjectData& object : m_Objects) object.Skin = glm::uvec4(0u);   // no buffer: drawn in the bind pose
		}
	}

	if (!tiles.empty() && m_LocalShadowMap && !casters.empty())
	{
		if (!frame.ShadowTiles)
		{
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(kMostShadowMapsPerRow) * kMostShadowMapsPerRow * sizeof(ShadowTile);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Shadow Tiles";
			frame.ShadowTiles = m_Device.CreateBuffer(desc);
		}
		if (frame.ShadowTiles)
		{
			frame.ShadowTiles->Upload(tiles.data(), tiles.size() * sizeof(ShadowTile));
			frameData.LocalShadows = glm::uvec4(m_LocalShadowMap->GetBindlessIndex(), frame.ShadowTiles->GetBindlessIndex(), mapsPerRow,
				std::max(settings.LocalShadowResolution, 64u));
		}
	}
	UpdateSky(scene.GetEnvironment(), frame, frameData);

	// Baked reflection probes (not while capturing one: no reflection of a reflection).
	m_ProbeData.clear();
	if (!settings.CaptureHdr && (viewMode == SceneViewMode::Lit || viewMode == SceneViewMode::LightingOnly))
	{
		for (auto [handle, probe] : scene.View<ReflectionProbeComponent>().each())
		{
			if (probe.Baked.empty() || !scene.IsActive(scene.Wrap(handle)) || m_ProbeData.size() >= 32) continue;
			ProbeMap& entry = m_ProbeMaps[probe.Baked];
			if (!entry.Map.IsValid() || entry.Version != probe.Version)
			{
				if (entry.Failed && entry.Version == probe.Version) continue;
				entry.Map = SkyLighting::LoadEnvironmentMap(m_Device, probe.Baked);
				entry.Version = probe.Version;
				entry.Failed = !entry.Map.IsValid();
				if (entry.Failed) continue;
			}
			const glm::mat4 world = scene.GetWorldMatrix(scene.Wrap(handle));
			const glm::vec3 scale(glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])), glm::length(glm::vec3(world[2])));
			const glm::vec3 center(world[3]), half = glm::abs(probe.Size) * scale * 0.5f;
			m_ProbeData.push_back({ glm::vec4(center - half, std::max(probe.BlendDistance, 0.01f)), glm::vec4(center + half, std::max(probe.Intensity, 0.0f)),
				glm::vec4(center, static_cast<float>(entry.Map.Reflections->GetDesc().MipLevels - 1)), glm::uvec4(entry.Map.Reflections->GetBindlessIndex(), 0u, 0u, 0u) });
		}
	}
	if (!m_ProbeData.empty())
	{
		if (!frame.Probes)
		{
			BufferDesc desc;
			desc.Size = 32 * sizeof(ProbeData);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Reflection Probes";
			frame.Probes = m_Device.CreateBuffer(desc);
		}
		if (frame.Probes)
		{
			frame.Probes->Upload(m_ProbeData.data(), m_ProbeData.size() * sizeof(ProbeData));
			frameData.Probes = glm::uvec4(frame.Probes->GetBindlessIndex(), static_cast<uint32>(m_ProbeData.size()), m_SkySampler ? m_SkySampler->GetBindlessIndex() : 0u, 0u);
		}
	}
	if (frame.Frame)
	{
		frame.Frame->Upload(&frameData, sizeof(frameData));
	}
	if (frame.Objects && !m_Objects.empty())
	{
		frame.Objects->Upload(m_Objects.data(), m_Objects.size() * sizeof(ObjectData));
	}

	if (!m_Motions.empty())
	{
		const uint32 count = static_cast<uint32>(m_Motions.size());
		if (!frame.Motions || frame.MotionCapacity < count)
		{
			const uint32 capacity = std::max(64u, count + count / 2);
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(capacity) * sizeof(Motion);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Motions";
			frame.Motions = m_Device.CreateBuffer(desc);
			frame.MotionCapacity = frame.Motions ? capacity : 0;
		}
		if (frame.Motions) frame.Motions->Upload(m_Motions.data(), m_Motions.size() * sizeof(Motion));
	}

	// One buffer: depth-tested lines first, then the overlay lines (gizmos) drawn on top.
	const uint32 depthLineVertices = static_cast<uint32>(m_Lines.size());
	m_Lines.insert(m_Lines.end(), m_OverlayLines.begin(), m_OverlayLines.end());
	m_OverlayLines.clear();
	const uint32 lineVertices = static_cast<uint32>(m_Lines.size());
	const uint32 overlayLineVertices = lineVertices - depthLineVertices;
	if (lineVertices > 0)
	{
		if (!frame.Lines || frame.LineCapacity < lineVertices)
		{
			const uint32 capacity = std::max(4096u, lineVertices + lineVertices / 2);
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(capacity) * sizeof(LineVertex);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Lines";
			frame.Lines = m_Device.CreateBuffer(desc);
			frame.LineCapacity = frame.Lines ? capacity : 0;
		}
		if (frame.Lines)
		{
			frame.Lines->Upload(m_Lines.data(), m_Lines.size() * sizeof(LineVertex));
		}
	}
	m_Lines.clear();

	// ---- Particles: gathered from every emitter, sorted back to front ----
	m_Particles.clear();
	for (auto [handle, emitter, state] : scene.View<ParticleEmitterComponent, ParticleStateComponent>().each())
	{
		if (state.Particles.empty()) continue;
		const glm::mat4 world = emitter.WorldSpace ? glm::mat4(1.0f) : scene.GetWorldMatrix(scene.Wrap(handle));
		for (const Particle& particle : state.Particles)
		{
			ParticleData data;
			const glm::vec3 position = emitter.WorldSpace ? particle.Position : glm::vec3(world * glm::vec4(particle.Position, 1.0f));
			data.PositionSize = glm::vec4(position, Particles::SizeAt(emitter, particle));
			data.Color = Particles::ColorAt(emitter, particle);
			data.Params = glm::vec4(particle.Rotation, std::max(emitter.Intensity, 0.0f), emitter.Additive ? 1.0f : 0.0f, 0.0f);
			if (data.Color.a > 0.001f && data.PositionSize.w > 0.0f) m_Particles.push_back(data);
		}
	}
	std::sort(m_Particles.begin(), m_Particles.end(), [&](const ParticleData& a, const ParticleData& b)
	{
		const glm::vec3 da = glm::vec3(a.PositionSize) - cameraPosition, db = glm::vec3(b.PositionSize) - cameraPosition;
		return glm::dot(da, da) > glm::dot(db, db);
	});
	const uint32 particleCount = static_cast<uint32>(m_Particles.size());
	if (particleCount > 0)
	{
		if (!frame.Particles || frame.ParticleCapacity < particleCount)
		{
			const uint32 capacity = std::max(1024u, particleCount + particleCount / 2);
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(capacity) * sizeof(ParticleData);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Particles";
			frame.Particles = m_Device.CreateBuffer(desc);
			frame.ParticleCapacity = frame.Particles ? capacity : 0;
		}
		if (frame.Particles) frame.Particles->Upload(m_Particles.data(), m_Particles.size() * sizeof(ParticleData));
	}
	m_Stats.Particles = particleCount;

	// ---- Trails: each a ribbon facing the camera, widths and colours fading head to tail ----
	m_TrailVertices.clear();
	for (auto [handle, trail] : scene.View<TrailComponent>().each())
	{
		const size_t n = trail.Points.size();
		if (n < 2) continue;
		const float lifetime = std::max(trail.Lifetime, 0.01f);
		const float additive = trail.Additive ? 1.0f : 0.0f;
		auto colorAt = [&](float age)
		{
			const float t = std::clamp(age / lifetime, 0.0f, 1.0f);
			const glm::vec4 c = glm::mix(trail.ColorStart, trail.ColorEnd, t);
			return glm::vec4(glm::pow(glm::max(glm::vec3(c), glm::vec3(0.0f)), glm::vec3(2.2f)) * std::max(trail.Intensity, 0.0f), c.a);
		};
		auto sideAt = [&](size_t i)
		{
			const glm::vec3 tangent = trail.Points[std::min(i + 1, n - 1)].Position - trail.Points[i > 0 ? i - 1 : 0].Position;
			const glm::vec3 view = cameraPosition - trail.Points[i].Position;
			glm::vec3 side = glm::cross(tangent, view);
			const float length = glm::length(side);
			const float width = glm::mix(trail.WidthStart, trail.WidthEnd, std::clamp(trail.Points[i].Age / lifetime, 0.0f, 1.0f));
			return length > 1e-6f ? side / length * (width * 0.5f) : glm::vec3(0.0f);
		};
		glm::vec3 previousSide = sideAt(0);
		for (size_t i = 1; i < n; ++i)
		{
			const glm::vec3 side = sideAt(i);
			const glm::vec3 a = trail.Points[i - 1].Position, b = trail.Points[i].Position;
			const glm::vec4 ca = colorAt(trail.Points[i - 1].Age), cb = colorAt(trail.Points[i].Age);
			const TrailVertex quad[4] = {
				{ glm::vec4(a - previousSide, -1.0f), ca, glm::vec4(additive, 0, 0, 0) }, { glm::vec4(a + previousSide, 1.0f), ca, glm::vec4(additive, 0, 0, 0) },
				{ glm::vec4(b + side, 1.0f), cb, glm::vec4(additive, 0, 0, 0) }, { glm::vec4(b - side, -1.0f), cb, glm::vec4(additive, 0, 0, 0) } };
			for (int k : { 0, 1, 2, 0, 2, 3 }) m_TrailVertices.push_back(quad[k]);
			previousSide = side;
		}
	}
	// ---- World text: glyph quads laid out in each entity's plane (or facing the camera) ----
	m_TextVertices.clear();
	if (m_TextFont.Atlas != 0 && m_TextFont.GetGlyph)
	{
		for (auto [handle, text] : scene.View<TextRenderComponent>().each())
		{
			Entity entity = scene.Wrap(handle);
			if (text.Text.empty() || !scene.IsActive(entity)) continue;
			glm::mat4 world = scene.GetWorldMatrix(entity);
			if (text.FaceCamera)
			{
				// Upright, its +Z towards the camera, its scale kept.
				const glm::vec3 position(world[3]);
				const glm::vec3 scale(glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])), glm::length(glm::vec3(world[2])));
				glm::vec3 back = cameraPosition - position;
				back.y = 0.0f;
				if (glm::length(back) > 1e-5f)
				{
					back = glm::normalize(back);
					const glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), back));
					world = glm::mat4(glm::vec4(right * scale.x, 0.0f), glm::vec4(glm::vec3(0.0f, 1.0f, 0.0f) * scale.y, 0.0f), glm::vec4(back * scale.z, 0.0f), glm::vec4(position, 1.0f));
				}
			}
			const float scale = std::max(text.Size, 0.0f) / std::max(m_TextFont.LineHeight, 1.0f);   // atlas pixels -> metres
			const glm::vec4 color(glm::pow(glm::max(glm::vec3(text.Color), glm::vec3(0.0f)), glm::vec3(2.2f)) * std::max(text.Intensity, 0.0f), text.Color.a);

			// Lines and their widths (in font pixels), then each centred as asked; the block centred vertically.
			std::vector<std::pair<std::vector<uint32>, float>> lines(1);
			for (size_t i = 0; i < text.Text.size();)
			{
				const unsigned char c = static_cast<unsigned char>(text.Text[i]);
				uint32 codepoint = c;
				// UTF-8 (2 and 3 byte sequences cover Latin-1 and the symbols the atlas bakes).
				if (c >= 0xE0 && i + 2 < text.Text.size()) { codepoint = ((c & 0x0Fu) << 12) | ((text.Text[i + 1] & 0x3Fu) << 6) | (text.Text[i + 2] & 0x3Fu); i += 3; }
				else if (c >= 0xC0 && i + 1 < text.Text.size()) { codepoint = ((c & 0x1Fu) << 6) | (text.Text[i + 1] & 0x3Fu); i += 2; }
				else ++i;
				if (codepoint == '\n') { lines.emplace_back(); continue; }
				lines.back().first.push_back(codepoint);
			}
			for (auto& [codepoints, width] : lines)
			{
				uint32 previous = 0;
				for (uint32 codepoint : codepoints)
				{
					WorldTextFont::Glyph glyph;
					if (!m_TextFont.GetGlyph(codepoint, glyph)) continue;
					if (previous && m_TextFont.GetKerning) width += m_TextFont.GetKerning(previous, codepoint);
					width += glyph.Advance;
					previous = codepoint;
				}
			}
			const float blockHeight = m_TextFont.LineHeight * static_cast<float>(lines.size());
			float baseline = blockHeight * 0.5f - m_TextFont.Ascent;   // the first line's baseline (Y up), the block centred on the origin
			for (const auto& [codepoints, width] : lines)
			{
				float pen = text.Align == TextRenderComponent::Alignment::Left ? 0.0f : text.Align == TextRenderComponent::Alignment::Right ? -width : -width * 0.5f;
				uint32 previous = 0;
				for (uint32 codepoint : codepoints)
				{
					WorldTextFont::Glyph glyph;
					if (!m_TextFont.GetGlyph(codepoint, glyph)) continue;
					if (previous && m_TextFont.GetKerning) pen += m_TextFont.GetKerning(previous, codepoint);
					previous = codepoint;
					if (glyph.Visible)
					{
						const float x0 = (pen + glyph.OffsetX) * scale, x1 = (pen + glyph.OffsetX + glyph.Width) * scale;
						const float y0 = (baseline - glyph.OffsetY) * scale, y1 = (baseline - glyph.OffsetY - glyph.Height) * scale;
						auto corner = [&](float x, float y, float u, float v)
						{
							return TextVertex{ world * glm::vec4(x, y, 0.0f, 1.0f), glm::vec4(u, v, 0.0f, 0.0f), color };
						};
						const TextVertex quad[4] = { corner(x0, y0, glyph.U0, glyph.V0), corner(x1, y0, glyph.U1, glyph.V0), corner(x1, y1, glyph.U1, glyph.V1), corner(x0, y1, glyph.U0, glyph.V1) };
						for (int k : { 0, 1, 2, 0, 2, 3 }) m_TextVertices.push_back(quad[k]);
					}
					pen += glyph.Advance;
				}
				baseline -= m_TextFont.LineHeight;
			}
		}
	}
	const uint32 textVertices = static_cast<uint32>(m_TextVertices.size());
	m_Stats.TextGlyphs = textVertices / 6;
	if (textVertices > 0)
	{
		if (!frame.Texts || frame.TextCapacity < textVertices)
		{
			const uint32 capacity = std::max(6144u, textVertices + textVertices / 2);
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(capacity) * sizeof(TextVertex);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Text";
			frame.Texts = m_Device.CreateBuffer(desc);
			frame.TextCapacity = frame.Texts ? capacity : 0;
		}
		if (frame.Texts) frame.Texts->Upload(m_TextVertices.data(), m_TextVertices.size() * sizeof(TextVertex));
	}

	const uint32 trailVertices = static_cast<uint32>(m_TrailVertices.size());
	m_Stats.TrailSegments = trailVertices / 6;
	if (trailVertices > 0)
	{
		if (!frame.Trails || frame.TrailCapacity < trailVertices)
		{
			const uint32 capacity = std::max(6144u, trailVertices + trailVertices / 2);
			BufferDesc desc;
			desc.Size = static_cast<DeviceSize>(capacity) * sizeof(TrailVertex);
			desc.Usage = BufferUsage::Storage;
			desc.Memory = MemoryUsage::CPUToGPU;
			desc.DebugName = "Scene Trails";
			frame.Trails = m_Device.CreateBuffer(desc);
			frame.TrailCapacity = frame.Trails ? capacity : 0;
		}
		if (frame.Trails) frame.Trails->Upload(m_TrailVertices.data(), m_TrailVertices.size() * sizeof(TrailVertex));
	}

	// ---- Shadow pass: every caster into each cascade's quarter of the atlas ----
	if (drawShadows && frame.Frame && frame.Objects && !draws.empty())
	{
		TNGINE_GPU_SCOPE(cmd, "Shadows");
		RenderingInfo shadowPass;
		shadowPass.Colors.clear();
		shadowPass.Depth.Texture = m_ShadowMap.get();
		shadowPass.Depth.Store = StoreOp::Store;
		shadowPass.Depth.Clear.Depth = 1.0f;
		cmd.BeginRendering(shadowPass);
		const bool maskedShadows = m_ShadowMaskPipeline && m_ShadowMaskPipeline->IsValid();

		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		constants.ObjectBuffer = frame.Objects->GetBindlessIndex();
		const uint32 resolution = m_ShadowMap->GetWidth() / 2;
		for (uint32 cascade = 0; cascade < cascades.Count; ++cascade)
		{
			const uint32 x = (cascade & 1u) * resolution;
			const uint32 y = (cascade >> 1u) * resolution;
			cmd.SetViewport(Viewport{ float(x), float(y), float(resolution), float(resolution), 0.0f, 1.0f });
			cmd.SetScissor(ScissorRect{ int32(x), int32(y), resolution, resolution });
			constants.Cascade = cascade;

			const Mesh* boundMesh = nullptr;
			int bound = -1;   // 0 solid, 1 cut-out
			// Only what this cascade's box can see from the side (anything before its near plane still casts).
			const Frustum cascadeFrustum = Frustum::FromMatrix(cascades.ViewProjection[cascade], true);
			uint32 drawn = 0;
			forEachBatch(draws, true, [&](const Draw& d) { return cascadeFrustum.IntersectsSphere(d.Center, d.Radius); }, [&](const Draw& draw, uint32 instances)
			{
				drawn += instances;
				const int kind = draw.Mask && maskedShadows ? 1 : 0;
				if (kind != bound)
				{
					cmd.BindPipeline(kind ? m_ShadowMaskPipeline->Get() : m_ShadowPipeline->Get());
					bound = kind;
				}
				if (draw.MeshAsset != boundMesh)
				{
					cmd.BindVertexBuffer(draw.MeshAsset->GetVertexBuffer());
					cmd.BindIndexBuffer(draw.MeshAsset->GetIndexBuffer(), IndexType::UInt32);
					boundMesh = draw.MeshAsset;
				}
				constants.ObjectIndex = draw.Object;
				cmd.PushConstants(constants);
				cmd.DrawIndexed(draw.MeshAsset->GetIndexCount(), instances);
				++m_Stats.ShadowDrawCalls;
			});
			m_Stats.ShadowCulled += static_cast<uint32>(draws.size()) - drawn;

			for (const FoliageDraw& foliage : m_Foliage)
			{
				const FoliageComponent::Type& type = *foliage.Type;
				if (!type.CastShadows) continue;
				const bool cut = type.Texture && maskedShadows;
				cmd.BindPipeline(cut ? m_ShadowMaskPipeline->Get() : m_ShadowPipeline->Get());
				cmd.BindVertexBuffer(type.MeshAsset->GetVertexBuffer());
				cmd.BindIndexBuffer(type.MeshAsset->GetIndexBuffer(), IndexType::UInt32);
				constants.ObjectBuffer = type.Instances->GetBindlessIndex();
				for (const FoliageComponent::Type::Tile& tile : type.Tiles)
				{
					const glm::vec3 center(foliage.World * glm::vec4(tile.Center, 1.0f));
					if (glm::length(center - cameraPosition) > type.ViewDistance + tile.Radius || !cascadeFrustum.IntersectsSphere(center, tile.Radius)) continue;
					constants.ObjectIndex = tile.First;
					cmd.PushConstants(constants);
					cmd.DrawIndexed(type.MeshAsset->GetIndexCount(), tile.Count);
					++m_Stats.ShadowDrawCalls;
				}
				constants.ObjectBuffer = frame.Objects->GetBindlessIndex();
			}
		}
		cmd.EndRendering();
	}
	else if (m_ShadowMap && !drawShadows)
	{
		m_ShadowMap.reset();   // shadows turned off: free the atlas (released safely, deferred)
	}

	// ---- Spot / point light shadows: the casters each light can reach, into its tiles ----
	if (frameData.LocalShadows.x != 0u && frame.Frame && frame.Objects && !mapDraws.empty())
	{
		TNGINE_GPU_SCOPE(cmd, "Local shadows");
		RenderingInfo shadowPass;
		shadowPass.Colors.clear();
		shadowPass.Depth.Texture = m_LocalShadowMap.get();
		shadowPass.Depth.Store = StoreOp::Store;
		shadowPass.Depth.Clear.Depth = 1.0f;
		shadowPass.Depth.Load = newAtlas ? LoadOp::Clear : LoadOp::Load;   // the other maps stay as they are
		cmd.BeginRendering(shadowPass);
		const bool maskedShadows = m_ShadowMaskPipeline && m_ShadowMaskPipeline->IsValid();
		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		constants.ObjectBuffer = frame.Objects->GetBindlessIndex();
		const uint32 resolution = frameData.LocalShadows.w;
		for (const ShadowMapDraw& map : mapDraws)
		{
			const uint32 x = (map.Map % mapsPerRow) * resolution;
			const uint32 y = (map.Map / mapsPerRow) * resolution;
			cmd.SetViewport(Viewport{ float(x), float(y), float(resolution), float(resolution), 1.0f, 1.0f });
			cmd.SetScissor(ScissorRect{ int32(x), int32(y), resolution, resolution });
			cmd.BindPipeline(m_ShadowClearPipeline->Get());
			cmd.Draw(3);
			cmd.SetViewport(Viewport{ float(x), float(y), float(resolution), float(resolution), 0.0f, 1.0f });
			cmd.SetScissor(ScissorRect{ int32(x), int32(y), resolution, resolution });
			constants.Cascade = 4u + map.Map;
			const Frustum frustum = Frustum::FromMatrix(tiles[map.Map].ViewProjection);
			const Mesh* boundMesh = nullptr;
			int bound = -1;
			uint32 drawn = 0;
			// Only the casters within the light's range and this map's view.
			forEachBatch(draws, true, [&](const Draw& d) { return glm::length(d.Center - map.Position) < map.Range + d.Radius && frustum.IntersectsSphere(d.Center, d.Radius); }, [&](const Draw& draw, uint32 instances)
			{
				drawn += instances;
				const int kind = draw.Mask && maskedShadows ? 1 : 0;
				if (kind != bound)
				{
					cmd.BindPipeline(kind ? m_ShadowMaskPipeline->Get() : m_ShadowPipeline->Get());
					bound = kind;
				}
				if (draw.MeshAsset != boundMesh)
				{
					cmd.BindVertexBuffer(draw.MeshAsset->GetVertexBuffer());
					cmd.BindIndexBuffer(draw.MeshAsset->GetIndexBuffer(), IndexType::UInt32);
					boundMesh = draw.MeshAsset;
				}
				constants.ObjectIndex = draw.Object;
				cmd.PushConstants(constants);
				cmd.DrawIndexed(draw.MeshAsset->GetIndexCount(), instances);
				++m_Stats.ShadowDrawCalls;
			});
			m_Stats.ShadowCulled += static_cast<uint32>(draws.size()) - drawn;
		}
		cmd.EndRendering();
	}

	// ---- Scene, lit in HDR ----
	EnsureHdr(size);
	const SceneEnvironment& environment = scene.GetEnvironment();
	if (m_LastColor && m_LastColor == m_HdrColor)
	{
		// (without the temporal anti-aliasing, which has a picture of its own)
		std::swap(m_HdrColor, m_SpareColor);
		if (!m_HdrColor || m_HdrColor->GetWidth() != size.Width || m_HdrColor->GetHeight() != size.Height)
		{
			m_HdrColor = m_Device.CreateTexture(m_SpareColor->GetDesc());
		}
	}

	RenderingInfo rendering;
	rendering.Colors[0].Texture = m_HdrColor.get();
	rendering.Colors[0].Clear = { settings.ClearColor.r, settings.ClearColor.g, settings.ClearColor.b, settings.ClearColor.a };
	if (!pictured) rendering.Colors[0].Clear = { 0.012f, 0.014f, 0.02f, 1.0f };   // (the views of data: on black)
	if (overdraw || viewMode == SceneViewMode::LightComplexity) rendering.Colors[0].Clear = { 0.0f, 0.0f, 0.0f, 1.0f };
	rendering.Depth.Texture = m_Depth.get();
	rendering.Depth.Store = StoreOp::Store;   // reused by the debug lines after tone mapping
	rendering.Depth.Clear.Depth = 1.0f;

	cmd.BeginDebugLabel("Scene");   // opaque, see-through, text, trails, particles
	cmd.BeginRendering(rendering);

	if (pictured && environment.Sky && m_SkyPipeline && m_SkyPipeline->IsValid() && frame.Frame)
	{
		cmd.BindPipeline(m_SkyPipeline->Get());
		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		cmd.PushConstants(constants);
		cmd.Draw(3);
		++m_Stats.DrawCalls;
	}

	if (m_Pipeline && m_Pipeline->IsValid() && frame.Frame && frame.Objects)
	{
		cmd.BindPipeline(m_Pipeline->Get());

		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		constants.ObjectBuffer = frame.Objects->GetBindlessIndex();

		const Mesh* boundMesh = nullptr;
		int bound = 0;   // m_Pipeline
		auto drawAll = [&](const std::vector<Draw>& list, ReloadablePipeline* culled, ReloadablePipeline* twoSided)
		{
			forEachBatch(list, false, [](const Draw& d) { return d.InView; }, [&](const Draw& draw, uint32 instances)
			{
				ReloadablePipeline* wanted = draw.Pass == 1u && twoSided && twoSided->IsValid() ? twoSided : culled;
				if (wireframe) wanted = m_WireframePipeline.get();
				else if (overdraw) wanted = m_OverdrawPipeline.get();
				const int id = wanted == m_Pipeline.get() ? 0 : wanted == m_PipelineTwoSided.get() ? 1 : wanted == m_BlendPipeline.get() ? 2 :
					wanted == m_BlendPipelineTwoSided.get() ? 3 : wanted == m_WireframePipeline.get() ? 4 : 5;
				if (id != bound)
				{
					cmd.BindPipeline(wanted->Get());
					bound = id;
				}
				if (draw.MeshAsset != boundMesh)
				{
					cmd.BindVertexBuffer(draw.MeshAsset->GetVertexBuffer());
					cmd.BindIndexBuffer(draw.MeshAsset->GetIndexBuffer(), IndexType::UInt32);
					boundMesh = draw.MeshAsset;
				}

				constants.ObjectIndex = draw.Object;
				cmd.PushConstants(constants);
				cmd.DrawIndexed(draw.MeshAsset->GetIndexCount(), instances);
				++m_Stats.DrawCalls;
				m_Stats.Instanced += instances - 1;
			});
		};
		drawAll(draws, m_Pipeline.get(), m_PipelineTwoSided.get());
		// Plants: the tiles in view and close enough, each one instanced draw from its type's own buffer.
		if (!m_Foliage.empty() && m_PipelineTwoSided && m_PipelineTwoSided->IsValid())
		{
			cmd.BindPipeline(wireframe ? m_WireframePipeline->Get() : overdraw ? m_OverdrawPipeline->Get() : m_PipelineTwoSided->Get());
			bound = wireframe ? 4 : overdraw ? 5 : 1;
			for (const FoliageDraw& foliage : m_Foliage)
			{
				const FoliageComponent::Type& type = *foliage.Type;
				cmd.BindVertexBuffer(type.MeshAsset->GetVertexBuffer());
				cmd.BindIndexBuffer(type.MeshAsset->GetIndexBuffer(), IndexType::UInt32);
				boundMesh = type.MeshAsset.get();
				constants.ObjectBuffer = type.Instances->GetBindlessIndex();
				for (const FoliageComponent::Type::Tile& tile : type.Tiles)
				{
					const glm::vec3 center(foliage.World * glm::vec4(tile.Center, 1.0f));
					if (glm::length(center - cameraPosition) > type.ViewDistance + tile.Radius || !cameraFrustum.IntersectsSphere(center, tile.Radius)) continue;
					constants.ObjectIndex = tile.First;
					cmd.PushConstants(constants);
					cmd.DrawIndexed(type.MeshAsset->GetIndexCount(), tile.Count);
					++m_Stats.DrawCalls;
					m_Stats.Foliage += tile.Count;
				}
			}
			constants.ObjectBuffer = frame.Objects->GetBindlessIndex();
		}
		// Water, over the solid scene and under what is see-through. It reads the depth: a pass of its own.
		if (pictured && !m_Water.empty() && frame.Water && m_WaterPipeline && m_WaterPipeline->IsValid())
		{
			cmd.EndRendering();
			RenderingInfo waterPass;
			waterPass.Colors[0].Texture = m_HdrColor.get();
			waterPass.Colors[0].Load = LoadOp::Load;
			cmd.BeginDebugLabel("Water");
			cmd.BeginRendering(waterPass);
			cmd.BindPipeline(m_WaterPipeline->Get());
			PushConstants water{};
			water.FrameBuffer = frame.Frame->GetBindlessIndex();
			water.ObjectBuffer = frame.Water->GetBindlessIndex();
			for (size_t i = 0; i < m_Water.size(); ++i)
			{
				water.ObjectIndex = static_cast<uint32>(i);
				cmd.PushConstants(water);
				cmd.Draw(m_Water[i].Scene.z * m_Water[i].Scene.w * 6u);
				++m_Stats.DrawCalls;
			}
			cmd.EndRendering();
			cmd.EndDebugLabel();
			rendering.Colors[0].Load = LoadOp::Load;
			rendering.Depth.Load = LoadOp::Load;
			cmd.BeginRendering(rendering);
			bound = -1;   // nothing is bound in the new pass
			boundMesh = nullptr;
		}
		// See-through surfaces over the solid ones (and the sky), far to near.
		if (!blended.empty() && m_BlendPipeline && m_BlendPipeline->IsValid())
		{
			drawAll(blended, m_BlendPipeline.get(), m_BlendPipelineTwoSided.get());
		}
	}
	if (pictured && textVertices > 0 && frame.Texts && frame.Frame && m_TextPipeline && m_TextPipeline->IsValid() && m_PostSampler)
	{
		cmd.BindPipeline(m_TextPipeline->Get());
		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		constants.ObjectBuffer = frame.Texts->GetBindlessIndex();   // text.vert reads its vertices here
		constants.ObjectIndex = m_TextFont.Atlas;                     // text.frag samples the font atlas
		constants.Cascade = m_PostSampler->GetBindlessIndex();        // with a linear, clamped sampler
		cmd.PushConstants(constants);
		cmd.Draw(textVertices);
		++m_Stats.DrawCalls;
	}
	if (pictured && trailVertices > 0 && frame.Trails && frame.Frame && m_TrailPipeline && m_TrailPipeline->IsValid())
	{
		cmd.BindPipeline(m_TrailPipeline->Get());
		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		constants.ObjectBuffer = frame.Trails->GetBindlessIndex();   // trail.vert reads its vertices here
		cmd.PushConstants(constants);
		cmd.Draw(trailVertices);
		++m_Stats.DrawCalls;
	}
	if (pictured && particleCount > 0 && frame.Particles && frame.Frame && m_ParticlePipeline && m_ParticlePipeline->IsValid())
	{
		cmd.BindPipeline(m_ParticlePipeline->Get());
		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		constants.ObjectBuffer = frame.Particles->GetBindlessIndex();   // particles.vert reads them here
		cmd.PushConstants(constants);
		cmd.Draw(particleCount * 6);
		++m_Stats.DrawCalls;
	}
	cmd.EndRendering();
	cmd.EndDebugLabel();

	// ---- Ambient occlusion: from the depth, at half resolution, then blurred ----
	const bool occlusion = ((pictured && settings.AmbientOcclusion) || viewMode == SceneViewMode::AmbientOcclusion) && environment.AmbientOcclusion && environment.OcclusionIntensity > 0.0f && m_Occlusion && m_OcclusionBlurred &&
		m_PointSampler && frame.Frame && m_OcclusionPipeline && m_OcclusionPipeline->IsValid() && m_OcclusionBlurPipeline && m_OcclusionBlurPipeline->IsValid();
	if (occlusion)
	{
		TNGINE_GPU_SCOPE(cmd, "Ambient occlusion");
		AoConstants ao{};
		ao.FrameBuffer = frame.Frame->GetBindlessIndex();
		ao.Depth = m_Depth->GetBindlessIndex();
		ao.Sampler = m_PointSampler->GetBindlessIndex();
		ao.DepthTexel = { 1.0f / float(m_Depth->GetWidth()), 1.0f / float(m_Depth->GetHeight()) };
		ao.TargetTexel = { 1.0f / float(m_Occlusion->GetWidth()), 1.0f / float(m_Occlusion->GetHeight()) };
		ao.Radius = std::max(environment.OcclusionRadius, 0.01f);
		ao.Intensity = environment.OcclusionIntensity;

		RenderingInfo pass;
		pass.Colors[0].Texture = m_Occlusion.get();
		pass.Colors[0].Load = LoadOp::DontCare;
		cmd.BeginRendering(pass);
		cmd.BindPipeline(m_OcclusionPipeline->Get());
		cmd.PushConstants(ao);
		cmd.Draw(3);
		cmd.EndRendering();

		pass.Colors[0].Texture = m_OcclusionBlurred.get();
		cmd.BeginRendering(pass);
		cmd.BindPipeline(m_OcclusionBlurPipeline->Get());
		ao.Source = m_Occlusion->GetBindlessIndex();
		cmd.PushConstants(ao);
		cmd.Draw(3);
		cmd.EndRendering();
		m_Stats.PostPasses += 2;
	}

	// ---- Temporal anti-aliasing: what moved, then this frame blended into the previous ones ----
	m_SceneColor = m_HdrColor.get();
	bool resolved = false;
	if (temporal && frame.Frame)
	{
		TNGINE_GPU_SCOPE(cmd, "Anti-aliasing");
		if (!m_History[0] || m_History[0]->GetWidth() != size.Width || m_History[0]->GetHeight() != size.Height)
		{
			TextureDesc desc;
			desc.Width = size.Width;
			desc.Height = size.Height;
			desc.Format = kHdrFormat;
			desc.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
			desc.DebugName = "Scene History A";
			m_History[0] = m_Device.CreateTexture(desc);
			desc.DebugName = "Scene History B";
			m_History[1] = m_Device.CreateTexture(desc);
			desc.Format = kVelocityFormat;
			desc.DebugName = "Scene Velocity";
			m_Velocity = m_Device.CreateTexture(desc);
			m_HistoryValid = false;
		}
		if (m_History[0] && m_History[1] && m_Velocity)
		{
			RenderingInfo motion;
			motion.Colors[0].Texture = m_Velocity.get();
			motion.Colors[0].Clear = { 10.0f, 10.0f, 0.0f, 0.0f };   // "not moving by itself" (taa.frag)
			motion.Depth.Texture = m_Depth.get();
			motion.Depth.Load = LoadOp::Load;
			motion.Depth.Store = StoreOp::Store;
			cmd.BeginRendering(motion);
			if (!moving.empty() && frame.Motions && frame.Objects)
			{
				cmd.BindPipeline(m_VelocityPipeline->Get());
				VelocityConstants constants{ frame.Frame->GetBindlessIndex(), frame.Objects->GetBindlessIndex(), 0u, frame.Motions->GetBindlessIndex(), 0u };
				const Mesh* boundMesh = nullptr;
				for (const Moving& object : moving)
				{
					if (object.MeshAsset != boundMesh)
					{
						cmd.BindVertexBuffer(object.MeshAsset->GetVertexBuffer());
						cmd.BindIndexBuffer(object.MeshAsset->GetIndexBuffer(), IndexType::UInt32);
						boundMesh = object.MeshAsset;
					}
					constants.ObjectIndex = object.Object;
					constants.MotionIndex = object.Motion;
					cmd.PushConstants(constants);
					cmd.DrawIndexed(object.MeshAsset->GetIndexCount(), 1);
					++m_Stats.DrawCalls;
				}
			}
			cmd.EndRendering();

			const uint32 previous = m_HistoryIndex;
			m_HistoryIndex ^= 1u;
			TaaConstants constants{};
			constants.FrameBuffer = frame.Frame->GetBindlessIndex();
			constants.Color = m_HdrColor->GetBindlessIndex();
			constants.Depth = m_Depth->GetBindlessIndex();
			constants.Velocity = m_Velocity->GetBindlessIndex();
			constants.History = m_HistoryValid ? m_History[previous]->GetBindlessIndex() : 0u;
			constants.Occlusion = occlusion ? m_OcclusionBlurred->GetBindlessIndex() : 0u;
			constants.PointSampler = m_PointSampler->GetBindlessIndex();
			constants.LinearSampler = m_PostSampler->GetBindlessIndex();
			constants.Texel = { 1.0f / static_cast<float>(size.Width), 1.0f / static_cast<float>(size.Height) };
			constants.Jitter = jitter;
			constants.Blend = 0.1f;
			RenderingInfo pass;
			pass.Colors[0].Texture = m_History[m_HistoryIndex].get();
			pass.Colors[0].Load = LoadOp::DontCare;
			cmd.BeginRendering(pass);
			cmd.BindPipeline(m_TaaPipeline->Get());
			cmd.PushConstants(constants);
			cmd.Draw(3);
			cmd.EndRendering();
			++m_Stats.PostPasses;
			m_SceneColor = m_History[m_HistoryIndex].get();
			m_HistoryValid = true;
			resolved = true;
		}
	}

	// ---- Bloom ----
	const bool bloom = pictured && settings.BloomLevels > 0 && environment.Bloom && environment.BloomIntensity > 0.0f && !m_BloomChain.empty() && m_PostSampler &&
		m_BloomDownPipeline && m_BloomDownPipeline->IsValid() && m_BloomUpPipeline && m_BloomUpPipeline->IsValid();
	if (bloom)
	{
		RenderBloom(cmd, environment, settings.BloomLevels);
	}

	const uint32 autoExposure = pictured ? UpdateExposure(cmd, environment) : 0u;
	if (environment.Lut != m_LutPath)
	{
		m_LutPath = environment.Lut;
		m_Lut = m_LutPath.empty() ? nullptr : ColorLut::Load(m_Device, m_LutPath);
	}

	cmd.BeginDebugLabel("Post process");   // tone mapping, FXAA, debug lines
	// ---- Tone mapping (+ FXAA) into the target, then the debug lines over it ----
	PostConstants tonemap{};
	tonemap.Source = m_SceneColor->GetBindlessIndex();
	tonemap.TexelSize = { 1.0f / static_cast<float>(size.Width), 1.0f / static_cast<float>(size.Height) };
	tonemap.Sharpen = resolved ? 0.35f : 0.0f;
	tonemap.Sampler = m_PostSampler ? m_PostSampler->GetBindlessIndex() : 0u;
	tonemap.Bloom = bloom ? m_BloomChain[0]->GetBindlessIndex() : 0u;
	tonemap.Mode = static_cast<uint32>(environment.Tonemapper);
	tonemap.Exposure = environment.Exposure;
	tonemap.BloomIntensity = environment.BloomIntensity;
	tonemap.Temperature = environment.Temperature;
	tonemap.Tint = environment.Tint;
	tonemap.Contrast = environment.Contrast;
	tonemap.Saturation = environment.Saturation;
	tonemap.Vignette = environment.Vignette;
	tonemap.AutoExposure = autoExposure;
	tonemap.Lut = m_Lut && environment.LutStrength > 0.0f ? m_Lut->GetBindlessIndex() : 0u;
	tonemap.LutStrength = std::min(environment.LutStrength, 1.0f);
	if (settings.CaptureHdr)
	{
		// The scene's light as it is (a probe's capture): exposure and the rest come when it is reflected.
		tonemap.Mode = 5u;
		tonemap.Exposure = 1.0f;
		tonemap.Bloom = 0u;
		tonemap.AutoExposure = 0u;
		tonemap.Lut = 0u;
		tonemap.Vignette = 0.0f;
	}
	if (!pictured)
	{
		// As the shaders wrote it: no exposure, curve, grading or table.
		tonemap.Mode = overdraw ? 3u : 4u;
		tonemap.Exposure = 1.0f;
		tonemap.Contrast = tonemap.Saturation = 1.0f;
		tonemap.Temperature = tonemap.Tint = tonemap.Vignette = 0.0f;
		tonemap.Lut = 0u;
		tonemap.AutoExposure = 0u;
	}
	tonemap.Occlusion = occlusion && !resolved ? m_OcclusionBlurred->GetBindlessIndex() : 0u;

	const bool fxaa = pictured && !settings.CaptureHdr && settings.AntiAliasing && !resolved && environment.Smoothing != AntiAliasing::None && m_LdrColor && m_PostSampler &&
		m_FxaaPipeline && m_FxaaPipeline->IsValid() && m_TonemapLdrPipeline && m_TonemapLdrPipeline->IsValid();
	if (fxaa)
	{
		RenderingInfo ldr;
		ldr.Colors[0].Texture = m_LdrColor.get();
		ldr.Colors[0].Load = LoadOp::DontCare;
		cmd.BeginRendering(ldr);
		cmd.BindPipeline(m_TonemapLdrPipeline->Get());
		cmd.PushConstants(tonemap);
		cmd.Draw(3);
		cmd.EndRendering();
		++m_Stats.PostPasses;
	}

	if (!scaled)
	{
		m_ScaledOutput.reset();
	}
	else if (!m_ScaledOutput || m_ScaledOutput->GetWidth() != size.Width || m_ScaledOutput->GetHeight() != size.Height)
	{
		TextureDesc desc;
		desc.Width = size.Width;
		desc.Height = size.Height;
		desc.Format = m_Device.GetSwapchainFormat();
		desc.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
		desc.DebugName = "Scene Scaled Output";
		m_ScaledOutput = m_Device.CreateTexture(desc);
	}

	RenderingInfo output;
	output.Colors[0].Texture = scaled ? m_ScaledOutput.get() : target;
	output.Colors[0].Load = LoadOp::DontCare;   // every pixel is written
	output.Depth.Texture = m_Depth.get();
	output.Depth.Load = LoadOp::Load;
	cmd.BeginRendering(output);

	if (fxaa)
	{
		cmd.BindPipeline(m_FxaaPipeline->Get());
		PostConstants constants{};
		constants.Source = m_LdrColor->GetBindlessIndex();
		constants.Sampler = m_PostSampler->GetBindlessIndex();
		constants.TexelSize = { 1.0f / float(m_LdrColor->GetWidth()), 1.0f / float(m_LdrColor->GetHeight()) };
		cmd.PushConstants(constants);
		cmd.Draw(3);
		++m_Stats.PostPasses;
	}
	else if (settings.CaptureHdr && m_TonemapHdrPipeline && m_TonemapHdrPipeline->IsValid() && m_PostSampler)
	{
		cmd.BindPipeline(m_TonemapHdrPipeline->Get());
		cmd.PushConstants(tonemap);
		cmd.Draw(3);
		++m_Stats.PostPasses;
	}
	else if (m_TonemapPipeline && m_TonemapPipeline->IsValid() && m_PostSampler)
	{
		cmd.BindPipeline(m_TonemapPipeline->Get());
		cmd.PushConstants(tonemap);
		cmd.Draw(3);
		++m_Stats.PostPasses;
	}

	if (lineVertices > 0 && m_LinePipeline && m_LinePipeline->IsValid() && frame.Frame && frame.Lines)
	{
		cmd.BindPipeline(m_LinePipeline->Get());

		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		constants.ObjectBuffer = frame.Lines->GetBindlessIndex();   // lines.vert reads its vertices here
		cmd.PushConstants(constants);
		if (depthLineVertices > 0)
		{
			cmd.Draw(depthLineVertices);
			++m_Stats.DrawCalls;
		}

		if (overlayLineVertices > 0 && m_OverlayLinePipeline && m_OverlayLinePipeline->IsValid())
		{
			cmd.BindPipeline(m_OverlayLinePipeline->Get());
			cmd.PushConstants(constants);
			cmd.Draw(overlayLineVertices, 1, depthLineVertices);   // gl_VertexIndex includes the first vertex
			++m_Stats.DrawCalls;
		}
	}

	cmd.EndRendering();
	if (scaled && m_ScaledOutput)
	{
		// Enlarged onto the target (the interface is drawn after, at full size).
		RenderingInfo upscale;
		upscale.Colors[0].Texture = target;
		upscale.Colors[0].Load = LoadOp::DontCare;
		cmd.BeginRendering(upscale);
		cmd.BindPipeline(m_UpscalePipeline->Get());
		PostConstants constants{};
		constants.Source = m_ScaledOutput->GetBindlessIndex();
		constants.Sampler = m_PostSampler->GetBindlessIndex();
		constants.TexelSize = { 1.0f / static_cast<float>(size.Width), 1.0f / static_cast<float>(size.Height) };
		constants.Sharpen = 0.25f;
		cmd.PushConstants(constants);
		cmd.Draw(3);
		cmd.EndRendering();
		++m_Stats.PostPasses;
	}
	cmd.EndDebugLabel();
	if (reflecting)
	{
		m_LastColor = resolved ? m_History[m_HistoryIndex] : m_HdrColor;
		m_LastDepth = m_Depth;
	}
	m_Stats.Entities = static_cast<uint32>(scene.GetEntityCount());
}

// ------------------------------------------------------------------------------------------------
// Reflection probes
// ------------------------------------------------------------------------------------------------

void SceneRenderer::CaptureProbe(Scene& scene, RHICommandList& cmd, const glm::vec3& position, uint32 size)
{
	size = std::clamp(size, 16u, 1024u);
	for (int face = 0; face < 6; ++face)
	{
		Ref<RHITexture>& target = m_ProbeFaces[face];
		if (!target || target->GetWidth() != size)
		{
			TextureDesc desc;
			desc.Width = desc.Height = size;
			desc.Format = kHdrFormat;
			desc.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled | TextureUsage::TransferSrc;
			desc.DebugName = "Probe Face " + std::to_string(face);
			target = m_Device.CreateTexture(desc);
			if (!target) return;
		}
		glm::vec3 forward, up;
		ReflectionProbes::FaceAxes(face, forward, up);
		SceneRenderSettings settings;
		settings.OverrideCamera = true;
		settings.CameraPosition = position;
		settings.View = glm::lookAt(position, position + forward, up);
		settings.Projection = glm::perspective(glm::radians(90.0f), 1.0f, 0.05f, 1000.0f);
		settings.SingleFrame = true;
		settings.CaptureHdr = true;
		settings.AntiAliasing = false;
		settings.ClearColor = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
		Render(scene, cmd, target.get(), { size, size }, settings);
	}
}

bool SceneRenderer::ReadProbe(FloatImage& panorama, uint32 width)
{
	FloatImage faces[6];
	for (int face = 0; face < 6; ++face)
	{
		std::vector<uint8> bytes;
		if (!m_ProbeFaces[face] || !m_Device.ReadTexture(m_ProbeFaces[face].get(), bytes)) return false;
		FloatImage& image = faces[face];
		image.Width = m_ProbeFaces[face]->GetWidth();
		image.Height = m_ProbeFaces[face]->GetHeight();
		image.Pixels.resize(size_t(image.Width) * image.Height * 4);
		const auto* halves = reinterpret_cast<const uint16*>(bytes.data());
		for (size_t i = 0; i < image.Pixels.size() && i < bytes.size() / 2; ++i) image.Pixels[i] = glm::unpackHalf1x16(halves[i]);
	}
	panorama = ReflectionProbes::Panorama(faces, width);
	return panorama.IsValid();
}

// ------------------------------------------------------------------------------------------------
// Debug lines
// ------------------------------------------------------------------------------------------------

void SceneRenderer::DrawLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color)
{
	auto& lines = m_Overlay ? m_OverlayLines : m_Lines;
	lines.push_back({ glm::vec4(a, 1.0f), color });
	lines.push_back({ glm::vec4(b, 1.0f), color });
}

void SceneRenderer::DrawBox(const glm::mat4& transform, const glm::vec3& boxMin, const glm::vec3& boxMax, const glm::vec4& color)
{
	glm::vec3 corners[8];
	for (int i = 0; i < 8; ++i)
	{
		const glm::vec3 local((i & 1) ? boxMax.x : boxMin.x, (i & 2) ? boxMax.y : boxMin.y, (i & 4) ? boxMax.z : boxMin.z);
		corners[i] = glm::vec3(transform * glm::vec4(local, 1.0f));
	}

	// The 12 edges: corner pairs differing by exactly one axis bit.
	for (int i = 0; i < 8; ++i)
	{
		for (int bit = 1; bit < 8; bit <<= 1)
		{
			if (!(i & bit))
			{
				DrawLine(corners[i], corners[i | bit], color);
			}
		}
	}
}

void SceneRenderer::DrawGrid(const glm::vec3& center, float halfSize, float step, const glm::vec4& color)
{
	if (step <= 0.0f || halfSize <= 0.0f)
	{
		return;
	}

	// Snap to the step so the grid doesn't swim when the centre moves.
	const float cx = std::round(center.x / step) * step;
	const float cz = std::round(center.z / step) * step;
	const int count = static_cast<int>(halfSize / step);

	for (int i = -count; i <= count; ++i)
	{
		const float offset = static_cast<float>(i) * step;
		const float fade = 1.0f - std::abs(static_cast<float>(i)) / static_cast<float>(count + 1);
		glm::vec4 c = color;
		c.a *= fade * fade;
		if (i + static_cast<int>(std::round(cx / step)) == 0) c = glm::vec4(0.35f, 0.45f, 1.0f, color.a * 1.5f);   // world Z axis
		DrawLine({ cx + offset, center.y, cz - halfSize }, { cx + offset, center.y, cz + halfSize }, c);

		c = color;
		c.a *= fade * fade;
		if (i + static_cast<int>(std::round(cz / step)) == 0) c = glm::vec4(1.0f, 0.35f, 0.35f, color.a * 1.5f);    // world X axis
		DrawLine({ cx - halfSize, center.y, cz + offset }, { cx + halfSize, center.y, cz + offset }, c);
	}
}

void SceneRenderer::DrawMeshOutline(const glm::mat4& transform, const Mesh& mesh, const glm::vec4& color)
{
	const std::vector<glm::vec3>& outline = mesh.GetOutline();
	auto& lines = m_Overlay ? m_OverlayLines : m_Lines;
	lines.reserve(lines.size() + outline.size());
	for (const glm::vec3& point : outline)
	{
		lines.push_back({ transform * glm::vec4(point, 1.0f), color });
	}
}

void SceneRenderer::DrawCircle(const glm::vec3& center, const glm::vec3& axisU, const glm::vec3& axisV, float radius, const glm::vec4& color, int segments)
{
	glm::vec3 previous = center + axisU * radius;
	for (int i = 1; i <= segments; ++i)
	{
		const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(segments);
		const glm::vec3 point = center + (axisU * std::cos(angle) + axisV * std::sin(angle)) * radius;
		DrawLine(previous, point, color);
		previous = point;
	}
}

void SceneRenderer::DrawCameraFrustum(const glm::mat4& transform, float fovY, float aspect, float nearPlane, float length, const glm::vec4& color)
{
	// Camera space: -Z forward, +Y up. Scale is ignored (cameras have none that matters).
	const glm::vec3 origin(transform[3]);
	const glm::vec3 right = glm::normalize(glm::vec3(transform[0]));
	const glm::vec3 up = glm::normalize(glm::vec3(transform[1]));
	const glm::vec3 forward = -glm::normalize(glm::vec3(transform[2]));

	auto rectangle = [&](float distance, glm::vec3 out[4])
	{
		const float h = std::tan(fovY * 0.5f) * distance;
		const float w = h * aspect;
		const glm::vec3 c = origin + forward * distance;
		out[0] = c - right * w - up * h;
		out[1] = c + right * w - up * h;
		out[2] = c + right * w + up * h;
		out[3] = c - right * w + up * h;
	};

	glm::vec3 nearRect[4], farRect[4];
	rectangle(nearPlane, nearRect);
	rectangle(length, farRect);

	for (int i = 0; i < 4; ++i)
	{
		DrawLine(nearRect[i], nearRect[(i + 1) % 4], color);
		DrawLine(farRect[i], farRect[(i + 1) % 4], color);
		DrawLine(origin, farRect[i], color);
	}

	// "Up" marker above the far rectangle: tells which way the picture is oriented.
	const glm::vec3 top = (farRect[2] + farRect[3]) * 0.5f;
	const float size = glm::length(farRect[2] - farRect[3]) * 0.15f;
	DrawLine(farRect[3] + (top - farRect[3]) * 0.7f, top + up * size, color);
	DrawLine(top + up * size, farRect[2] + (top - farRect[2]) * 0.7f, color);
}

void SceneRenderer::DrawDirectionalLight(const glm::mat4& transform, const glm::vec4& color)
{
	const glm::vec3 origin(transform[3]);
	const glm::vec3 right = glm::normalize(glm::vec3(transform[0]));
	const glm::vec3 up = glm::normalize(glm::vec3(transform[1]));
	const glm::vec3 direction = -glm::normalize(glm::vec3(transform[2]));   // the light travels along -Z

	constexpr float radius = 0.35f;
	DrawCircle(origin, right, up, radius, color, 24);

	// Parallel rays: a directional light has no position, only a direction.
	for (int i = 0; i < 8; ++i)
	{
		const float angle = 6.2831853f * static_cast<float>(i) / 8.0f;
		const glm::vec3 start = origin + (right * std::cos(angle) + up * std::sin(angle)) * radius;
		DrawLine(start, start + direction * 1.2f, color);
	}
	DrawLine(origin, origin + direction * 2.0f, color);
}

void SceneRenderer::DrawPointLight(const glm::vec3& position, float range, const glm::vec4& color)
{
	// Bulb: three small great circles. Range: a circle on the ground plane through the light.
	constexpr float bulb = 0.15f;
	DrawCircle(position, { 1, 0, 0 }, { 0, 1, 0 }, bulb, color, 16);
	DrawCircle(position, { 1, 0, 0 }, { 0, 0, 1 }, bulb, color, 16);
	DrawCircle(position, { 0, 1, 0 }, { 0, 0, 1 }, bulb, color, 16);
	glm::vec4 faint = color;
	faint.a *= 0.4f;
	DrawCircle(position, { 1, 0, 0 }, { 0, 0, 1 }, range, faint, 48);
}

void SceneRenderer::DrawSpotLight(const glm::mat4& transform, float range, float outerAngle, const glm::vec4& color)
{
	const glm::vec3 origin(transform[3]);
	const glm::vec3 right = glm::normalize(glm::vec3(transform[0]));
	const glm::vec3 up = glm::normalize(glm::vec3(transform[1]));
	const glm::vec3 direction = -glm::normalize(glm::vec3(transform[2]));

	// The cone is drawn shorter than the range: the range itself would fill the view.
	const float length = std::min(range, 2.5f);
	const float radius = length * std::tan(std::clamp(outerAngle, 0.01f, glm::radians(89.0f)));
	const glm::vec3 end = origin + direction * length;
	DrawCircle(end, right, up, radius, color, 24);
	for (int i = 0; i < 4; ++i)
	{
		const float angle = 1.5707963f * static_cast<float>(i);
		DrawLine(origin, end + (right * std::cos(angle) + up * std::sin(angle)) * radius, color);
	}
	DrawCircle(origin, right, up, 0.12f, color, 12);
}

void SceneRenderer::DrawEntityShape(Scene& scene, Entity entity, const glm::vec4& color, float aspect)
{
	if (!entity.IsValid())
	{
		return;
	}

	const glm::mat4 world = scene.GetWorldMatrix(entity);
	bool drawn = false;

	if (auto* renderer = entity.TryGetComponent<MeshRendererComponent>(); renderer && renderer->MeshAsset)
	{
		// Inflated a hair around the mesh centre so the lines never sink into the faces.
		const Mesh& mesh = *renderer->MeshAsset;
		const glm::vec3 center = (mesh.GetBoundsMin() + mesh.GetBoundsMax()) * 0.5f;
		const glm::mat4 inflate = glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), glm::vec3(1.004f)) * glm::translate(glm::mat4(1.0f), -center);
		DrawMeshOutline(world * inflate, mesh, color);
		drawn = true;
	}
	if (auto* camera = entity.TryGetComponent<CameraComponent>())
	{
		DrawCameraFrustum(world, camera->FovY, aspect, camera->Near, std::min(camera->Far, 2.5f), color);
		drawn = true;
	}
	if (entity.HasComponent<DirectionalLightComponent>())
	{
		DrawDirectionalLight(world, color);
		drawn = true;
	}
	if (auto* probe = entity.TryGetComponent<ReflectionProbeComponent>())
	{
		// Its box (upright), and a small ball where it looks from.
		const glm::vec3 scale(glm::length(glm::vec3(world[0])), glm::length(glm::vec3(world[1])), glm::length(glm::vec3(world[2])));
		const glm::vec3 half = glm::abs(probe->Size) * scale * 0.5f;
		glm::mat4 box(1.0f);
		box[3] = glm::vec4(glm::vec3(world[3]), 1.0f);
		DrawBox(box, -half, half, color);
		for (int axis = 0; axis < 3; ++axis) DrawCircle(glm::vec3(world[3]), glm::vec3(axis == 0, axis == 1, axis == 2), glm::vec3(axis == 1, axis == 2, axis == 0), 0.25f, color, 16);
		drawn = true;
	}
	if (auto* point = entity.TryGetComponent<PointLightComponent>())
	{
		DrawPointLight(glm::vec3(world[3]), point->Range, color);
		drawn = true;
	}
	if (auto* spot = entity.TryGetComponent<SpotLightComponent>())
	{
		DrawSpotLight(world, spot->Range, spot->OuterAngle, color);
		drawn = true;
	}

	if (!drawn)
	{
		// Empty entity: a small 3-axis cross at its origin.
		const glm::vec3 origin(world[3]);
		constexpr float s = 0.25f;
		DrawLine(origin - glm::vec3(s, 0, 0), origin + glm::vec3(s, 0, 0), color);
		DrawLine(origin - glm::vec3(0, s, 0), origin + glm::vec3(0, s, 0), color);
		DrawLine(origin - glm::vec3(0, 0, s), origin + glm::vec3(0, 0, s), color);
	}
}
