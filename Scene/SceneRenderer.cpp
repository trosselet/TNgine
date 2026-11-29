#include "SceneRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <glm/gtc/matrix_transform.hpp>

using namespace TNgine;

namespace
{
	constexpr RHIFormat kDepthFormat = RHIFormat::D32_FLOAT;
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
	desc.ColorFormats = { RHIFormat::Swapchain };
	desc.DepthFormat = kDepthFormat;
	desc.PushConstantSize = sizeof(PushConstants);

	m_Pipeline = shaders.CreatePipeline(desc, "Shaders://Engine/mesh.vert", "Shaders://Engine/mesh.frag");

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

	m_Frames.resize(std::max(1u, device.GetFramesInFlight()));
	for (FrameResources& frame : m_Frames)
	{
		BufferDesc frameDesc;
		frameDesc.Size = sizeof(FrameData);
		frameDesc.Usage = BufferUsage::Storage;
		frameDesc.Memory = MemoryUsage::CPUToGPU;
		frameDesc.DebugName = "Scene FrameData";
		frame.Frame = device.CreateBuffer(frameDesc);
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
	desc.Usage = TextureUsage::DepthStencil;
	desc.DebugName = "Scene Depth";
	m_Depth = m_Device.CreateTexture(desc);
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

void SceneRenderer::Render(Scene& scene, RHICommandList& cmd, RHITexture* target, Extent2D size, const SceneRenderSettings& settings)
{
	m_Stats = {};

	if (size.Width == 0 || size.Height == 0)
	{
		m_Lines.clear();
		return;
	}

	EnsureDepth(size);

	// ---- Camera ----
	glm::mat4 view(1.0f);
	glm::mat4 projection(1.0f);
	glm::vec3 cameraPosition(0.0f, 0.0f, 0.0f);
	const float aspect = static_cast<float>(size.Width) / static_cast<float>(size.Height);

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
	frameData.ViewProjection = projection * view;
	frameData.CameraPosition = glm::vec4(cameraPosition, 1.0f);
	frameData.LightDirection = glm::vec4(glm::normalize(glm::vec3(-0.4f, -1.0f, -0.3f)), 1.0f);
	frameData.LightColor = glm::vec4(1.0f, 1.0f, 1.0f, 0.2f);

	for (auto [handle, light] : scene.View<DirectionalLightComponent>().each())
	{
		const glm::mat4 world = scene.GetWorldMatrix(scene.Wrap(handle));
		const glm::vec3 direction = glm::normalize(glm::vec3(world * glm::vec4(0.0f, 0.0f, -1.0f, 0.0f)));
		frameData.LightDirection = glm::vec4(direction, light.Intensity);
		frameData.LightColor = glm::vec4(light.Color, light.Ambient);
		break;
	}

	// ---- Objects ----
	m_Objects.clear();
	struct Draw { Mesh* MeshAsset; uint32 Object; };
	std::vector<Draw> draws;

	const uint32 defaultSampler = m_Sampler ? m_Sampler->GetBindlessIndex() : 0;

	for (auto [handle, transform, renderer] : scene.View<TransformComponent, MeshRendererComponent>().each())
	{
		if (!renderer.MeshAsset || !renderer.MeshAsset->IsValid())
		{
			continue;
		}

		ObjectData object{};
		object.Model = scene.GetWorldMatrix(scene.Wrap(handle));
		object.Normal = glm::transpose(glm::inverse(object.Model));
		object.Color = renderer.Color;
		object.Material = glm::uvec4(renderer.Texture ? renderer.Texture->GetBindlessIndex() : 0u, defaultSampler, 0u, 0u);

		draws.push_back({ renderer.MeshAsset.get(), static_cast<uint32>(m_Objects.size()) });
		m_Objects.push_back(object);
	}

	// Group by mesh: fewer vertex/index buffer binds.
	std::sort(draws.begin(), draws.end(), [](const Draw& a, const Draw& b) { return a.MeshAsset < b.MeshAsset; });

	FrameResources& frame = m_Frames[m_Device.GetFrameIndex() % m_Frames.size()];
	EnsureObjectCapacity(frame, static_cast<uint32>(m_Objects.size()));

	if (frame.Frame)
	{
		frame.Frame->Upload(&frameData, sizeof(frameData));
	}
	if (frame.Objects && !m_Objects.empty())
	{
		frame.Objects->Upload(m_Objects.data(), m_Objects.size() * sizeof(ObjectData));
	}

	const uint32 lineVertices = static_cast<uint32>(m_Lines.size());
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

	// ---- Draw ----
	RenderingInfo rendering;
	rendering.Colors[0].Texture = target;
	rendering.Colors[0].Clear = { settings.ClearColor.r, settings.ClearColor.g, settings.ClearColor.b, settings.ClearColor.a };
	rendering.Depth.Texture = m_Depth.get();
	rendering.Depth.Clear.Depth = 1.0f;

	TNGINE_GPU_SCOPE(cmd, "Scene");
	cmd.BeginRendering(rendering);

	if (m_Pipeline && m_Pipeline->IsValid() && frame.Frame && frame.Objects)
	{
		cmd.BindPipeline(m_Pipeline->Get());

		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		constants.ObjectBuffer = frame.Objects->GetBindlessIndex();

		const Mesh* boundMesh = nullptr;
		for (const Draw& draw : draws)
		{
			if (draw.MeshAsset != boundMesh)
			{
				cmd.BindVertexBuffer(draw.MeshAsset->GetVertexBuffer());
				cmd.BindIndexBuffer(draw.MeshAsset->GetIndexBuffer(), IndexType::UInt32);
				boundMesh = draw.MeshAsset;
			}

			constants.ObjectIndex = draw.Object;
			cmd.PushConstants(constants);
			cmd.DrawIndexed(draw.MeshAsset->GetIndexCount());
			++m_Stats.DrawCalls;
		}
	}

	if (lineVertices > 0 && m_LinePipeline && m_LinePipeline->IsValid() && frame.Frame && frame.Lines)
	{
		cmd.BindPipeline(m_LinePipeline->Get());

		PushConstants constants{};
		constants.FrameBuffer = frame.Frame->GetBindlessIndex();
		constants.ObjectBuffer = frame.Lines->GetBindlessIndex();   // lines.vert reads its vertices here
		cmd.PushConstants(constants);
		cmd.Draw(lineVertices);
		++m_Stats.DrawCalls;
	}

	cmd.EndRendering();
	m_Stats.Entities = static_cast<uint32>(scene.GetEntityCount());
}

// ------------------------------------------------------------------------------------------------
// Debug lines
// ------------------------------------------------------------------------------------------------

void SceneRenderer::DrawLine(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color)
{
	m_Lines.push_back({ glm::vec4(a, 1.0f), color });
	m_Lines.push_back({ glm::vec4(b, 1.0f), color });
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
