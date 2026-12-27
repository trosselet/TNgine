#include <UI/Native/Font.h>
#include <UI/Native/UIContext.h>
#include "GameLayer.h"

#include <algorithm>
#include "InputActions.h"

#include <format>

#include <Render/Assets/AssetFile.h>

#include "Application.h"

namespace TNgine
{
	namespace
	{
		// "Level 2" -> "Scenes://Level 2.tscene"; full paths are kept.
		std::string ScenePath(std::string input)
		{
			if (input.find("://") == std::string::npos && input.find_first_of("/\\") == std::string::npos) input = "Scenes://" + input;
			if (input.size() < 7 || input.compare(input.size() - 7, 7, ".tscene") != 0) input += ".tscene";
			return input;
		}
	}

	SceneSerializerContext GameLayer::GetSerializerContext() const
	{
		SceneSerializerContext context;
		context.Meshes = &m_Assets->GetMeshes();
		context.Textures = &m_Assets->GetTextures();
		AssetManager* assets = m_Assets.get();
		context.LoadClips = [assets](const std::string& path) -> std::shared_ptr<const std::vector<ModelAnimation>>
		{
			Ref<Model> model = assets->LoadModel(path);
			if (!model) return nullptr;
			return std::shared_ptr<const std::vector<ModelAnimation>>(model, &model->Animations);   // shares the model's lifetime
		};
		return context;
	}

	void GameLayer::OnAttach()
	{
		Application& app = Application::Get();
		RHIDevice& device = app.GetDevice();
		m_Assets = std::make_unique<AssetManager>(&device);
		m_Assets->GetMeshes().RegisterPrimitives(device);
		m_Renderer = std::make_unique<SceneRenderer>(device, app.GetShaderLibrary());

		// World text (TextRenderComponent) uses the engine interface's font.
		if (UI::Context* ui = app.GetUI(); ui && ui->GetFont() && ui->GetFont()->IsValid())
		{
			const UI::Font* font = ui->GetFont();
			WorldTextFont textFont;
			textFont.Atlas = font->GetAtlasIndex();
			textFont.BaseSize = UI::Font::kBaseSize;
			textFont.LineHeight = font->GetLineHeight(UI::Font::kBaseSize);
			textFont.Ascent = font->GetAscent(UI::Font::kBaseSize);
			textFont.GetGlyph = [font](uint32 codepoint, WorldTextFont::Glyph& out)
			{
				if (!font->HasGlyph(codepoint)) return false;
				const UI::Glyph& g = font->GetGlyph(codepoint);
				out = { g.Advance, g.OffsetX, g.OffsetY, g.Width, g.Height, g.U0, g.V0, g.U1, g.V1, g.Visible };
				return true;
			};
			textFont.GetKerning = [font](uint32 left, uint32 right) { return font->GetKerning(left, right); };
			m_Renderer->SetTextFont(std::move(textFont));
		}
		m_Runtime.GetPhysics().MaxStepTime = app.GetRenderQuality().PhysicsTime;
		m_Prefabs.SetContext(GetSerializerContext());

		ScriptHostCallbacks host;
		host.IsKeyboardBlocked = []() { return Application::Get().IsUIUsingKeyboard(); };
		host.IsMouseBlocked = []() { return Application::Get().IsUIUsingMouse(); };
		host.GetMesh = [this](std::string_view name) { return m_Assets->GetMeshes().Get(name); };
		host.PlaySound = [](std::string_view path, float volume, bool spatial, const glm::vec3& position) -> uint32_t
		{
			AudioPlayParams params;
			params.Volume = volume;
			params.Spatial = spatial;
			params.Position = position;
			params.MaxDistance = 40.0f;
			return Application::Get().GetAudio().Play(std::string(path), params);
		};
		host.StopSound = [](uint32_t voice) { Application::Get().GetAudio().GetMixer().Stop(voice); };
		host.PlayAudioSource = [](Entity entity, float volume) -> uint32_t { return SceneRuntime::PlaySource(entity, Application::Get().GetAudio(), volume); };
	host.ActionHeld = [](std::string_view action) { return InputActions::Get().Pressed(action); };
	host.ActionDown = [](std::string_view action) { return InputActions::Get().Down(action); };
	host.Axis = [](std::string_view axis) { return InputActions::Get().Axis(axis); };
		host.LoadScene = [this](std::string_view path)
		{
			m_SceneRequested = true;
			m_SceneRequest = std::string(path);
		};
		host.SetPaused = [this](bool paused)
		{
			m_Paused = paused;
			Application::Get().GetAudio().GetMixer().SetPaused(paused);
		};
		host.IsPaused = [this] { return m_Paused; };
		host.Quit = [] { Application::Get().Close(); };
		host.InstantiatePrefab = [this](Scene& scene, std::string_view path, const glm::vec3& position)
		{
			return m_Prefabs.Instantiate(scene, std::string(path), position);
		};
		m_Scripts.SetCallbacks(host);
		m_Scripts.SetHotReloadEnabled(false);   // a shipped game: the module as built
		if (!m_Settings.Scripts.Name.empty()) m_Scripts.LoadModule(m_Settings.Scripts);

		if (!LoadScene(m_Settings.StartScene))
		{
			CLOG_ERROR("[Game] the start scene {} cannot be loaded", m_Settings.StartScene);
		}
	}

	void GameLayer::OnDetach()
	{
		m_Runtime.End(m_Scene, Application::Get().GetAudio());
		m_Scripts.Stop(m_Scene);
		m_Scene.Clear();   // scripts' instances go while their module is still loaded
	}

	bool GameLayer::LoadScene(const std::string& request)
	{
		const std::string path = request.empty() ? m_ScenePath : ScenePath(request);
		std::vector<byte> bytes;
		if (!ReadAssetFile(path, bytes))
		{
			CLOG_ERROR("[Game] cannot read {}", path);
			return false;
		}
		SceneSerializer::Json data;
		try
		{
			data = SceneSerializer::Json::parse(bytes.begin(), bytes.end());
		}
		catch (const std::exception& e)
		{
			CLOG_ERROR("[Game] {}: {}", path, e.what());
			return false;
		}

		AudioEngine& audio = Application::Get().GetAudio();
		m_Scripts.Stop(m_Scene);
		m_Runtime.End(m_Scene, audio);
		std::string error;
		if (!SceneSerializer::Load(m_Scene, data, GetSerializerContext(), &error))
		{
			CLOG_ERROR("[Game] {}: {}", path, error);
			return false;
		}
		m_ScenePath = path;
		m_Runtime.Begin(m_Scene, audio);
		CLOG_INFO("[Game] playing {}", path);
		return true;
	}

	void GameLayer::OnUpdate(Timestep dt)
	{
		if (m_SceneRequested)
		{
			m_SceneRequested = false;
			LoadScene(m_SceneRequest);
		}
		if (m_Paused) return;   // (the scripts' OnGUI goes on: a menu can resume it)
		m_Runtime.Simulate(m_Scene, m_Scripts, dt);
		m_Runtime.UpdateParticles(m_Scene, dt);
		m_Runtime.UpdateAudio(m_Scene, Application::Get().GetAudio());
	}

	void GameLayer::OnRender(RHICommandList& cmd)
	{
		RHIDevice& device = Application::Get().GetDevice();
		SceneRenderSettings settings;   // the scene's primary camera
		Application::Get().GetRenderQuality().Apply(settings);
		m_Renderer->Render(m_Scene, cmd, nullptr, device.GetSwapchainExtent(), settings);
	}

	void GameLayer::OnUI(UI::Context& ui)
	{
		// The game's interface: every script's OnGUI over the whole window.
		ui.SetNavigation(true);   // menus with the keyboard and a gamepad
		IWindow& window = Application::Get().GetWindow();
		const float scale = std::max(0.5f, window.GetContentScale());   // (the UI's units)
		UI::BoxStyle layer;
		layer.Floating = true;
		layer.Width = UI::Size::Fixed(static_cast<float>(window.GetWidth()) / scale);
		layer.Height = UI::Size::Fixed(static_cast<float>(window.GetHeight()) / scale);
		layer.Dir = UI::Direction::Column;
		layer.Pad = UI::Padding::All(16.0f);
		layer.Gap = 6.0f;
		ui.BeginBox("##game_gui", layer);
		m_Scripts.DrawGUI(m_Scene, ui);
		if (m_Settings.ShowFps)
		{
			const float fps = Application::Get().GetFPS();
			UI::BoxStyle badge;   // on its own dark plate: readable over any scene
			badge.Pad = UI::Padding::XY(10.0f, 5.0f);
			badge.Radius = 6.0f;
			badge.Background = UI::Color::Hex(0x0B0D12, 0.75f);
			ui.BeginBox("##fps", badge);
			ui.Text(std::format("{:.0f} FPS  {:.1f} ms", fps, fps > 0.0f ? 1000.0f / fps : 0.0f), 14.0f, UI::Color::Hex(0xFFFFFF));
			ui.EndBox();
		}
		ui.EndBox();
	}
}
