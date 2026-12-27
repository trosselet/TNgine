#include <Scene/ReflectionProbes.h>
#include <UI/Native/Font.h>
#include <UI/Native/UIContext.h>
#include "EditorLayer.h"

#include <Scene/Spline.h>
#include <Scene/Terrain.h>
#include <Scene/Foliage.h>
#include <Scene/Water.h>

#include <Engine/InputActions.h>

#include <Scene/MaterialAsset.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <sstream>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/matrix_decompose.hpp>

#include <Engine/TNgine.h>
#include <Platform/OS/PlatformUtils.h>
#include <Scene/ModelInstance.h>

#include "ThumbnailCache.h"

using namespace TNgine;

EditorLayer::EditorLayer(EditorSettings settings) : Layer("Editor"), m_Settings(std::move(settings))
{
	m_ShowAssets = m_Settings.ShowAssets;
	m_Docked = m_Settings.DockedLayout;
	const std::string& path = m_Settings.ScenePath;
	const size_t slash = path.find_last_of("/\\");
	m_ScenePathInput = slash == std::string::npos ? path : path.substr(slash + 1);
	if (const size_t dot = m_ScenePathInput.rfind('.'); dot != std::string::npos && dot > 0) m_ScenePathInput.resize(dot);
}

EditorLayer::~EditorLayer() = default;

// ------------------------------------------------------------------------------------------------
// Layer
// ------------------------------------------------------------------------------------------------

void EditorLayer::OnAttach()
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
	m_GameRenderer = std::make_unique<SceneRenderer>(device, app.GetShaderLibrary());

	ScriptHostCallbacks host;
	host.IsKeyboardBlocked = [this]() { return Application::Get().IsUIUsingKeyboard() || (m_Docked && !m_GameFocus); };
	host.IsMouseBlocked = [this]() { return Application::Get().IsUIUsingMouse() || (m_Docked && !m_GameFocus); };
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
		m_GameSceneRequested = true;
		m_GameSceneRequest = std::string(path);
	};
	host.SetPaused = [this](bool paused) { if (IsPlaying()) m_Paused = paused; };
	host.IsPaused = [this] { return IsPlaying() && m_Paused; };
	host.Quit = [this] { m_StopRequested = true; };   // (at the end of the frame: the script is running)
	host.InstantiatePrefab = [this](Scene& scene, std::string_view path, const glm::vec3& position)
	{
		return m_Prefabs.Instantiate(scene, std::string(path), position);
	};
	m_Prefabs.SetContext(GetSerializerContext());
	m_Thumbnails = std::make_unique<ThumbnailCache>(device, app.GetShaderLibrary(), *m_Assets, m_Prefabs, GetSerializerContext());
	m_Scripts.SetCallbacks(host);
	if (!m_Settings.Scripts.Name.empty())
	{
		m_Scripts.LoadModule(m_Settings.Scripts);
	}

	// Saved scene if there is one, else the default one: in memory, unsaved (a launch alone
	// writes nothing to the project; Save writes it).
	const bool loaded = LoadScene();
	if (!loaded) ResetScene();

	ResetHistory();
	if (!loaded)
	{
		m_SavedState = SceneSerializer::Json();   // never saved: stays "unsaved" until Save
		m_Dirty = true;
	}
	if (m_Settings.PlayOnStart)
	{
		Play();
	}

	RegisterPanels();
	// Window positions and sizes from the last run.
	if (UI::Context* ui = app.GetUI())
	{
		std::ifstream file(GetLayoutFile());
		if (file)
		{
			std::stringstream text;
			text << file.rdbuf();
			ui->LoadLayout(text.str());

			// Panel sizes of the docked layout: "#dock <left> <right> <bottom>".
			std::string line;
			std::istringstream lines(text.str());
			while (std::getline(lines, line))
			{
				float move = 0.0f, rotate = 0.0f, step = 0.0f, extent = 0.0f, fly = 0.0f;
				if (std::sscanf(line.c_str(), "#prefs %f %f %f %f %f", &move, &rotate, &step, &extent, &fly) == 5)
				{
					m_SnapMove = std::clamp(move, 0.01f, 100.0f);
					m_SnapRotate = std::clamp(rotate, 0.5f, 90.0f);
					m_GridStep = std::clamp(step, 0.05f, 100.0f);
					m_GridExtent = std::clamp(extent, 1.0f, 1000.0f);
					m_DefaultFlySpeed = std::clamp(fly, 0.5f, 200.0f);
					m_EditorCamera.FlySpeed = m_DefaultFlySpeed;
				}
				LoadDocking(line);
				float l = 0.0f, r = 0.0f, b = 0.0f;
				if (std::sscanf(line.c_str(), "#dock %f %f %f", &l, &r, &b) == 3)
				{
					m_LeftWidth = std::max(l, 180.0f);
					m_RightWidth = std::max(r, 240.0f);
					m_BottomHeight = std::max(b, 120.0f);
				}
			}
		}
	}

	m_ReloadListener = app.GetShaderLibrary().AddReloadListener([this](const ShaderReloadEvent& e)
	{
		m_ReloadLog.push_front(e);
		if (m_ReloadLog.size() > 20) m_ReloadLog.pop_back();
	});
}

void EditorLayer::OnDetach()
{
	if (UI::Context* ui = Application::Get().GetUI())
	{
		std::ofstream file(GetLayoutFile());
		if (file)
		{
			file << ui->SaveLayout() << SaveDocking() << "#dock " << m_LeftWidth << ' ' << m_RightWidth << ' ' << m_BottomHeight << '\n';
			file << "#prefs " << m_SnapMove << ' ' << m_SnapRotate << ' ' << m_GridStep << ' ' << m_GridExtent << ' ' << m_DefaultFlySpeed << '\n';
		}
	}

	Application::Get().GetShaderLibrary().RemoveReloadListener(m_ReloadListener);
	m_Scripts.Stop(m_Scene);
	m_Thumbnails.reset();
	m_GameRenderer.reset();
	m_GameTexture.reset();
	m_Renderer.reset();
	m_Viewport.reset();
}

void EditorLayer::OnUpdate(Timestep dt)
{
	SyncSelection();
	Application& app = Application::Get();
	const bool typing = app.IsUIUsingKeyboard();

	m_EditorTime += dt;
	UpdateProbeBakes();
	if (!typing && Input::IsKeyDown(Key::Escape))
	{
		if (!m_Docked) app.Close();
		else if (m_GameFocus) SetGameFocus(false);
	}
	const bool gameKeys = m_GameFocus && IsPlaying();   // the game owns the keys: no editor shortcuts but Ctrl ones
	if (!typing && !gameKeys) HandleNavigationKeys();

	const bool ctrl = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
	const bool shift = Input::IsKeyPressed(Key::LeftShift) || Input::IsKeyPressed(Key::RightShift);
	if (!typing && ctrl && Input::IsLetterDown('s')) SaveScene();
	if (!typing && ctrl && Input::IsLetterDown('l') && ConfirmDiscard("load")) LoadScene();
	if (!typing && ctrl && Input::IsLetterDown('p'))
	{
		// Unity's shortcuts: Ctrl+P play / stop, Ctrl+Shift+P pause, Ctrl+Alt+P one frame.
		const bool alt = Input::IsKeyPressed(Key::LeftAlt) || Input::IsKeyPressed(Key::RightAlt);
		if (alt && IsPlaying()) { m_Paused = true; m_StepFrame = true; }
		else if (shift && IsPlaying()) m_Paused = !m_Paused;
		else if (!alt && !shift) IsPlaying() ? Stop() : Play();
	}
	if (!typing && ctrl && Input::IsLetterDown('z')) shift ? Redo() : Undo();
	if (!typing && ctrl && Input::IsLetterDown('y')) Redo();
	if (!typing && ctrl && Input::IsLetterDown('d')) DuplicateSelected();
	if (!typing && ctrl && Input::IsLetterDown('c')) CopySelected();
	if (!typing && ctrl && Input::IsLetterDown('v')) PasteEntities();
	if (!typing && ctrl && !gameKeys && Input::IsLetterDown('a') && m_FocusPanel == Panel::Browser && !m_VisibleTiles.empty())
	{
		m_BrowserSelection = m_VisibleTiles;
		m_BrowserSelected = m_VisibleTiles.front();
		m_InspectAsset = true;
	}
	else if (!typing && ctrl && !gameKeys && Input::IsLetterDown('a') && m_FocusPanel != Panel::Browser && !m_VisibleEntities.empty())
	{
		// Select all (the entities the hierarchy shows).
		m_SelectionSet = m_VisibleEntities;
		m_Selected = m_SelectionPrimary = m_Scene.FindEntityByUUID(m_VisibleEntities.front());
	}
	if (!typing && !ctrl && !gameKeys && Input::IsLetterDown('f') && ShowsSceneView()) shift ? FrameAll() : FocusSelected();
	if (!typing && !gameKeys && Input::IsKeyDown(Key::Delete) && m_FocusPanel != Panel::Browser) DeleteSelected();
	if (!typing && Input::IsKeyDown(Key::D7) && (Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl))) m_ShowProfiler = !m_ShowProfiler;
	if (!typing && !gameKeys && Input::IsKeyDown(Key::End) && ShowsSceneView()) DropToFloor();
	// Numpad views (as in Blender): 7 top, 1 front, 3 right (Ctrl: the opposite side), 5 perspective / orthographic.
	if (!typing && !gameKeys && ShowsSceneView())
	{
		const float flip = ctrl ? 3.14159265f : 0.0f;
		if (Input::IsKeyDown(Key::KP7)) { m_EditorCamera.SetView(m_EditorCamera.Yaw, ctrl ? -1.5707f : 1.5707f); m_EditorCamera.Orthographic = true; }
		if (Input::IsKeyDown(Key::KP1)) { m_EditorCamera.SetView(0.0f + flip, 0.0f); m_EditorCamera.Orthographic = true; }
		if (Input::IsKeyDown(Key::KP3)) { m_EditorCamera.SetView(1.5707963f + flip, 0.0f); m_EditorCamera.Orthographic = true; }
		if (Input::IsKeyDown(Key::KP5)) m_EditorCamera.Orthographic = !m_EditorCamera.Orthographic;
		// View modes, Unreal's keys: Alt+2 wireframe, 3 unlit, 4 lit, 5 lighting only, 6 light complexity, 7 overdraw.
		const bool alt = Input::IsKeyPressed(Key::LeftAlt) || Input::IsKeyPressed(Key::RightAlt);
		const std::pair<Key, SceneViewMode> keys[] = { { Key::D2, SceneViewMode::Wireframe }, { Key::D3, SceneViewMode::Unlit }, { Key::D4, SceneViewMode::Lit },
			{ Key::D5, SceneViewMode::LightingOnly }, { Key::D6, SceneViewMode::LightComplexity }, { Key::D7, SceneViewMode::Overdraw } };
		for (const auto& [key, mode] : keys) if (alt && Input::IsKeyDown(key)) m_SceneViewMode = mode;
	}

	// A level change asked by a script last frame, before anything runs this frame.
	if (m_StopRequested)
	{
		m_StopRequested = false;
		if (IsPlaying()) Stop();
	}
	if (m_GameSceneRequested)
	{
		m_GameSceneRequested = false;
		if (IsPlaying()) LoadGameScene(m_GameSceneRequest);
	}

	const bool step = IsPlaying() && m_Paused && m_StepFrame;
	m_StepFrame = false;
	if (IsPlaying() && (!m_Paused || step))
	{
		// One frame at 60 Hz when stepping, whatever the real frame time.
		if (step) dt = Timestep(1.0f / 60.0f);
		// Animations, physics (fixed steps) and its contact events, then the scripts' OnUpdate.
		m_Runtime.Simulate(m_Scene, m_Scripts, dt);
	}
	else
	{
		// Scripts don't run, but live coding keeps compiling and swapping the module.
		m_Scripts.UpdateModule(m_Scene);
		m_Scene.FlushDestroyed();   // deletions from the editor
		if (!IsPlaying())
		{
			CaptureHistoryWhenIdle(dt);
		}
	}
	UpdateAudio();
	SyncMaterials(dt);
	// Particles move in edit mode too (a live preview, like Unity's), not while the game is paused.
	if (!(IsPlaying() && m_Paused) || step) m_Runtime.UpdateParticles(m_Scene, dt);

	// The editor camera moves whenever the viewport shows the scene view (also while playing).
	if (ShowsSceneView() && !gameKeys)
	{
		m_EditorCamera.Update(app.IsUIUsingMouse(), dt, typing);
	}

	// Terrain brush (a sculpting tool picked on the selected terrain): the mouse paints, no gizmo.
	bool gizmoUsed = UpdateTerrainBrush(dt);
	if (!gizmoUsed && !UsesTerrainTool() && ShowsSceneView() && !gameKeys)
	{
		// W / E / R pick the tool, except while flying (right mouse + W A S D Q E).
		if (!typing && !ctrl && !Input::IsMouseButtonPressed(MouseButton::Right))
		{
			if (Input::IsLetterDown('w')) m_Gizmo.Mode = GizmoMode::Translate;
			if (Input::IsLetterDown('e')) m_Gizmo.Mode = GizmoMode::Rotate;
			if (Input::IsLetterDown('r')) m_Gizmo.Mode = GizmoMode::Scale;
			if (Input::IsLetterDown('x')) m_Gizmo.LocalSpace = !m_Gizmo.LocalSpace;   // like Unity's X
			if (Input::IsLetterDown('z')) m_PivotCenter = !m_PivotCenter;             // like Unity's Z
		}

		// Ctrl while dragging: snap (0.5 m, 15 degrees).
		const bool snap = ctrl != m_SnapAlways;   // Ctrl inverts the toolbar's snap setting
		m_Gizmo.SnapTranslate = snap ? m_SnapMove : 0.0f;
		m_Gizmo.SnapRotate = snap ? glm::radians(m_SnapRotate) : 0.0f;

		// A drag keeps going over UI windows; a new one only starts in the 3D view.
		const bool held = Input::IsMouseButtonPressed(MouseButton::Left) && (m_Gizmo.IsDragging() || !app.IsUIUsingMouse());
		Ray ray;
		if (GetMouseRay(ray))
		{
			if (UsesCenterGizmo())
			{
				// The group's gizmo at the centre: its pivot's change moves / turns / scales them all.
				if (!m_Gizmo.IsDragging()) PlaceGizmoProxy();
				const glm::mat4 before = m_GizmoScene.GetWorldMatrix(m_GizmoProxy);
				gizmoUsed = m_Gizmo.Update(m_GizmoScene, m_GizmoProxy, ray, m_EditorCamera.GetPosition(), held);
				const glm::mat4 after = m_GizmoScene.GetWorldMatrix(m_GizmoProxy);
				if (after != before) ApplyGroupTransform(before, after, true);
			}
			else
			{
				const glm::mat4 before = m_Selected ? m_Scene.GetWorldMatrix(m_Selected) : glm::mat4(1.0f);
				gizmoUsed = m_Gizmo.Update(m_Scene, m_Selected, ray, m_EditorCamera.GetPosition(), held);
				if (m_Selected && m_SelectionSet.size() > 1 && m_Gizmo.IsDragging())
				{
					const glm::mat4 after = m_Scene.GetWorldMatrix(m_Selected);
					if (after != before) ApplyGroupTransform(before, after);
				}
			}
		}
	}

	// Click in the 3D view: select what is under the cursor.
	const bool alt = Input::IsKeyPressed(Key::LeftAlt) || Input::IsKeyPressed(Key::RightAlt);   // Alt + left: orbit
	const bool pressedInView = !gizmoUsed && !alt && m_Docked && ShowsSceneView() && !app.IsUIUsingMouse() && Input::IsMouseButtonDown(MouseButton::Left);
	UpdateMarquee(pressedInView);
	if (!gizmoUsed && !alt && !app.IsUIUsingMouse() && Input::IsMouseButtonDown(MouseButton::Left))
	{
		Ray ray;
		if (m_Docked && IsPlaying() && !ShowsSceneView())
		{
			// A click in the game view gives the game the input (like clicking into Unity's Game view).
			if (GetMouseRay(ray)) SetGameFocus(true);
		}
		else
		{
			PickUnderCursor();
			m_FocusPanel = Panel::Viewport;
		}
	}
	else if (m_Docked && m_GameFocus && app.IsUIUsingMouse() && Input::IsMouseButtonDown(MouseButton::Left))
	{
		// A click on the editor's panels takes the input back (unless it is in the Game window).
		const float scale = std::max(0.5f, app.GetWindow().GetContentScale());
		const UI::Vec2 mouse = { Input::GetMouseX() / scale, Input::GetMouseY() / scale };
		if (!(m_PlayMode == PlayMode::GameWindow && m_GameRect.Contains(mouse))) SetGameFocus(false);
	}

	if (m_Selected && !m_Selected.IsValid())
	{
		m_Selected = {};
	}
}

void EditorLayer::BakeProbes(bool all)
{
	for (auto [handle, probe] : m_Scene.View<ReflectionProbeComponent>().each())
	{
		Entity entity = m_Scene.Wrap(handle);
		if (!all && entity != m_Selected) continue;
		if (std::find(m_ProbeBakes.begin(), m_ProbeBakes.end(), entity.GetUUID()) == m_ProbeBakes.end()) m_ProbeBakes.push_back(entity.GetUUID());
	}
	if (m_ProbeBakes.empty()) m_SceneStatus = "No reflection probe to bake (Add > Reflection Probe)";
}

void EditorLayer::UpdateProbeBakes()
{
	if (m_ProbeCaptured == 0 || !m_ProbeRenderer) return;
	const uint64 id = m_ProbeCaptured;
	m_ProbeCaptured = 0;
	Entity entity = m_Scene.FindEntityByUUID(id);
	if (!entity || !entity.HasComponent<ReflectionProbeComponent>()) return;
	auto& probe = entity.GetComponent<ReflectionProbeComponent>();
	const auto start = std::chrono::steady_clock::now();
	FloatImage panorama;
	const uint32 width = std::clamp(probe.Resolution * 4, 256u, 2048u);
	if (!m_ProbeRenderer->ReadProbe(panorama, width))
	{
		m_SceneStatus = "Cannot read the probe's captures back";
		return;
	}
	const std::string path = ReflectionProbes::BakedPath(m_Settings.ScenePath, id);
	if (!ReflectionProbes::WriteHdr(path, panorama))
	{
		m_SceneStatus = "Cannot write " + path;
		return;
	}
	probe.Baked = path;
	++probe.Version;
	m_SceneStatus = std::format("{} baked in {} ms ({})", entity.GetName(), std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(), path);
}

void EditorLayer::OnRender(RHICommandList& cmd)
{
	RHIDevice& device = Application::Get().GetDevice();

	SceneRenderSettings settings;
	settings.ClearColor = { m_ClearColor[0], m_ClearColor[1], m_ClearColor[2], 1.0f };
	settings.AntiAliasing = m_AntiAliasing;
	Application::Get().GetRenderQuality().Apply(settings);

	// Previews for the content browser: one per frame, before the scene.
	if (m_Thumbnails && m_Docked) m_Thumbnails->Render(cmd);

	// Docked: the scene goes into a texture the size of the viewport panel (in pixels).
	if (m_Docked)
	{
		IWindow& window = Application::Get().GetWindow();
		const float pixelsPerUnit = window.GetWidth() > 0
			? static_cast<float>(device.GetSwapchainExtent().Width) * std::max(0.5f, window.GetContentScale()) / static_cast<float>(window.GetWidth())
			: 1.0f;
		m_ViewportSize = { static_cast<uint32>(std::max(0.0f, m_ViewportRect.W * pixelsPerUnit)), static_cast<uint32>(std::max(0.0f, m_ViewportRect.H * pixelsPerUnit)) };
	}

	const bool inViewport = m_Docked && m_ViewportSize.Width > 0 && m_ViewportSize.Height > 0;
	const Extent2D size = inViewport ? m_ViewportSize : device.GetSwapchainExtent();

	// Scene view: free editor camera. Game view: the scene's primary camera (driven by scripts).
	if (ShowsSceneView() && size.Width > 0 && size.Height > 0)
	{
		settings.OverrideCamera = true;
		settings.ViewMode = m_SceneViewMode;   // (the scene view only: the game is seen lit)
		settings.View = m_EditorCamera.GetView();
		settings.Projection = m_EditorCamera.GetProjection(static_cast<float>(size.Width) / static_cast<float>(size.Height));
		settings.CameraPosition = m_EditorCamera.GetPosition();
	}

	if (ShowsSceneView())
	{
		DrawEditorOverlay(size.Height > 0 ? static_cast<float>(size.Width) / static_cast<float>(size.Height) : 1.0f);
	}

	// Game window: the game camera into its own texture (the viewport keeps the scene view).
	if (m_Docked && IsPlaying() && m_PlayMode == PlayMode::GameWindow && m_ShowGameWindow && m_GameRenderer && m_GameRect.W > 0.0f)
	{
		IWindow& window = Application::Get().GetWindow();
		const float pixelsPerUnit = window.GetWidth() > 0
			? static_cast<float>(device.GetSwapchainExtent().Width) * std::max(0.5f, window.GetContentScale()) / static_cast<float>(window.GetWidth())
			: 1.0f;
		const Extent2D gameSize = { static_cast<uint32>(m_GameRect.W * pixelsPerUnit), static_cast<uint32>(m_GameRect.H * pixelsPerUnit) };
		if (gameSize.Width > 0 && gameSize.Height > 0)
		{
			if (!m_GameTexture || m_GameTexture->GetWidth() != gameSize.Width || m_GameTexture->GetHeight() != gameSize.Height)
			{
				TextureDesc desc;
				desc.Width = gameSize.Width;
				desc.Height = gameSize.Height;
				desc.Format = device.GetSwapchainFormat();
				desc.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
				desc.DebugName = "Game View";
				m_GameTexture = device.CreateTexture(desc);
			}
			SceneRenderSettings gameSettings;
			gameSettings.ClearColor = settings.ClearColor;
			gameSettings.AntiAliasing = m_AntiAliasing;
			Application::Get().GetRenderQuality().Apply(gameSettings);
			if (m_GameTexture) m_GameRenderer->Render(m_Scene, cmd, m_GameTexture.get(), gameSize, gameSettings);
		}
	}

	if (inViewport)
	{
		EnsureViewport(device);
		// A probe to bake: its six captures this frame, read back at the start of the next one.
		if (!m_ProbeBakes.empty() && m_ProbeCaptured == 0)
		{
			const uint64 id = m_ProbeBakes.front();
			m_ProbeBakes.erase(m_ProbeBakes.begin());
			Entity probe = m_Scene.FindEntityByUUID(id);
			if (probe && probe.HasComponent<ReflectionProbeComponent>())
			{
				if (!m_ProbeRenderer) m_ProbeRenderer = std::make_unique<SceneRenderer>(device, Application::Get().GetShaderLibrary());
				m_ProbeRenderer->CaptureProbe(m_Scene, cmd, m_Scene.GetWorldPosition(probe), probe.GetComponent<ReflectionProbeComponent>().Resolution);
				m_ProbeCaptured = id;
			}
		}
		m_Renderer->Render(m_Scene, cmd, m_Viewport.get(), m_ViewportSize, settings);

		RenderingInfo clear;   // back buffer behind the UI
		clear.Colors[0].Clear = { 0.02f, 0.02f, 0.03f, 1.0f };
		cmd.BeginRendering(clear);
		cmd.EndRendering();
	}
	else
	{
		m_Renderer->Render(m_Scene, cmd, nullptr, device.GetSwapchainExtent(), settings);
	}
}

void EditorLayer::OnUI(UI::Context& ui)
{
	SyncSelection();
	// Selecting an entity (anywhere) brings the inspector back to entities.
	if (m_Selected != m_LastSelected)
	{
		m_LastSelected = m_Selected;
		if (m_Selected) m_InspectAsset = false;
	}
	// Every status message also pops up as a toast in the viewport.
	if (m_SceneStatus != m_LastStatus)
	{
		m_LastStatus = m_SceneStatus;
		if (!m_SceneStatus.empty())
		{
			m_Toasts.push_back({ m_SceneStatus, m_EditorTime });
			if (m_Toasts.size() > 4) m_Toasts.erase(m_Toasts.begin());
		}
	}

	if (m_Docked)
	{
		DrawDockedLayout(ui);
		if (m_Settings.DrawGameUI) m_Settings.DrawGameUI(*this, ui);
		DrawSettingsWindow(ui);
		DrawInputWindow(ui);
		DrawProfilerWindow(ui);
		DrawAnimatorWindow(ui);
		DrawStatsWindow(ui);
		DrawReloadWindow(ui);
		DrawDockTargets(ui);
		return;
	}

	DrawHud(ui, false);
	if (m_Settings.DrawGameUI) m_Settings.DrawGameUI(*this, ui);
	DrawSceneWindow(ui);
	DrawInspectorWindow(ui);
	DrawSettingsWindow(ui);
	DrawInputWindow(ui);
	DrawProfilerWindow(ui);
	DrawAnimatorWindow(ui);
	DrawStatsWindow(ui);
	DrawReloadWindow(ui);
	DrawAssetsWindow(ui);
}

// ------------------------------------------------------------------------------------------------
// Scene building helpers
// ------------------------------------------------------------------------------------------------

Entity EditorLayer::CreateMeshEntity(const std::string& name, const std::string& mesh, const glm::vec3& position, const glm::vec4& color, Entity parent)
{
	Entity e = m_Scene.CreateEntity(name, parent);
	e.GetTransform().Position = position;
	auto& renderer = e.AddComponent<MeshRendererComponent>();
	renderer.MeshAsset = m_Assets->GetMeshes().Get(mesh);
	renderer.Color = color;
	return e;
}

Entity EditorLayer::ImportModel(const std::string& path, const glm::vec3& position)
{
	Ref<Model> model = m_Assets->LoadModel(path);
	if (!model)
	{
		m_SceneStatus = "Cannot import " + path + " (see the log)";
		return {};
	}
	Entity root = InstantiateModel(m_Scene, *model);
	root.GetTransform().Position = position;
	m_Selected = root;
	return root;
}

Entity EditorLayer::InstantiatePrefab(const std::string& path, const glm::vec3& position, Entity parent)
{
	Entity root = m_Prefabs.Instantiate(m_Scene, path, position, parent);
	if (!root)
	{
		m_SceneStatus = "Cannot place " + path + " (see the log)";
		return {};
	}
	m_Selected = root;
	return root;
}

bool EditorLayer::SavePrefab(Entity root, const std::string& path)
{
	std::string error;
	const bool ok = root.IsValid() && m_Prefabs.Save(m_Scene, root, path, &error);
	if (ok && m_Thumbnails) m_Thumbnails->Invalidate(path);
	if (ok) root.SetComponent<PrefabInstanceComponent>(path);   // it is now a copy of the prefab (like Unity)
	if (ok) m_PrefabData.erase(path);
	m_BrowserValid = false;
	m_SceneStatus = ok ? "Prefab saved: " + path : "Prefab not saved: " + (root.IsValid() ? error : std::string("nothing selected"));
	if (!ok) CLOG_ERROR("[Editor] {}", m_SceneStatus);
	m_AssetListValid = false;
	return ok;
}

// ------------------------------------------------------------------------------------------------
// Save / load (Scenes:// maps to Content/Assets/Scenes in development builds)
// ------------------------------------------------------------------------------------------------

std::filesystem::path EditorLayer::GetSceneFile() const
{
	if (auto path = FileSystem::VirtualFileSystem::Instance().ResolveWritePath(FileSystem::Path(m_Settings.ScenePath)))
	{
		return std::filesystem::path(path->String());
	}
	// The scene's folder is not mounted: next to the executable, under the path after "://".
	const size_t root = m_Settings.ScenePath.find("://");
	const std::string relative = root == std::string::npos ? m_Settings.ScenePath : m_Settings.ScenePath.substr(root + 3);
	return std::filesystem::path(Platform::GetExecutableDirectory().String()) / "Assets" / "Scenes" / relative;
}

// One layout per application ("TNgine Sandbox" -> TNgine_Sandbox.layout), next to the executable.
std::filesystem::path EditorLayer::GetLayoutFile() const
{
	std::string name = Application::Get().GetSpecification().Name;
	for (char& c : name)
	{
		if (!std::isalnum(static_cast<unsigned char>(c))) c = '_';
	}
	return std::filesystem::path(Platform::GetExecutableDirectory().String()) / (name + ".layout");
}

SceneSerializerContext EditorLayer::GetSerializerContext() const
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

// Play / Stop: Play snapshots the scene in memory and runs the scripts; Stop throws the
// simulated state away and restores the snapshot (same UUIDs, so the selection survives).
void EditorLayer::Play()
{
	if (m_Playing) return;

	CaptureNamed();   // pending edits become an undo step
	m_EditSnapshot = m_History.GetCurrent();
	m_GameScenePath = m_Settings.ScenePath;
	m_GameSceneRequested = false;
	PreviewSound({});
	m_Runtime.Begin(m_Scene, Application::Get().GetAudio());   // effects and animations from the start, no sounds
	m_Playing = true;
	m_Paused = false;

	m_MaximizedBeforePlay = m_ViewportMaximized;
	switch (m_PlayMode)
	{
	case PlayMode::InViewport: m_ViewMode = ViewMode::Game; break;
	case PlayMode::Maximized: m_ViewMode = ViewMode::Game; m_ViewportMaximized = true; break;
	case PlayMode::GameWindow: m_ShowGameWindow = true; break;
	}
	SetGameFocus(m_FocusOnPlay || !m_Docked);
}

void EditorLayer::SetGameFocus(bool focus)
{
	m_GameFocus = focus && m_Playing;
}

void EditorLayer::Stop()
{
	if (!m_Playing) return;

	const uint64 selected = m_Selected ? m_Selected.GetUUID() : 0;

	std::string error;
	m_Runtime.End(m_Scene, Application::Get().GetAudio());   // the game's sounds end with it
	if (!SceneSerializer::Load(m_Scene, m_EditSnapshot, GetSerializerContext(), &error))
	{
		CLOG_ERROR("[Editor] cannot restore the scene: {}", error);
	}
	m_EditSnapshot = {};
	m_Playing = false;
	m_Paused = false;
	m_Selected = selected ? m_Scene.FindEntityByUUID(selected) : Entity();

	m_GameFocus = false;
	m_ViewMode = ViewMode::Scene;
	m_ViewportMaximized = m_MaximizedBeforePlay;
	m_ShowGameWindow = false;
}

void EditorLayer::DiscardPlay()
{
	m_EditSnapshot = {};
	m_Playing = false;
	m_Paused = false;
	m_GameFocus = false;
	m_ViewMode = ViewMode::Scene;
	m_ShowGameWindow = false;
}

bool EditorLayer::SaveScene()
{
	// What is saved is the edited scene, never a simulated state.
	if (m_Playing)
	{
		m_SceneStatus = "Stop playing to save";
		return false;
	}

	std::string error;
	const std::filesystem::path file = GetSceneFile();
	const bool ok = SceneSerializer::SaveToFile(m_Scene, file, GetSerializerContext(), &error);
	m_SceneStatus = ok ? "Saved " + file.filename().string() : "Save failed: " + error;
	if (!ok) CLOG_ERROR("[Editor] {}", m_SceneStatus);
	if (ok)
	{
		CaptureNamed();
		m_SavedState = m_History.GetCurrent();
		m_Dirty = false;
		if (m_Thumbnails) m_Thumbnails->Invalidate(m_Settings.ScenePath);
		m_BrowserValid = false;
	}
	return ok;
}

bool EditorLayer::LoadScene()
{
	const std::filesystem::path file = GetSceneFile();
	if (!std::filesystem::exists(file))
	{
		m_SceneStatus = "No saved scene";
		return false;
	}

	DiscardPlay();

	std::string error;
	const bool ok = SceneSerializer::LoadFromFile(m_Scene, file, GetSerializerContext(), &error);
	m_SceneStatus = ok ? "Loaded " + file.filename().string() : "Load failed: " + error;
	if (!ok) CLOG_ERROR("[Editor] {}", m_SceneStatus);
	m_Selected = ok && !m_Settings.SelectOnLoad.empty() ? m_Scene.FindEntityByName(m_Settings.SelectOnLoad) : Entity();
	if (ok) ResetHistory();   // a freshly opened file starts a new history
	return ok;
}

void EditorLayer::ResetScene()
{
	DiscardPlay();
	m_Scene.Clear();
	m_Scene.SetName(m_Settings.SceneName);
	m_Selected = {};
	if (m_Settings.BuildDefaultScene)
	{
		m_Settings.BuildDefaultScene(*this);
	}
	else
	{
		BuildStarterScene();
	}
	m_SceneStatus = "Default scene";
}

// ------------------------------------------------------------------------------------------------
// Undo / redo (edit mode): whole-scene snapshots, captured once an edit is finished
// ------------------------------------------------------------------------------------------------

void EditorLayer::ResetHistory()
{
	m_HistoryNames.clear();
	m_RedoNames.clear();
	m_History.Reset(SceneSerializer::Save(m_Scene, GetSerializerContext()));
	m_SavedState = m_History.GetCurrent();
	m_Dirty = false;
}

void EditorLayer::CaptureHistoryWhenIdle(float dt)
{
	// A drag or a text edit in progress is not a step yet: wait until it ends.
	Application& app = Application::Get();
	if (Input::IsMouseButtonPressed(MouseButton::Left) || app.IsUIUsingKeyboard())
	{
		return;
	}

	// A few checks per second are plenty (a snapshot costs a scene serialization).
	m_HistoryTimer += dt;
	if (m_HistoryTimer < 0.25f)
	{
		return;
	}
	m_HistoryTimer = 0.0f;

	CaptureNamed();
	m_Dirty = m_History.GetCurrent() != m_SavedState;
}

bool EditorLayer::CaptureNamed()
{
	// The step's name comes from what changed (cheap enough: it runs a few times per second at most).
	SceneSerializer::Json now = SceneSerializer::Save(m_Scene, GetSerializerContext());
	const std::string name = now != m_History.GetCurrent() ? SceneHistory::Describe(m_History.GetCurrent(), now) : std::string();
	const size_t undoBefore = m_History.GetUndoCount();
	if (!m_History.Capture(std::move(now)))
	{
		return false;
	}
	m_RedoNames.clear();
	if (m_History.GetUndoCount() <= undoBefore && !m_HistoryNames.empty()) m_HistoryNames.erase(m_HistoryNames.begin());   // oldest dropped
	m_HistoryNames.push_back(name);
	return true;
}

void EditorLayer::ApplyHistory(bool redo)
{
	if (IsPlaying())
	{
		m_SceneStatus = "Undo / redo works in edit mode";
		return;
	}

	// Record what changed since the last check first, so it can be undone too.
	CaptureNamed();

	SceneSerializer::Json state;
	if (!(redo ? m_History.Redo(state) : m_History.Undo(state)))
	{
		return;
	}
	if (redo && !m_RedoNames.empty())
	{
		m_HistoryNames.push_back(m_RedoNames.front());
		m_RedoNames.erase(m_RedoNames.begin());
	}
	else if (!redo && !m_HistoryNames.empty())
	{
		m_RedoNames.insert(m_RedoNames.begin(), m_HistoryNames.back());
		m_HistoryNames.pop_back();
	}

	const uint64 selected = m_Selected ? m_Selected.GetUUID() : 0;
	SceneSerializer::Load(m_Scene, state, GetSerializerContext());
	m_Selected = selected ? m_Scene.FindEntityByUUID(selected) : Entity();
	m_Dirty = m_History.GetCurrent() != m_SavedState;
	m_HistoryTimer = 0.0f;
}

// ------------------------------------------------------------------------------------------------
// Viewport tools: picking and overlay lines
// ------------------------------------------------------------------------------------------------

// Camera the main view renders from this frame (editor camera, or the scene's primary camera).
void EditorLayer::GetViewCamera(float aspect, glm::mat4& view, glm::mat4& projection)
{
	if (ShowsSceneView())
	{
		view = m_EditorCamera.GetView();
		projection = m_EditorCamera.GetProjection(aspect);
	}
	else if (Entity camera = m_Scene.GetPrimaryCamera())
	{
		const CameraComponent& cc = camera.GetComponent<CameraComponent>();
		view = glm::inverse(m_Scene.GetWorldMatrix(camera));
		projection = glm::perspective(cc.FovY, aspect, cc.Near, cc.Far);
	}
	else
	{
		view = glm::lookAt(glm::vec3(0.0f, 2.0f, 6.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));   // SceneRenderer fallback
		projection = glm::perspective(glm::radians(60.0f), aspect, 0.1f, 500.0f);
	}
}

// Ray under the mouse cursor, from the camera the main view renders with.
bool EditorLayer::GetMouseRay(Ray& ray)
{
	IWindow& window = Application::Get().GetWindow();
	if (m_Docked)
	{
		// Cursor in UI units, relative to the viewport panel.
		const float scale = std::max(0.5f, window.GetContentScale());
		const glm::vec2 mouse(Input::GetMouseX() / scale - m_ViewportRect.X, Input::GetMouseY() / scale - m_ViewportRect.Y);
		const glm::vec2 size(m_ViewportRect.W, m_ViewportRect.H);
		if (size.x <= 0.0f || size.y <= 0.0f || mouse.x < 0.0f || mouse.y < 0.0f || mouse.x >= size.x || mouse.y >= size.y)
		{
			return false;
		}
		glm::mat4 view, projection;
		GetViewCamera(size.x / size.y, view, projection);
		ray = ScreenPointToRay(mouse, size, view, projection);
		return true;
	}

	const glm::vec2 viewport(static_cast<float>(window.GetWidth()), static_cast<float>(window.GetHeight()));   // cursor units
	if (viewport.x <= 0.0f || viewport.y <= 0.0f)
	{
		return false;
	}

	glm::mat4 view, projection;
	GetViewCamera(viewport.x / viewport.y, view, projection);
	ray = ScreenPointToRay({ Input::GetMouseX(), Input::GetMouseY() }, viewport, view, projection);
	return true;
}

void EditorLayer::PickUnderCursor()
{
	Ray ray;
	if (!GetMouseRay(ray))
	{
		return;
	}
	// Children are picked directly; clicking empty sky clears the selection (Ctrl: adds / removes).
	const bool ctrl = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
	const Entity hit = PickEntity(m_Scene, ray).Hit;
	if (ctrl && !hit) return;
	ClickSelect(hit, ctrl, false);
}

bool EditorLayer::UpdateTerrainBrush(float dt)
{
	m_BrushVisible = false;
	Application& app = Application::Get();
	auto* terrain = m_Selected ? m_Selected.TryGetComponent<TerrainComponent>() : nullptr;
	if (m_TerrainTool == TerrainTool::None || !terrain || IsPlaying() || !ShowsSceneView() || m_SelectionSet.size() > 1)
	{
		m_Sculpting = false;
		return false;
	}
	const bool held = Input::IsMouseButtonPressed(MouseButton::Left);
	if (!held) m_Sculpting = false;
	if (Input::IsKeyDown(Key::Escape)) { m_TerrainTool = TerrainTool::None; return false; }

	// The brush is where the mouse ray meets this terrain (the stroke goes on over the panels).
	Ray ray;
	if ((app.IsUIUsingMouse() && !m_Sculpting) || !GetMouseRay(ray)) return m_Sculpting;
	const glm::mat4 world = m_Scene.GetWorldMatrix(m_Selected);
	glm::mat3 axes;
	for (int i = 0; i < 3; ++i) axes[i] = glm::normalize(glm::vec3(world[i]));
	const glm::vec3 origin(world[3]);
	const glm::mat3 toLocal = glm::transpose(axes);
	float distance = 0.0f;
	glm::vec3 normal;
	if (!Terrain::Raycast(*terrain, toLocal * (ray.Origin - origin), toLocal * glm::normalize(ray.Direction), 10000.0f, distance, normal)) return m_Sculpting;
	m_BrushPoint = ray.Origin + glm::normalize(ray.Direction) * distance;
	m_BrushVisible = true;
	const glm::vec3 local = toLocal * (m_BrushPoint - origin);

	if (held && (m_Sculpting || Input::IsMouseButtonDown(MouseButton::Left)))
	{
		if (!m_Sculpting) m_FlattenTo = local.y;   // Flatten keeps the height the stroke starts at
		m_Sculpting = true;
		// Shift inverts Raise / Lower (like Unity's terrain tools).
		const bool shift = Input::IsKeyPressed(Key::LeftShift) || Input::IsKeyPressed(Key::RightShift);
		if (m_TerrainTool == TerrainTool::Paint)
		{
			Terrain::Paint(*terrain, { local.x, local.z }, m_BrushRadius, m_BrushStrength, shift ? -1 : m_PaintLayer, std::min(dt, 0.05f));
			return true;
		}
		Terrain::Brush brush = Terrain::Brush::Raise;
		switch (m_TerrainTool)
		{
		case TerrainTool::Raise: brush = shift ? Terrain::Brush::Lower : Terrain::Brush::Raise; break;
		case TerrainTool::Lower: brush = shift ? Terrain::Brush::Raise : Terrain::Brush::Lower; break;
		case TerrainTool::Smooth: brush = Terrain::Brush::Smooth; break;
		case TerrainTool::Flatten: brush = Terrain::Brush::Flatten; break;
		default: break;
		}
		Terrain::Sculpt(*terrain, { local.x, local.z }, m_BrushRadius, m_BrushStrength, brush, std::min(dt, 0.05f), m_FlattenTo);
	}
	return true;   // over the terrain: clicks paint instead of selecting
}

void EditorLayer::DrawEditorOverlay(float aspect)
{
	// The selected water's edges.
	if (!IsPlaying() && m_Selected && m_Selected.HasComponent<WaterComponent>())
	{
		glm::vec3 corners[4];
		Water::Corners(m_Scene, m_Selected, corners);
		for (int i = 0; i < 4; ++i) m_Renderer->DrawLine(corners[i], corners[(i + 1) % 4], { 1.0f, 0.65f, 0.2f, 1.0f });
	}

	// The terrain brush: a ring lying on the surface.
	if (m_BrushVisible && m_Selected && m_Selected.HasComponent<TerrainComponent>())
	{
		const auto& terrain = m_Selected.GetComponent<TerrainComponent>();
		const glm::mat4 world = m_Scene.GetWorldMatrix(m_Selected);
		glm::mat3 axes;
		for (int i = 0; i < 3; ++i) axes[i] = glm::normalize(glm::vec3(world[i]));
		const glm::vec3 origin(world[3]);
		const glm::vec3 center = glm::transpose(axes) * (m_BrushPoint - origin);
		const glm::vec4 color = m_Sculpting ? glm::vec4(1.0f, 0.75f, 0.3f, 1.0f) : glm::vec4(0.4f, 0.8f, 1.0f, 0.9f);
		for (float ring : { 1.0f, 0.5f })
		{
			glm::vec3 previous(0.0f);
			const int segments = 48;
			for (int i = 0; i <= segments; ++i)
			{
				const float a = 6.2831853f * float(i) / float(segments);
				glm::vec3 p(center.x + std::cos(a) * m_BrushRadius * ring, 0.0f, center.z + std::sin(a) * m_BrushRadius * ring);
				float h = center.y;
				glm::vec3 n;
				Terrain::Sample(terrain, p.x, p.z, h, n);
				p.y = h + 0.05f;
				const glm::vec3 worldPoint = origin + axes * p;
				if (i > 0) m_Renderer->DrawLine(previous, worldPoint, ring < 1.0f ? color * glm::vec4(1, 1, 1, 0.5f) : color);
				previous = worldPoint;
			}
		}
	}

	if (!IsPlaying())
	{
		// Grid around the point the editor camera looks at, just above y = 0 (no z-fighting with the ground).
		if (m_ShowGrid)
		{
			const glm::vec3 center(m_EditorCamera.Target.x, 0.01f, m_EditorCamera.Target.z);
			m_Renderer->DrawGrid(center, m_GridExtent, m_GridStep, { 0.85f, 0.88f, 0.95f, 0.35f });
		}

		// Invisible objects (cameras, lights) get a dimmed symbol so they can be seen and clicked.
		const glm::vec4 dim(0.95f, 0.95f, 0.75f, 0.55f);
		auto drawSymbol = [&](entt::entity handle)
		{
			Entity entity = m_Scene.Wrap(handle);
			if (entity != m_Selected && m_Scene.IsActive(entity)) m_Renderer->DrawEntityShape(m_Scene, entity, dim, aspect);
		};
		for (auto [handle, camera] : m_Scene.View<CameraComponent>().each()) drawSymbol(handle);
		for (auto [handle, light] : m_Scene.View<DirectionalLightComponent>().each()) drawSymbol(handle);
		for (auto [handle, light] : m_Scene.View<PointLightComponent>().each()) drawSymbol(handle);
		for (auto [handle, light] : m_Scene.View<SpotLightComponent>().each()) drawSymbol(handle);
		for (auto [handle, probe] : m_Scene.View<ReflectionProbeComponent>().each()) drawSymbol(handle);
	}

	// Colliders in green (triggers in blue): the selection's, or all of them (Settings).
	auto drawColliders = [&](Entity entity)
	{
		for (const Physics::Shape& shape : Physics::GetShapes(m_Scene, entity))
		{
			const glm::vec4 color = shape.IsTrigger ? glm::vec4(0.35f, 0.75f, 1.0f, 0.9f) : glm::vec4(0.35f, 1.0f, 0.45f, 0.9f);
			if (shape.Type == Physics::Shape::Kind::Terrain) continue;   // its mesh is its shape
			if (shape.Type == Physics::Shape::Kind::Mesh)
			{
				if (const auto* renderer = entity.TryGetComponent<MeshRendererComponent>(); renderer && renderer->MeshAsset) m_Renderer->DrawMeshOutline(m_Scene.GetWorldMatrix(entity), *renderer->MeshAsset, color);
				continue;
			}
			if (shape.Type == Physics::Shape::Kind::Convex && shape.Hull)
			{
				for (const ConvexHull::Edge& edge : shape.Hull->Edges)
				{
					m_Renderer->DrawLine(shape.Center + shape.Axes * (shape.Hull->Points[edge.A] * shape.Scale), shape.Center + shape.Axes * (shape.Hull->Points[edge.B] * shape.Scale), color);
				}
				continue;
			}
			if (shape.Type == Physics::Shape::Kind::Foliage)
			{
				// The solid plants near the camera: a ring at each end and a line.
				const glm::mat4 world = m_Scene.GetWorldMatrix(entity);
				glm::mat3 axes;
				for (int i = 0; i < 3; ++i) axes[i] = glm::normalize(glm::vec3(world[i]));
				for (const FoliageColliders::Capsule& capsule : shape.Foliage->Capsules)
				{
					const glm::vec3 a = glm::vec3(world[3]) + axes * capsule.A, b = glm::vec3(world[3]) + axes * capsule.B;
					if (glm::length(a - m_EditorCamera.GetPosition()) > 60.0f) continue;
					m_Renderer->DrawCircle(a, axes[0], axes[2], capsule.Radius, color);
					m_Renderer->DrawCircle(b, axes[0], axes[2], capsule.Radius, color);
					m_Renderer->DrawLine(a, b, color);
				}
				continue;
			}
			if (shape.Type == Physics::Shape::Kind::Box)
			{
				const glm::mat4 transform = glm::translate(glm::mat4(1.0f), shape.Center) * glm::mat4(shape.Axes);
				m_Renderer->DrawBox(transform, -shape.HalfExtents, shape.HalfExtents, color);
			}
			else if (shape.Type == Physics::Shape::Kind::Capsule)
			{
				// Two rings at the ends of the body, four lines, and the round ends.
				const glm::vec3 a = shape.SegmentA(), b = shape.SegmentB();
				const glm::vec3 x = shape.Axes[0], y = shape.Axes[1], z = shape.Axes[2];
				m_Renderer->DrawCircle(a, x, z, shape.Radius, color);
				m_Renderer->DrawCircle(b, x, z, shape.Radius, color);
				for (const glm::vec3& side : { x, -x, z, -z }) m_Renderer->DrawLine(a + side * shape.Radius, b + side * shape.Radius, color);
				for (const glm::vec3& end : { a, b })
				{
					m_Renderer->DrawCircle(end, x, y, shape.Radius, color);
					m_Renderer->DrawCircle(end, z, y, shape.Radius, color);
				}
			}
			else
			{
				m_Renderer->DrawCircle(shape.Center, shape.Axes[0], shape.Axes[1], shape.Radius, color);
				m_Renderer->DrawCircle(shape.Center, shape.Axes[1], shape.Axes[2], shape.Radius, color);
				m_Renderer->DrawCircle(shape.Center, shape.Axes[2], shape.Axes[0], shape.Radius, color);
			}
		}
	};
	if (m_ShowColliders)
	{
		for (auto handle : m_Scene.View<BoxColliderComponent>()) if (m_Scene.IsActive(m_Scene.Wrap(handle))) drawColliders(m_Scene.Wrap(handle));
		for (auto handle : m_Scene.View<SphereColliderComponent>())
		{
			if (!m_Scene.GetRegistry().all_of<BoxColliderComponent>(handle) && m_Scene.IsActive(m_Scene.Wrap(handle))) drawColliders(m_Scene.Wrap(handle));
		}
		for (auto handle : m_Scene.View<CapsuleColliderComponent>())
		{
			if (!m_Scene.GetRegistry().any_of<BoxColliderComponent, SphereColliderComponent>(handle) && m_Scene.IsActive(m_Scene.Wrap(handle))) drawColliders(m_Scene.Wrap(handle));
		}
		for (auto handle : m_Scene.View<MeshColliderComponent>())
		{
			if (!m_Scene.GetRegistry().any_of<BoxColliderComponent, SphereColliderComponent, CapsuleColliderComponent, CharacterControllerComponent>(handle) && m_Scene.IsActive(m_Scene.Wrap(handle))) drawColliders(m_Scene.Wrap(handle));
		}
		for (auto handle : m_Scene.View<CharacterControllerComponent>())
		{
			if (!m_Scene.GetRegistry().any_of<BoxColliderComponent, SphereColliderComponent, CapsuleColliderComponent>(handle) && m_Scene.IsActive(m_Scene.Wrap(handle))) drawColliders(m_Scene.Wrap(handle));
		}
	}
	else
	{
		for (const Entity& entity : GetSelection()) drawColliders(entity);
	}
	// Joints: a line from this entity's anchor to the other end (every joint: they are easy to lose).
	for (auto [handle, joint] : m_Scene.View<JointComponent>().each())
	{
		Entity entity = m_Scene.Wrap(handle);
		if (!m_Scene.IsActive(entity)) continue;
		const glm::vec3 a(m_Scene.GetWorldMatrix(entity) * glm::vec4(joint.Anchor, 1.0f));
		Entity other = joint.Connected ? m_Scene.FindEntityByUUID(joint.Connected) : Entity();
		glm::vec3 b;
		if (joint.AutoConfigure && !IsPlaying() && (joint.Type == JointComponent::Kind::Ball || joint.Type == JointComponent::Kind::Hinge || joint.Type == JointComponent::Kind::Slider)) b = other ? m_Scene.GetWorldPosition(other) : a;
		else b = other ? glm::vec3(m_Scene.GetWorldMatrix(other) * glm::vec4(joint.ConnectedAnchor, 1.0f)) : joint.ConnectedAnchor;
		const glm::vec4 color = IsSelected(entity) ? glm::vec4(1.0f, 0.85f, 0.3f, 1.0f) : glm::vec4(0.85f, 0.75f, 0.45f, 0.6f);
		m_Renderer->DrawLine(a, b, color);
		m_Renderer->DrawCircle(a, { 1, 0, 0 }, { 0, 0, 1 }, 0.06f, color, 10);
		m_Renderer->DrawCircle(b, { 1, 0, 0 }, { 0, 0, 1 }, 0.06f, color, 10);
		if (joint.Type == JointComponent::Kind::Hinge && glm::length(joint.Axis) > 1e-6f)
		{
			// The axis through the anchor, and a ring around it (the way it turns).
			const glm::vec3 axis = glm::normalize(glm::mat3(m_Scene.GetWorldMatrix(entity)) * joint.Axis);
			const glm::vec3 side = glm::normalize(std::abs(axis.y) < 0.9f ? glm::cross(axis, glm::vec3(0, 1, 0)) : glm::cross(axis, glm::vec3(1, 0, 0)));
			m_Renderer->DrawLine(a - axis * 0.5f, a + axis * 0.5f, color);
			m_Renderer->DrawCircle(a, side, glm::cross(axis, side), 0.25f, color, 20);
		}
		if (joint.Type == JointComponent::Kind::Slider && glm::length(joint.Axis) > 1e-6f)
		{
			// The rail: its limits when set (from where it stands now), otherwise a short track.
			const glm::vec3 axis = glm::normalize(glm::mat3(m_Scene.GetWorldMatrix(entity)) * joint.Axis);
			const float now = IsPlaying() ? joint.Position : 0.0f;
			const float lower = joint.UseLimits ? std::min(joint.LowerDistance, joint.UpperDistance) - now : -1.0f;
			const float upper = joint.UseLimits ? std::max(joint.LowerDistance, joint.UpperDistance) - now : 1.0f;
			const glm::vec3 side = glm::normalize(std::abs(axis.y) < 0.9f ? glm::cross(axis, glm::vec3(0, 1, 0)) : glm::cross(axis, glm::vec3(1, 0, 0)));
			m_Renderer->DrawLine(a + axis * lower, a + axis * upper, color);
			m_Renderer->DrawLine(a + axis * lower - side * 0.12f, a + axis * lower + side * 0.12f, color);
			m_Renderer->DrawLine(a + axis * upper - side * 0.12f, a + axis * upper + side * 0.12f, color);
		}
	}

	// Navigation: the walkable cells (re-baked every couple of seconds in edit mode), agents' paths.
	if (m_ShowNavigation)
	{
		m_NavPreviewAge += 1.0f / 60.0f;
		if (!IsPlaying() && m_NavPreviewAge > 2.0f)
		{
			Navigation::BakeSettings settings;
			for (auto [handle, agent] : m_Scene.View<NavAgentComponent>().each())
			{
				if (const auto* controller = m_Scene.Wrap(handle).TryGetComponent<CharacterControllerComponent>())
				{
					settings.AgentRadius = controller->Radius;
					settings.AgentHeight = controller->Height;
					settings.MaxSlope = controller->SlopeLimit;
					settings.StepHeight = controller->StepOffset;
				}
				break;
			}
			m_NavPreview = Navigation::Bake(m_Scene, settings);
			m_NavPreviewAge = 0.0f;
		}
		const Navigation::NavGrid& grid = IsPlaying() && m_Runtime.GetNavigation().IsValid() ? m_Runtime.GetNavigation() : m_NavPreview;
		const glm::vec4 walkable(0.3f, 0.95f, 0.55f, 0.55f);
		const float half = grid.Settings.CellSize * 0.35f;
		for (int z = 0; z < grid.Depth; ++z)
		{
			for (int x = 0; x < grid.Width; ++x)
			{
				if (!grid.IsWalkable(x, z)) continue;
				const glm::vec3 c = grid.CellCenter(x, z) + glm::vec3(0.0f, 0.03f, 0.0f);
				m_Renderer->DrawLine(c - glm::vec3(half, 0, 0), c + glm::vec3(half, 0, 0), walkable);
				m_Renderer->DrawLine(c - glm::vec3(0, 0, half), c + glm::vec3(0, 0, half), walkable);
			}
		}
		if (IsPlaying())
		{
			for (auto [handle, agent] : m_Scene.View<NavAgentComponent>().each())
			{
				for (size_t i = 1; i < agent.Path.size(); ++i)
				{
					m_Renderer->DrawLine(agent.Path[i - 1] + glm::vec3(0, 0.1f, 0), agent.Path[i] + glm::vec3(0, 0.1f, 0), glm::vec4(1.0f, 0.85f, 0.2f, 1.0f));
				}
			}
		}
	}

	// Splines: every curve (brighter when selected, its points marked); radial forces: their reach.
	for (auto [handle, spline] : m_Scene.View<SplineComponent>().each())
	{
		Entity entity = m_Scene.Wrap(handle);
		if (!m_Scene.IsActive(entity)) continue;
		const glm::mat4 world = m_Scene.GetWorldMatrix(entity);
		const bool selected = IsSelected(entity);
		const glm::vec4 color = selected ? glm::vec4(1.0f, 0.85f, 0.3f, 1.0f) : glm::vec4(0.9f, 0.75f, 0.35f, 0.5f);
		const std::vector<glm::vec3> points = Spline::Sample(spline, 16);
		for (size_t i = 1; i < points.size(); ++i) m_Renderer->DrawLine(glm::vec3(world * glm::vec4(points[i - 1], 1.0f)), glm::vec3(world * glm::vec4(points[i], 1.0f)), color);
		if (selected)
		{
			for (const glm::vec3& p : spline.Points) m_Renderer->DrawCircle(glm::vec3(world * glm::vec4(p, 1.0f)), { 1, 0, 0 }, { 0, 0, 1 }, 0.12f, color, 10);
		}
	}
	for (const Entity& entity : GetSelection())
	{
		if (const auto* force = entity.TryGetComponent<RadialForceComponent>())
		{
			const glm::vec3 c = m_Scene.GetWorldPosition(entity);
			const glm::vec4 color(1.0f, 0.4f, 0.3f, 0.8f);
			m_Renderer->DrawCircle(c, { 1, 0, 0 }, { 0, 0, 1 }, force->Radius, color, 40);
			m_Renderer->DrawCircle(c, { 1, 0, 0 }, { 0, 1, 0 }, force->Radius, color, 40);
			m_Renderer->DrawCircle(c, { 0, 1, 0 }, { 0, 0, 1 }, force->Radius, color, 40);
		}
	}

	// Spring arms: the arm and its end; projectiles: where they will fly (selected ones).
	for (const Entity& entity : GetSelection())
	{
		if (const auto* arm = entity.TryGetComponent<SpringArmComponent>())
		{
			const glm::mat4 world = m_Scene.GetWorldMatrix(entity);
			const glm::mat3 axes(glm::normalize(glm::vec3(world[0])), glm::normalize(glm::vec3(world[1])), glm::normalize(glm::vec3(world[2])));
			const glm::vec3 origin = glm::vec3(world[3]) + arm->TargetOffset;
			const glm::vec3 end = origin + axes[2] * arm->TargetArmLength + axes * arm->SocketOffset;
			const glm::vec4 color(0.4f, 0.85f, 1.0f, 0.9f);
			m_Renderer->DrawLine(origin, end, color);
			m_Renderer->DrawCircle(end, axes[0], axes[1], std::max(arm->ProbeSize, 0.05f), color, 14);
		}
		if (const auto* projectile = entity.TryGetComponent<ProjectileMovementComponent>(); projectile && !IsPlaying())
		{
			// The arc it will fly (a second of it), ignoring what it may hit.
			glm::vec3 p = m_Scene.GetWorldPosition(entity);
			glm::vec3 v = glm::normalize(glm::vec3(m_Scene.GetWorldMatrix(entity) * glm::vec4(0, 0, -1, 0))) * projectile->InitialSpeed;
			for (int i = 0; i < 30; ++i)
			{
				const glm::vec3 next = p + v * (1.0f / 30.0f);
				v.y -= 9.81f * projectile->GravityScale / 30.0f;
				m_Renderer->DrawLine(p, next, glm::vec4(1.0f, 0.6f, 0.2f, 0.8f));
				p = next;
			}
		}
	}

	// A selected animation: its path through the keys (dots at the keys).
	for (const Entity& entity : GetSelection())
	{
		const auto* animation = entity.TryGetComponent<AnimationComponent>();
		if (!animation || animation->Keys.empty()) continue;
		const glm::mat4 parent = entity.GetParent() ? m_Scene.GetWorldMatrix(entity.GetParent()) : glm::mat4(1.0f);
		const glm::vec4 color(1.0f, 0.55f, 0.85f, 0.9f);
		glm::vec3 previous(0.0f);
		const float length = Animation::Length(*animation);
		const int steps = std::max(2, static_cast<int>(animation->Keys.size()) * 12);
		for (int i = 0; i <= steps; ++i)
		{
			TransformComponent sampled;
			Animation::Sample(*animation, length * static_cast<float>(i) / static_cast<float>(steps), sampled);
			const glm::vec3 point(parent * glm::vec4(sampled.Position, 1.0f));
			if (i > 0) m_Renderer->DrawLine(previous, point, color);
			previous = point;
		}
		for (const auto& key : animation->Keys)
		{
			const glm::vec3 point(parent * glm::vec4(key.Position, 1.0f));
			m_Renderer->DrawCircle(point, { 1, 0, 0 }, { 0, 0, 1 }, 0.08f, color, 12);
			m_Renderer->DrawCircle(point, { 1, 0, 0 }, { 0, 1, 0 }, 0.08f, color, 12);
		}
	}

	// A selected particle emitter: its cone (where particles leave).
	for (const Entity& entity : GetSelection())
	{
		const auto* emitter = entity.TryGetComponent<ParticleEmitterComponent>();
		if (!emitter) continue;
		const glm::mat4 world = m_Scene.GetWorldMatrix(entity);
		const glm::vec3 origin(world[3]);
		glm::vec3 axes[3];
		for (int i = 0; i < 3; ++i) axes[i] = glm::length(glm::vec3(world[i])) > 1e-6f ? glm::normalize(glm::vec3(world[i])) : glm::vec3(i == 0, i == 1, i == 2);
		const glm::vec4 color(0.6f, 0.85f, 1.0f, 0.8f);
		const float angle = glm::radians(std::clamp(emitter->ConeAngle, 0.0f, 180.0f));
		if (angle > glm::radians(89.0f))
		{
			m_Renderer->DrawCircle(origin, axes[0], axes[2], std::max(emitter->SpawnRadius, 0.5f), color);
			m_Renderer->DrawCircle(origin, axes[0], axes[1], std::max(emitter->SpawnRadius, 0.5f), color);
		}
		else
		{
			const float length = 1.0f;
			const glm::vec3 top = origin + axes[1] * length;
			const float radius = std::tan(angle) * length + emitter->SpawnRadius;
			m_Renderer->DrawCircle(top, axes[0], axes[2], radius, color);
			if (emitter->SpawnRadius > 0.0f) m_Renderer->DrawCircle(origin, axes[0], axes[2], emitter->SpawnRadius, color);
			for (const glm::vec3& side : { axes[0], -axes[0], axes[2], -axes[2] })
			{
				m_Renderer->DrawLine(origin + side * emitter->SpawnRadius, top + side * radius, color);
			}
		}
	}

	// A selected 3D sound: its full-volume and silent distances (yellow rings).
	for (const Entity& entity : GetSelection())
	{
		const auto* source = entity.TryGetComponent<AudioSourceComponent>();
		if (!source || !source->Spatial) continue;
		const glm::vec3 center = m_Scene.GetWorldPosition(entity);
		const glm::vec4 color(1.0f, 0.83f, 0.36f, 0.8f);
		m_Renderer->DrawCircle(center, { 1, 0, 0 }, { 0, 0, 1 }, source->MinDistance, color);
		m_Renderer->DrawCircle(center, { 1, 0, 0 }, { 0, 0, 1 }, source->MaxDistance, color * glm::vec4(1, 1, 1, 0.45f), 64);
	}

	// The selection follows the object's shape: mesh edges, camera frustum, light symbol.
	for (const Entity& other : GetSelection())
	{
		if (other != m_Selected) m_Renderer->DrawEntityShape(m_Scene, other, { 1.0f, 0.78f, 0.45f, 0.85f }, aspect);
	}
	if (m_Selected)
	{
		m_Renderer->DrawEntityShape(m_Scene, m_Selected, { 1.0f, 0.62f, 0.15f, 1.0f }, aspect);

		if (!IsPlaying() && !UsesTerrainTool())
		{
			if (UsesCenterGizmo())
			{
				if (!m_Gizmo.IsDragging()) PlaceGizmoProxy();
				m_Gizmo.Draw(*m_Renderer, m_GizmoScene, m_GizmoProxy, m_EditorCamera.GetPosition());
			}
			else
			{
				m_Gizmo.Draw(*m_Renderer, m_Scene, m_Selected, m_EditorCamera.GetPosition());
			}
		}
	}
}

void EditorLayer::EnsureViewport(RHIDevice& device)
{
	if (m_Viewport && m_Viewport->GetWidth() == m_ViewportSize.Width && m_Viewport->GetHeight() == m_ViewportSize.Height)
	{
		return;
	}

	TextureDesc color;
	color.Width = m_ViewportSize.Width;
	color.Height = m_ViewportSize.Height;
	color.Format = device.GetSwapchainFormat();
	color.Usage = TextureUsage::RenderTarget | TextureUsage::Sampled;
	color.DebugName = "Viewport Color";
	m_Viewport = device.CreateTexture(color);
}

// ------------------------------------------------------------------------------------------------
// Editing: entities and components (allowed while playing too; Stop discards those changes)
// ------------------------------------------------------------------------------------------------

void EditorLayer::CreateEntity()
{
	Entity e = m_Scene.CreateEntity("Entity");
	e.GetTransform().Position = IsPlaying() ? glm::vec3(0.0f, 1.0f, 0.0f) : m_EditorCamera.Target;
	auto& renderer = e.AddComponent<MeshRendererComponent>();
	renderer.MeshAsset = m_Assets->GetMeshes().Get("cube");
	m_Selected = e;
}

void EditorLayer::DuplicateSelected()
{
	std::vector<uint64> copies;
	Entity primaryCopy;
	for (const Entity& entity : GetSelection())
	{
		if (Entity copy = SceneSerializer::Duplicate(m_Scene, entity, GetSerializerContext()))
		{
			copy.GetComponent<TagComponent>().Name += " Copy";
			copy.GetTransform().Position.x += 1.0f;   // side by side, not hidden inside the original
			copies.push_back(copy.GetUUID());
			if (!primaryCopy) primaryCopy = copy;
		}
	}
	if (primaryCopy)
	{
		// The copies become the selection.
		m_Selected = m_SelectionPrimary = primaryCopy;
		m_SelectionSet = copies;
	}
}

void EditorLayer::DeleteSelected()
{
	for (const Entity& entity : GetSelection())
	{
		m_Scene.DestroyEntity(entity);   // with its children, at the end of the frame
	}
	m_Selected = m_SelectionPrimary = {};
	m_SelectionSet.clear();
}

// ------------------------------------------------------------------------------------------------
// Multi-selection
// ------------------------------------------------------------------------------------------------

void EditorLayer::SyncSelection()
{
	// Code that sets m_Selected directly (creation, picking a prefab...) selects only that.
	if (m_Selected != m_SelectionPrimary)
	{
		m_SelectionSet.clear();
		if (m_Selected) m_SelectionSet.push_back(m_Selected.GetUUID());
		m_SelectionPrimary = m_Selected;
	}
	// Deleted entities leave the set.
	std::erase_if(m_SelectionSet, [this](uint64 uuid) { return !m_Scene.FindEntityByUUID(uuid); });
	if (m_Selected && !m_Selected.IsValid())
	{
		m_Selected = m_SelectionPrimary = {};
	}
}

std::vector<Entity> EditorLayer::GetSelection() const
{
	std::vector<Entity> selection;
	if (m_Selected) selection.push_back(m_Selected);
	for (uint64 uuid : m_SelectionSet)
	{
		Entity entity = const_cast<Scene&>(m_Scene).FindEntityByUUID(uuid);
		if (entity && entity != m_Selected) selection.push_back(entity);
	}
	return selection;
}

bool EditorLayer::IsSelected(Entity entity) const
{
	return entity && (entity == m_Selected || std::find(m_SelectionSet.begin(), m_SelectionSet.end(), entity.GetUUID()) != m_SelectionSet.end());
}

void EditorLayer::ClickSelect(Entity entity, bool ctrl, bool shift)
{
	if (!entity)
	{
		m_Selected = m_SelectionPrimary = {};
		m_SelectionSet.clear();
		return;
	}
	const uint64 uuid = entity.GetUUID();
	if (ctrl)
	{
		// Toggle; the primary moves to what was clicked (or to another selected one).
		auto it = std::find(m_SelectionSet.begin(), m_SelectionSet.end(), uuid);
		if (it != m_SelectionSet.end())
		{
			m_SelectionSet.erase(it);
			m_Selected = m_SelectionSet.empty() ? Entity() : m_Scene.FindEntityByUUID(m_SelectionSet.back());
		}
		else
		{
			m_SelectionSet.push_back(uuid);
			m_Selected = entity;
		}
	}
	else if (shift && m_Selected)
	{
		// Range in the hierarchy's visible order, from the primary to the clicked one.
		auto a = std::find(m_VisibleEntities.begin(), m_VisibleEntities.end(), m_Selected.GetUUID());
		auto b = std::find(m_VisibleEntities.begin(), m_VisibleEntities.end(), uuid);
		if (a != m_VisibleEntities.end() && b != m_VisibleEntities.end())
		{
			if (a > b) std::swap(a, b);
			m_SelectionSet.assign(a, b + 1);
		}
		else
		{
			m_SelectionSet = { m_Selected.GetUUID(), uuid };
		}
		m_Selected = entity;
	}
	else
	{
		m_SelectionSet = { uuid };
		m_Selected = entity;
	}
	m_SelectionPrimary = m_Selected;
}

bool EditorLayer::UsesCenterGizmo() const
{
	return m_PivotCenter && m_SelectionSet.size() > 1 && m_Selected;
}

void EditorLayer::PlaceGizmoProxy()
{
	if (!m_GizmoProxy || !m_GizmoProxy.IsValid())
	{
		m_GizmoProxy = m_GizmoScene.CreateEntity("Selection pivot");
	}

	// The centre: the average of the selected entities' world positions (x = 10 and x = -10 -> 0).
	// Children of another selected entity move with it: they do not pull the centre.
	glm::vec3 center(0.0f);
	int count = 0;
	for (const Entity& entity : GetSelection())
	{
		bool parentSelected = false;
		for (Entity p = entity.GetParent(); p; p = p.GetParent()) parentSelected |= IsSelected(p);
		if (parentSelected) continue;
		center += m_Scene.GetWorldPosition(entity);
		++count;
	}
	if (count > 0) center /= static_cast<float>(count);

	TransformComponent& t = m_GizmoProxy.GetTransform();
	t.Position = center;
	t.Scale = glm::vec3(1.0f);
	t.Rotation = glm::vec3(0.0f);
	if (m_Gizmo.LocalSpace && m_Selected)
	{
		// Local axes: the primary entity's orientation.
		glm::vec3 scale, translation, skew;
		glm::vec4 perspective;
		glm::quat rotation;
		if (glm::decompose(m_Scene.GetWorldMatrix(m_Selected), scale, rotation, translation, skew, perspective))
		{
			t.Rotation = glm::eulerAngles(glm::normalize(rotation));
		}
	}
}

void EditorLayer::ApplyGroupTransform(const glm::mat4& before, const glm::mat4& after, bool includePrimary)
{
	// The primary's change, as a world transform, applied to every other selected entity
	// (they move, turn and scale around the primary's pivot, as a group).
	const glm::mat4 change = after * glm::inverse(before);
	const std::vector<Entity> selection = GetSelection();
	for (const Entity& entity : selection)
	{
		if (entity == m_Selected && !includePrimary) continue;
		// Children of another selected entity follow their parent already.
		bool parentSelected = false;
		for (Entity p = entity.GetParent(); p; p = p.GetParent()) parentSelected |= IsSelected(p);
		if (parentSelected) continue;

		const glm::mat4 world = change * m_Scene.GetWorldMatrix(entity);
		const Entity parent = entity.GetParent();
		const glm::mat4 local = parent ? glm::inverse(m_Scene.GetWorldMatrix(parent)) * world : world;
		glm::vec3 scale, translation, skew;
		glm::vec4 perspective;
		glm::quat rotation;
		if (glm::decompose(local, scale, rotation, translation, skew, perspective))
		{
			TransformComponent& t = entity.GetTransform();
			t.Position = translation;
			t.Rotation = glm::eulerAngles(glm::normalize(rotation));
			t.Scale = scale;
		}
	}
}

// ------------------------------------------------------------------------------------------------
// Box selection: press in empty space and drag; what is inside the box gets selected
// (Ctrl adds to the selection). A click without moving stays a normal click.
// ------------------------------------------------------------------------------------------------

glm::vec2 EditorLayer::MouseInViewport() const
{
	const float scale = std::max(0.5f, Application::Get().GetWindow().GetContentScale());
	return { Input::GetMouseX() / scale - m_ViewportRect.X, Input::GetMouseY() / scale - m_ViewportRect.Y };
}

void EditorLayer::UpdateMarquee(bool pressedInView)
{
	if (pressedInView)
	{
		// Only from empty space: pressing on an object is a click on it.
		Ray ray;
		if (GetMouseRay(ray) && PickEntity(m_Scene, ray).Hit) return;
		m_MarqueeArmed = true;
		m_MarqueeActive = false;
		m_MarqueeStart = m_MarqueeEnd = MouseInViewport();
		return;
	}
	if (!m_MarqueeArmed)
	{
		return;
	}

	m_MarqueeEnd = glm::clamp(MouseInViewport(), glm::vec2(0.0f), glm::vec2(m_ViewportRect.W, m_ViewportRect.H));
	if (!m_MarqueeActive && glm::length(m_MarqueeEnd - m_MarqueeStart) > 6.0f)
	{
		m_MarqueeActive = true;
	}
	if (Input::IsMouseButtonPressed(MouseButton::Left))
	{
		return;   // still dragging
	}

	// Released: select what the box covers.
	m_MarqueeArmed = false;
	if (!m_MarqueeActive)
	{
		return;
	}
	m_MarqueeActive = false;

	const glm::vec2 lo = glm::min(m_MarqueeStart, m_MarqueeEnd), hi = glm::max(m_MarqueeStart, m_MarqueeEnd);
	const glm::vec2 size(m_ViewportRect.W, m_ViewportRect.H);
	if (size.x <= 0.0f || size.y <= 0.0f) return;
	glm::mat4 view, projection;
	GetViewCamera(size.x / size.y, view, projection);
	const glm::mat4 viewProjection = projection * view;

	const bool ctrl = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
	std::vector<uint64> picked = ctrl ? m_SelectionSet : std::vector<uint64>{};
	Entity first;
	for (auto [handle, tag] : m_Scene.View<TagComponent>().each())
	{
		Entity entity = m_Scene.Wrap(handle);
		if (!m_Scene.IsActive(entity)) continue;   // hidden things are not box-selected
		// Things you can see: meshes (their centre), lights and cameras (their position).
		glm::vec3 point;
		if (auto* renderer = entity.TryGetComponent<MeshRendererComponent>(); renderer && renderer->MeshAsset)
		{
			const glm::vec3 center = (renderer->MeshAsset->GetBoundsMin() + renderer->MeshAsset->GetBoundsMax()) * 0.5f;
			point = glm::vec3(m_Scene.GetWorldMatrix(entity) * glm::vec4(center, 1.0f));
		}
		else if (entity.HasComponent<CameraComponent>() || entity.HasComponent<DirectionalLightComponent>() || entity.HasComponent<PointLightComponent>() || entity.HasComponent<SpotLightComponent>())
		{
			point = m_Scene.GetWorldPosition(entity);
		}
		else
		{
			continue;
		}
		const glm::vec4 clip = viewProjection * glm::vec4(point, 1.0f);
		if (clip.w <= 0.0f) continue;   // behind the camera
		const glm::vec2 ndc = glm::vec2(clip) / clip.w;
		const glm::vec2 screen((ndc.x * 0.5f + 0.5f) * size.x, (0.5f - ndc.y * 0.5f) * size.y);   // NDC is Y-up
		if (screen.x < lo.x || screen.x > hi.x || screen.y < lo.y || screen.y > hi.y) continue;

		const uint64 uuid = entity.GetUUID();
		if (std::find(picked.begin(), picked.end(), uuid) == picked.end()) picked.push_back(uuid);
		if (!first) first = entity;
	}

	if (picked.empty())
	{
		if (!ctrl) { m_Selected = m_SelectionPrimary = {}; m_SelectionSet.clear(); }
		return;
	}
	m_SelectionSet = picked;
	m_Selected = m_SelectionPrimary = first ? first : m_Scene.FindEntityByUUID(picked.front());
	m_InspectAsset = false;
	m_SceneStatus = "Selected " + std::to_string(picked.size()) + (picked.size() == 1 ? " entity" : " entities");
}

// ------------------------------------------------------------------------------------------------
// Audio: the listener follows the camera; audio sources play while the game runs
// ------------------------------------------------------------------------------------------------

void EditorLayer::UpdateAudio()
{
	AudioEngine& audio = Application::Get().GetAudio();
	AudioMixer& mixer = audio.GetMixer();
	mixer.SetMasterVolume(m_MasterVolume);
	mixer.SetPaused(IsPlaying() && m_Paused);

	// The listener: the game's camera while playing (the editor camera otherwise).
	glm::vec3 position = m_EditorCamera.GetPosition();
	glm::vec3 forward = glm::normalize(m_EditorCamera.Target - position);
	glm::vec3 up(0.0f, 1.0f, 0.0f);
	if (IsPlaying())
	{
		if (Entity camera = m_Scene.GetPrimaryCamera())
		{
			const glm::mat4 world = m_Scene.GetWorldMatrix(camera);
			position = glm::vec3(world[3]);
			forward = -glm::normalize(glm::vec3(world[2]));
			up = glm::normalize(glm::vec3(world[1]));
		}
	}
	mixer.SetListener(position, forward, up);

	if (m_PreviewVoice && !mixer.IsPlaying(m_PreviewVoice))
	{
		m_PreviewVoice = 0;
		m_PreviewPath.clear();
	}

	if (!IsPlaying())
	{
		return;
	}

	// Sources start once per play session (again when the entity is re-activated), follow their
	// entity, and take the inspector's volume / pitch live (shared with the standalone player).
	m_Runtime.UpdateAudio(m_Scene, audio);
}

void EditorLayer::PreviewSound(const std::string& path)
{
	AudioEngine& audio = Application::Get().GetAudio();
	if (m_PreviewVoice) audio.GetMixer().Stop(m_PreviewVoice);
	m_PreviewVoice = 0;
	m_PreviewPath.clear();
	if (path.empty()) return;
	audio.Forget(path);   // edited since: read it again
	m_PreviewVoice = audio.Play(path);
	if (m_PreviewVoice) m_PreviewPath = path;
	else if (!audio.HasDevice()) m_SceneStatus = "No audio output device";
	else m_SceneStatus = "Cannot play " + path + " (see the console)";
}

bool EditorLayer::IsPreviewing(const std::string& path) const
{
	return m_PreviewVoice != 0 && m_PreviewPath == path;
}

// ------------------------------------------------------------------------------------------------
// Shared materials
// ------------------------------------------------------------------------------------------------

MaterialParams* EditorLayer::GetMaterial(const std::string& path)
{
	if (path.empty()) return nullptr;
	auto it = m_Materials.find(path);
	if (it == m_Materials.end())
	{
		MaterialEntry entry;
		std::string error;
		if (!MaterialAsset::LoadFile(path, entry.Params, GetSerializerContext(), &error))
		{
			CLOG_ERROR("[Editor] material {}: {}", path, error);
			entry.Failed = true;
		}
		it = m_Materials.emplace(path, std::move(entry)).first;
	}
	return it->second.Failed ? nullptr : &it->second.Params;
}

void EditorLayer::SyncMaterials(float dt)
{
	// Edited materials are written a moment after the last change (not on every drag step).
	for (auto& [path, entry] : m_Materials)
	{
		if (entry.DirtyFor < 0.0f) continue;
		entry.DirtyFor += dt;
		if (entry.DirtyFor < 0.4f) continue;
		std::string error;
		if (MaterialAsset::SaveToFile(entry.Params, path, GetSerializerContext(), &error))
		{
			if (m_Thumbnails) m_Thumbnails->Invalidate(path);
		}
		else
		{
			CLOG_ERROR("[Editor] cannot save material {}: {}", path, error);
		}
		entry.DirtyFor = -1.0f;
	}

	// Every renderer naming a material shows it.
	for (auto [handle, renderer] : m_Scene.View<MeshRendererComponent>().each())
	{
		if (renderer.Material.empty()) continue;
		if (const MaterialParams* material = GetMaterial(renderer.Material))
		{
			if (!MaterialAsset::SameParams(renderer, *material)) static_cast<MaterialParams&>(renderer) = *material;
		}
	}
}

bool EditorLayer::SaveMaterialAs(Entity entity, const std::string& path)
{
	if (!entity || !entity.HasComponent<MeshRendererComponent>()) return false;
	auto& renderer = entity.GetComponent<MeshRendererComponent>();
	std::string error;
	if (!MaterialAsset::SaveToFile(renderer, path, GetSerializerContext(), &error))
	{
		m_SceneStatus = "Cannot save the material: " + error;
		return false;
	}
	MaterialEntry entry;
	entry.Params = renderer;
	m_Materials[path] = entry;
	renderer.Material = path;
	m_BrowserValid = false;
	if (m_Thumbnails) m_Thumbnails->Invalidate(path);
	m_SceneStatus = "Material saved: " + path + " (drag it onto other objects to share it)";
	return true;
}

void EditorLayer::AssignMaterial(Entity entity, const std::string& path)
{
	if (!entity || !entity.HasComponent<MeshRendererComponent>())
	{
		m_SceneStatus = "Drop a material on an object with a Mesh Renderer";
		return;
	}
	const MaterialParams* material = GetMaterial(path);
	if (!material)
	{
		m_SceneStatus = "Cannot load " + path;
		return;
	}
	auto& renderer = entity.GetComponent<MeshRendererComponent>();
	renderer.Material = path;
	static_cast<MaterialParams&>(renderer) = *material;
	m_Selected = m_SelectionPrimary = entity;
	m_SelectionSet = { entity.GetUUID() };
	m_SceneStatus = path + " on " + entity.GetName();
}
