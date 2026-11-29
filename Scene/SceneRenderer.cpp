#include "SceneRenderer.h"

#include <algorithm>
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

	cmd.EndRendering();
	m_Stats.Entities = static_cast<uint32>(scene.GetEntityCount());
}
