// Sandbox: minimal game built on TNgine.
// - Spinning cube rendered through the RHI (backend-agnostic code)
// - Shader hot reload: edit Content/Assets/Shaders/cube.frag while it runs
// - Dear ImGui tools: stats, hot reload log, offscreen viewport, ImGui demo

#include <Engine/TNgine.h>

#include <deque>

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

	// Colour + depth target, recreated when its size changes.
	struct RenderTarget
	{
		Ref<RHITexture> Color;   // nullptr = back buffer
		Ref<RHITexture> Depth;

		bool Matches(uint32 width, uint32 height) const
		{
			return Depth && Depth->GetWidth() == width && Depth->GetHeight() == height;
		}
	};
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
		// Same format for the back buffer and the offscreen viewport: one pipeline for both.
		pipelineDesc.ColorFormats = { RHIFormat::Swapchain };
		pipelineDesc.DepthFormat = kDepthFormat;
		pipelineDesc.PushConstantSize = sizeof(CubePushConstants);

		// Reloadable: edits to cube.vert / cube.frag / common.glsl rebuild this pipeline live.
		m_Pipeline = Application::Get().GetShaderLibrary().CreatePipeline(pipelineDesc, "Shaders://cube.vert", "Shaders://cube.frag");

		m_ReloadListener = Application::Get().GetShaderLibrary().AddReloadListener([this](const ShaderReloadEvent& e)
		{
			m_ReloadLog.push_front(e);
			if (m_ReloadLog.size() > 20)
			{
				m_ReloadLog.pop_back();
			}
		});

		CLOG_INFO("[Sandbox] F5 reload shaders | V toggle vsync | F10 borderless | F11 fullscreen | Esc quit");
	}

	void OnDetach() override
	{
		Application::Get().GetShaderLibrary().RemoveReloadListener(m_ReloadListener);
		m_Pipeline.reset();
		m_Screen = {};
		m_Viewport = {};
		m_IndexBuffer.reset();
		m_VertexBuffer.reset();
	}

	void OnUpdate(Timestep dt) override
	{
		if (!m_Paused)
		{
			m_Time += dt * m_Speed;
		}

		ImGuiLayer* ui = Application::Get().GetImGuiLayer();
		const bool uiHasKeyboard = ui && ui->WantsKeyboard();

		if (!uiHasKeyboard && Input::IsKeyDown(Key::Escape))
		{
			Application::Get().Close();
		}

		if (!uiHasKeyboard && Input::IsKeyDown(Key::V))
		{
			RHIDevice& device = Application::Get().GetDevice();
			device.SetVSync(!device.IsVSync());
		}
	}

	void OnRender(RHICommandList& cmd) override
	{
		RHIDevice& device = Application::Get().GetDevice();

		if (m_RenderInViewport && m_ViewportSize.Width > 0 && m_ViewportSize.Height > 0)
		{
			// Offscreen: sampled by ImGui afterwards (the RHI transitions it after EndRendering).
			EnsureTarget(device, m_Viewport, m_ViewportSize, true);
			DrawScene(cmd, m_Viewport, m_ViewportSize);

			// The back buffer still needs clearing behind the UI.
			RenderingInfo clear;
			clear.Colors[0].Clear = { 0.02f, 0.02f, 0.03f, 1.0f };
			cmd.BeginRendering(clear);
			cmd.EndRendering();
		}
		else
		{
			const Extent2D extent = device.GetSwapchainExtent();
			EnsureTarget(device, m_Screen, extent, false);
			DrawScene(cmd, m_Screen, extent);
		}
	}

	void OnUIRender() override
	{
		DrawMenuBar();

		if (m_ShowStats)    DrawStatsPanel();
		if (m_ShowReloads)  DrawReloadPanel();
		if (m_ShowDemo)     ImGui::ShowDemoWindow(&m_ShowDemo);

		DrawViewportPanel();
	}

private:
	void EnsureTarget(RHIDevice& device, RenderTarget& target, const Extent2D& size, bool offscreen)
	{
		if (target.Matches(size.Width, size.Height))
		{
			return;
		}

		// Previous textures are released safely: the RHI defers their destruction.
		if (offscreen)
		{
			TextureDesc color;
			color.Width = size.Width;
			color.Height = size.Height;
			color.Format = device.GetSwapchainFormat();
			color.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
			color.DebugName = "Viewport Color";
			target.Color = device.CreateTexture(color);
		}

		TextureDesc depth;
		depth.Width = size.Width;
		depth.Height = size.Height;
		depth.Format = kDepthFormat;
		depth.Usage = TextureUsage::DepthStencil;
		depth.DebugName = offscreen ? "Viewport Depth" : "Depth Buffer";
		target.Depth = device.CreateTexture(depth);
	}

	void DrawScene(RHICommandList& cmd, const RenderTarget& target, const Extent2D& size)
	{
		RenderingInfo rendering;
		rendering.Colors[0].Texture = target.Color.get();   // nullptr = back buffer
		rendering.Colors[0].Clear = { m_ClearColor[0], m_ClearColor[1], m_ClearColor[2], 1.0f };
		rendering.Depth.Texture = target.Depth.get();
		rendering.Depth.Clear.Depth = 1.0f;

		TNGINE_GPU_SCOPE(cmd, "Cube");

		cmd.BeginRendering(rendering);

		if (m_Pipeline && m_Pipeline->IsValid())
		{
			CubePushConstants constants{};
			constants.Time = m_Time;
			constants.Aspect = size.Height > 0 ? static_cast<float>(size.Width) / static_cast<float>(size.Height) : 1.0f;

			cmd.BindPipeline(m_Pipeline->Get());
			cmd.PushConstants(constants);
			cmd.BindVertexBuffer(m_VertexBuffer.get());
			cmd.BindIndexBuffer(m_IndexBuffer.get(), IndexType::UInt16);
			cmd.DrawIndexed(static_cast<uint32>(std::size(kCubeIndices)));
		}

		cmd.EndRendering();
	}

	void DrawMenuBar()
	{
		if (!ImGui::BeginMainMenuBar())
		{
			return;
		}

		if (ImGui::BeginMenu("File"))
		{
			if (ImGui::MenuItem("Reload shaders", "F5"))
			{
				Application::Get().GetShaderLibrary().ReloadAll();
			}
			ImGui::Separator();
			if (ImGui::MenuItem("Quit", "Esc"))
			{
				Application::Get().Close();
			}
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Windows"))
		{
			ImGui::MenuItem("Engine stats", nullptr, &m_ShowStats);
			ImGui::MenuItem("Shader hot reload", nullptr, &m_ShowReloads);
			ImGui::MenuItem("Render in viewport panel", nullptr, &m_RenderInViewport);
			ImGui::MenuItem("ImGui demo", nullptr, &m_ShowDemo);
			ImGui::EndMenu();
		}

		ImGui::EndMainMenuBar();
	}

	void DrawStatsPanel()
	{
		Application& app = Application::Get();
		RHIDevice& device = app.GetDevice();
		const RHIAdapterInfo& adapter = device.GetAdapterInfo();
		const RHICapabilities& caps = device.GetCapabilities();

		const ImGuiViewport* main = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(main->WorkPos.x + 16.0f, main->Pos.y + ImGui::GetFrameHeight() + 16.0f), ImGuiCond_FirstUseEver);
		ImGui::Begin("Engine stats", &m_ShowStats);

		const float fps = app.GetFPS();
		ImGui::Text("%.0f FPS  (%.2f ms)", fps, fps > 0.0f ? 1000.0f / fps : 0.0f);
		ImGui::Separator();

		ImGui::Text("Backend   %s", ToString(device.GetBackend()));
		ImGui::Text("GPU       %s", adapter.Name.c_str());
		ImGui::Text("VRAM      %llu MB", static_cast<unsigned long long>(adapter.DedicatedVideoMemory / (1024 * 1024)));
		const Extent2D extent = device.GetSwapchainExtent();
		ImGui::Text("Swapchain %ux%u, %u frames in flight", extent.Width, extent.Height, device.GetFramesInFlight());
		ImGui::Text("Bindless  %u textures / %u samplers", caps.MaxBindlessTextures, caps.MaxBindlessSamplers);

		bool vsync = device.IsVSync();
		if (ImGui::Checkbox("VSync", &vsync))
		{
			device.SetVSync(vsync);
		}

		ImGui::SeparatorText("Scene");
		ImGui::Checkbox("Pause", &m_Paused);
		ImGui::SliderFloat("Speed", &m_Speed, 0.0f, 5.0f);
		ImGui::ColorEdit3("Clear colour", m_ClearColor);
		ImGui::Checkbox("Render in viewport panel", &m_RenderInViewport);

		ImGui::End();
	}

	void DrawReloadPanel()
	{
		const ImGuiViewport* main = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(main->WorkPos.x + main->WorkSize.x - 16.0f, main->Pos.y + ImGui::GetFrameHeight() + 16.0f), ImGuiCond_FirstUseEver, ImVec2(1.0f, 0.0f));
		ImGui::SetNextWindowSize(ImVec2(main->WorkSize.x * 0.35f, main->WorkSize.y * 0.45f), ImGuiCond_FirstUseEver);
		ImGui::Begin("Shader hot reload", &m_ShowReloads);

		ImGui::TextDisabled("Edit any file in Content/Assets/Shaders and save.");
		if (ImGui::Button("Reload all (F5)"))
		{
			Application::Get().GetShaderLibrary().ReloadAll();
		}
		ImGui::Separator();

		if (m_ReloadLog.empty())
		{
			ImGui::TextDisabled("No reload yet.");
		}

		for (size_t i = 0; i < m_ReloadLog.size(); ++i)
		{
			const ShaderReloadEvent& e = m_ReloadLog[i];
			ImGui::PushID(static_cast<int>(i));

			if (e.Success)
			{
				ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "OK     %s", e.Path.c_str());
			}
			else
			{
				ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "ERROR  %s", e.Path.c_str());
				if (!e.Log.empty())
				{
					ImGui::Indent();
					ImGui::TextWrapped("%s", e.Log.c_str());
					ImGui::Unindent();
				}
			}

			ImGui::PopID();
		}

		ImGui::End();
	}

	void DrawViewportPanel()
	{
		if (!m_RenderInViewport)
		{
			return;
		}

		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		const ImGuiViewport* main = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(main->WorkPos.x + main->WorkSize.x * 0.5f, main->WorkPos.y + main->WorkSize.y * 0.6f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
		ImGui::SetNextWindowSize(ImVec2(main->WorkSize.x * 0.45f, main->WorkSize.y * 0.5f), ImGuiCond_FirstUseEver);
		ImGui::Begin("Viewport", &m_RenderInViewport);

		const ImVec2 available = ImGui::GetContentRegionAvail();
		const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;

		// Size used by the next frame's OnRender (pixels).
		m_ViewportSize.Width = static_cast<uint32>(std::max(0.0f, available.x * scale.x));
		m_ViewportSize.Height = static_cast<uint32>(std::max(0.0f, available.y * scale.y));

		if (m_Viewport.Color)
		{
			// Bindless: the texture's index *is* its ImTextureID.
			ImGui::Image(ImTextureRef(UI::ToImTextureID(m_Viewport.Color.get())), available);
		}

		ImGui::End();
		ImGui::PopStyleVar();
	}

private:
	Ref<RHIBuffer> m_VertexBuffer;
	Ref<RHIBuffer> m_IndexBuffer;
	Ref<ReloadablePipeline> m_Pipeline;

	RenderTarget m_Screen;
	RenderTarget m_Viewport;
	Extent2D m_ViewportSize;

	uint64 m_ReloadListener = 0;
	std::deque<ShaderReloadEvent> m_ReloadLog;

	float m_Time = 0.0f;
	float m_Speed = 1.0f;
	bool m_Paused = false;
	float m_ClearColor[3] = { 0.05f, 0.06f, 0.09f };

	bool m_ShowStats = true;
	bool m_ShowReloads = true;
	bool m_ShowDemo = false;
	bool m_RenderInViewport = false;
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
