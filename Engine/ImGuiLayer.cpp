#include "ImGuiLayer.h"

#include "Application.h"

#include <imgui.h>

#include <Platform/OS/PlatformUtils.h>
#include <UI/ImGui/ImGuiPlatform.h>
#include <UI/ImGui/ImGuiRenderer.h>

TNgine::ImGuiLayer::ImGuiLayer() : Layer("ImGuiLayer")
{
}

TNgine::ImGuiLayer::~ImGuiLayer() = default;

void TNgine::ImGuiLayer::OnAttach()
{
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();

	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

	// Window layout persisted next to the executable.
	m_IniPath = (Platform::GetExecutableDirectory() / "imgui.ini").String();
	io.IniFilename = m_IniPath.c_str();

	Application& app = Application::Get();
	const float32 scale = app.GetWindow().GetContentScale();

	io.Fonts->AddFontDefaultVector();
	ApplyStyle(scale);

	m_Platform = std::make_unique<UI::ImGuiPlatform>(app.GetWindow(), app.GetEventBus());
	m_Renderer = std::make_unique<UI::ImGuiRenderer>(app.GetDevice(), app.GetShaderLibrary());

	CLOG_INFO("[UI] Dear ImGui {} (docking), DPI scale {:.2f}", IMGUI_VERSION, scale);
}

void TNgine::ImGuiLayer::OnDetach()
{
	if (m_FrameStarted)
	{
		ImGui::EndFrame();
		m_FrameStarted = false;
	}

	m_Renderer.reset();
	m_Platform.reset();
	ImGui::DestroyContext();
}

void TNgine::ImGuiLayer::Begin(float32 deltaTime)
{
	m_Platform->NewFrame(deltaTime);
	ImGui::NewFrame();
	m_FrameStarted = true;

	if (m_Dockspace)
	{
		ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_PassthruCentralNode);
	}
}

void TNgine::ImGuiLayer::End(RHICommandList& cmd)
{
	if (!m_FrameStarted)
	{
		return;
	}

	ImGui::Render();
	m_FrameStarted = false;

	m_Renderer->Render(ImGui::GetDrawData(), cmd);
}

bool TNgine::ImGuiLayer::WantsMouse() const
{
	return ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse;
}

bool TNgine::ImGuiLayer::WantsKeyboard() const
{
	return ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureKeyboard;
}

bool TNgine::ImGuiLayer::WantsTextInput() const
{
	return ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput;
}

void TNgine::ImGuiLayer::ApplyStyle(float32 scale)
{
	ImGui::StyleColorsDark();

	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowRounding = 6.0f;
	style.ChildRounding = 4.0f;
	style.FrameRounding = 4.0f;
	style.PopupRounding = 4.0f;
	style.GrabRounding = 4.0f;
	style.TabRounding = 4.0f;
	style.ScrollbarRounding = 6.0f;
	style.WindowBorderSize = 1.0f;
	style.FramePadding = ImVec2(8.0f, 4.0f);
	style.ItemSpacing = ImVec2(8.0f, 6.0f);

	ImVec4* colors = style.Colors;
	const ImVec4 accent(0.26f, 0.52f, 0.96f, 1.00f);
	colors[ImGuiCol_WindowBg] = ImVec4(0.09f, 0.10f, 0.12f, 0.94f);
	colors[ImGuiCol_TitleBg] = ImVec4(0.07f, 0.08f, 0.10f, 1.00f);
	colors[ImGuiCol_TitleBgActive] = ImVec4(0.11f, 0.13f, 0.17f, 1.00f);
	colors[ImGuiCol_FrameBg] = ImVec4(0.15f, 0.17f, 0.21f, 1.00f);
	colors[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.23f, 0.29f, 1.00f);
	colors[ImGuiCol_FrameBgActive] = ImVec4(0.24f, 0.28f, 0.36f, 1.00f);
	colors[ImGuiCol_Header] = ImVec4(0.18f, 0.21f, 0.27f, 1.00f);
	colors[ImGuiCol_HeaderHovered] = ImVec4(0.24f, 0.29f, 0.38f, 1.00f);
	colors[ImGuiCol_Button] = ImVec4(0.18f, 0.21f, 0.27f, 1.00f);
	colors[ImGuiCol_ButtonHovered] = ImVec4(0.24f, 0.29f, 0.38f, 1.00f);
	colors[ImGuiCol_ButtonActive] = accent;
	colors[ImGuiCol_CheckMark] = accent;
	colors[ImGuiCol_SliderGrab] = accent;
	colors[ImGuiCol_Tab] = ImVec4(0.12f, 0.14f, 0.18f, 1.00f);
	colors[ImGuiCol_TabHovered] = ImVec4(0.24f, 0.29f, 0.38f, 1.00f);

	style.FontSizeBase = 15.0f;
	style.ScaleAllSizes(scale);
	style.FontScaleDpi = scale;
}
