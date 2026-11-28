// Sandbox: minimal game built on TNgine.
// Renders a spinning cube through the RHI (backend-agnostic code) and shows
// shader hot reload: edit Content/Assets/Shaders/cube.frag while it runs.

#include <Engine/TNgine.h>

using namespace TNgine;

namespace
{
	struct Vertex
	{
		float Position[3];
		float Color[3];
	};

	// Matches the push_constant block in cube.vert.
	struct CubePushConstants
	{
		float Time;
		float Aspect;
		float Padding[2];
	};

	const Vertex kCubeVertices[] = {
		{ { -0.5f, -0.5f, -0.5f }, { 0.10f, 0.10f, 0.10f } },
		{ {  0.5f, -0.5f, -0.5f }, { 1.00f, 0.20f, 0.20f } },
		{ {  0.5f,  0.5f, -0.5f }, { 1.00f, 1.00f, 0.20f } },
		{ { -0.5f,  0.5f, -0.5f }, { 0.20f, 1.00f, 0.20f } },
		{ { -0.5f, -0.5f,  0.5f }, { 0.20f, 0.20f, 1.00f } },
		{ {  0.5f, -0.5f,  0.5f }, { 1.00f, 0.20f, 1.00f } },
		{ {  0.5f,  0.5f,  0.5f }, { 1.00f, 1.00f, 1.00f } },
		{ { -0.5f,  0.5f,  0.5f }, { 0.20f, 1.00f, 1.00f } },
	};

	// Counter-clockwise when seen from outside.
	const uint16 kCubeIndices[] = {
		4, 5, 6, 4, 6, 7,   // +Z
		1, 0, 3, 1, 3, 2,   // -Z
		5, 1, 2, 5, 2, 6,   // +X
		0, 4, 7, 0, 7, 3,   // -X
		7, 6, 2, 7, 2, 3,   // +Y
		0, 1, 5, 0, 5, 4,   // -Y
	};

	constexpr RHIFormat kDepthFormat = RHIFormat::D32_FLOAT;
}

class CubeLayer final : public Layer
{
public:
	CubeLayer() : Layer("CubeLayer") {}

	void OnAttach() override
	{
		RHIDevice& device = Application::Get().GetDevice();

		BufferDesc vbDesc;
		vbDesc.Size = sizeof(kCubeVertices);
		vbDesc.Usage = BufferUsage::Vertex;
		vbDesc.Memory = MemoryUsage::GPUOnly;
		vbDesc.InitialData = kCubeVertices;
		vbDesc.DebugName = "Cube VB";
		m_VertexBuffer = device.CreateBuffer(vbDesc);

		BufferDesc ibDesc;
		ibDesc.Size = sizeof(kCubeIndices);
		ibDesc.Usage = BufferUsage::Index;
		ibDesc.Memory = MemoryUsage::GPUOnly;
		ibDesc.InitialData = kCubeIndices;
		ibDesc.DebugName = "Cube IB";
		m_IndexBuffer = device.CreateBuffer(ibDesc);

		GraphicsPipelineDesc pipelineDesc;
		pipelineDesc.DebugName = "Cube";
		pipelineDesc.Vertex = VertexLayout::Interleaved({ RHIFormat::RGB32_FLOAT, RHIFormat::RGB32_FLOAT });
		pipelineDesc.Rasterizer.Cull = CullMode::Back;
		pipelineDesc.Rasterizer.Front = FrontFace::CounterClockWise;
		pipelineDesc.Depth = { true, true, CompareOp::Less };
		pipelineDesc.ColorFormats = { RHIFormat::Swapchain };
		pipelineDesc.DepthFormat = kDepthFormat;
		pipelineDesc.PushConstantSize = sizeof(CubePushConstants);

		// Reloadable: edits to cube.vert / cube.frag / common.glsl rebuild this pipeline live.
		m_Pipeline = Application::Get().GetShaderLibrary().CreatePipeline(pipelineDesc, "Shaders://cube.vert", "Shaders://cube.frag");

		m_ReloadListener = Application::Get().GetShaderLibrary().AddReloadListener([](const ShaderReloadEvent& e)
		{
			if (e.Success)
			{
				CLOG_INFO("[Sandbox] '{}' hot reloaded", e.Path);
			}
		});

		CLOG_INFO("[Sandbox] F5 reload shaders | V toggle vsync | F10 borderless | F11 fullscreen | Esc quit");
	}

	void OnDetach() override
	{
		Application::Get().GetShaderLibrary().RemoveReloadListener(m_ReloadListener);
		m_Pipeline.reset();
		m_DepthBuffer.reset();
		m_IndexBuffer.reset();
		m_VertexBuffer.reset();
	}

	void OnUpdate(Timestep dt) override
	{
		m_Time += dt;

		if (Input::IsKeyDown(Key::Escape))
		{
			Application::Get().Close();
		}

		if (Input::IsKeyDown(Key::V))
		{
			RHIDevice& device = Application::Get().GetDevice();
			device.SetVSync(!device.IsVSync());
			CLOG_INFO("[Sandbox] VSync {}", device.IsVSync() ? "on" : "off");
		}
	}

	void OnRender(RHICommandList& cmd) override
	{
		RHIDevice& device = Application::Get().GetDevice();
		const Extent2D extent = device.GetSwapchainExtent();

		EnsureDepthBuffer(device, extent);

		RenderingInfo rendering;
		rendering.Colors[0].Clear = { 0.05f, 0.06f, 0.09f, 1.0f };
		rendering.Depth.Texture = m_DepthBuffer.get();
		rendering.Depth.Clear.Depth = 1.0f;

		TNGINE_GPU_SCOPE(cmd, "Cube");

		cmd.BeginRendering(rendering);

		if (m_Pipeline && m_Pipeline->IsValid())
		{
			CubePushConstants constants{};
			constants.Time = m_Time;
			constants.Aspect = extent.Height > 0 ? static_cast<float>(extent.Width) / static_cast<float>(extent.Height) : 1.0f;

			cmd.BindPipeline(m_Pipeline->Get());
			cmd.PushConstants(constants);
			cmd.BindVertexBuffer(m_VertexBuffer.get());
			cmd.BindIndexBuffer(m_IndexBuffer.get(), IndexType::UInt16);
			cmd.DrawIndexed(static_cast<uint32>(std::size(kCubeIndices)));
		}

		cmd.EndRendering();
	}

private:
	void EnsureDepthBuffer(RHIDevice& device, const Extent2D& extent)
	{
		if (m_DepthBuffer && m_DepthBuffer->GetWidth() == extent.Width && m_DepthBuffer->GetHeight() == extent.Height)
		{
			return;
		}

		TextureDesc desc;
		desc.Width = extent.Width;
		desc.Height = extent.Height;
		desc.Format = kDepthFormat;
		desc.Usage = TextureUsage::DepthStencil;
		desc.DebugName = "Depth Buffer";
		// The old one is released safely: destruction is deferred until the GPU is done with it.
		m_DepthBuffer = device.CreateTexture(desc);
	}

private:
	Ref<RHIBuffer> m_VertexBuffer;
	Ref<RHIBuffer> m_IndexBuffer;
	Ref<RHITexture> m_DepthBuffer;
	Ref<ReloadablePipeline> m_Pipeline;
	uint64 m_ReloadListener = 0;
	float m_Time = 0.0f;
};

class SandboxApp final : public Application
{
public:
	explicit SandboxApp(const ApplicationSpecification& spec) : Application(spec)
	{
		PushLayer<CubeLayer>();
	}
};

TNgine::Application* TNgine::CreateApplication(int argc, char** argv)
{
	ApplicationSpecification spec;
	spec.Name = "TNgine Sandbox";
	spec.Window.Width = 1280;
	spec.Window.Height = 720;
	spec.CommandLineArgs.assign(argv + 1, argv + argc);

	return new SandboxApp(spec);
}

#include <Engine/EntryPoint.h>
