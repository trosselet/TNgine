// Sandbox: a small game built on TNgine.
// - ECS scene (entities + components) rendered by the SceneRenderer
// - Behaviour written in C++ scripts (Sandbox/Scripts), live coded on save
// - Scene saved to / loaded from Content/Assets/Scenes/Sandbox.tscene (Ctrl+S / Ctrl+L)
// - Engine UI: HUD, settings, scene hierarchy / inspector
// - Dear ImGui debug tools (Windows menu)

#include <Engine/TNgine.h>
#include <Engine/EditorCamera.h>

#include <Scene/Scene.h>
#include <Scene/SceneRenderer.h>
#include <Scene/SceneSerializer.h>
#include <Scene/ScenePicking.h>
#include <Scene/SceneHistory.h>
#include <Scene/TransformGizmo.h>
#include <Scene/ModelInstance.h>
#include <Render/Assets/AssetManager.h>
#include <Scripting/ScriptEngine.h>
#include <Platform/OS/PlatformUtils.h>

#include <deque>
#include <algorithm>
#include <filesystem>

#include <glm/gtc/constants.hpp>

using namespace TNgine;

class GameLayer final : public Layer
{
public:
	GameLayer() : Layer("GameLayer") {}

	void OnAttach() override
	{
		Application& app = Application::Get();
		RHIDevice& device = app.GetDevice();

		m_Assets = std::make_unique<AssetManager>(&device);
		m_Assets->GetMeshes().RegisterPrimitives(device);

		m_Renderer = std::make_unique<SceneRenderer>(device, app.GetShaderLibrary());

		ScriptHostCallbacks host;
		host.IsKeyboardBlocked = []() { return Application::Get().IsUIUsingKeyboard(); };
		host.IsMouseBlocked = []() { return Application::Get().IsUIUsingMouse(); };
		host.GetMesh = [this](std::string_view name) { return m_Assets->GetMeshes().Get(name); };
		m_Scripts.SetCallbacks(host);
		m_Scripts.LoadModule(GetScriptModuleDesc());

		// Saved scene if there is one, else the default one (written out so it can be edited).
		if (!LoadScene())
		{
			ResetScene();
			SaveScene();
		}

		// It's a game: start playing right away (Ctrl+P / Stop returns to the edited scene).
		ResetHistory();
		Play();

		m_ReloadListener = app.GetShaderLibrary().AddReloadListener([this](const ShaderReloadEvent& e)
		{
			m_ReloadLog.push_front(e);
			if (m_ReloadLog.size() > 20) m_ReloadLog.pop_back();
		});

		CLOG_INFO("[Sandbox] WASD move | Space jump | E drop crate | RMB orbit | F2 settings | Esc quit");
	}

	void OnDetach() override
	{
		Application::Get().GetShaderLibrary().RemoveReloadListener(m_ReloadListener);
		m_Scripts.Stop(m_Scene);
		m_Renderer.reset();
		m_Viewport.reset();
	}

	void OnUpdate(Timestep dt) override
	{
		Application& app = Application::Get();
		const bool typing = app.IsUIUsingKeyboard();

		if (!typing && Input::IsKeyDown(Key::Escape)) app.Close();
		if (!typing && Input::IsKeyDown(Key::F2)) m_ShowSettings = !m_ShowSettings;

		const bool ctrl = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
		if (!typing && ctrl && Input::IsKeyDown(Key::S)) SaveScene();
		if (!typing && ctrl && Input::IsKeyDown(Key::L)) LoadScene();
		if (!typing && ctrl && Input::IsKeyDown(Key::P)) IsPlaying() ? Stop() : Play();
		const bool shift = Input::IsKeyPressed(Key::LeftShift) || Input::IsKeyPressed(Key::RightShift);
		if (!typing && ctrl && Input::IsKeyDown(Key::Z)) shift ? Redo() : Undo();
		if (!typing && ctrl && Input::IsKeyDown(Key::Y)) Redo();
		if (!typing && ctrl && Input::IsKeyDown(Key::D)) DuplicateSelected();
		if (!typing && Input::IsKeyDown(Key::Delete)) DeleteSelected();

		if (IsPlaying() && !m_Paused)
		{
			m_Scripts.Update(m_Scene, dt);
		}
		else
		{
			// Scripts don't run, but live coding keeps compiling and swapping the module.
			m_Scripts.UpdateModule(m_Scene);
			m_Scene.FlushDestroyed();   // deletions from the editor
			if (!IsPlaying())
			{
				m_EditorCamera.Update(app.IsUIUsingMouse());
				CaptureHistoryWhenIdle(dt);
			}
		}

		// Gizmo first (edit mode): a click on a handle drags it instead of selecting.
		bool gizmoUsed = false;
		if (!IsPlaying() && !m_RenderInViewport)
		{
			if (!typing)
			{
				if (Input::IsKeyDown(Key::W)) m_Gizmo.Mode = GizmoMode::Translate;
				if (Input::IsKeyDown(Key::E)) m_Gizmo.Mode = GizmoMode::Rotate;
				if (Input::IsKeyDown(Key::R)) m_Gizmo.Mode = GizmoMode::Scale;
			}

			// Ctrl while dragging: snap (0.5 m, 15 degrees).
			m_Gizmo.SnapTranslate = ctrl ? 0.5f : 0.0f;
			m_Gizmo.SnapRotate = ctrl ? glm::radians(15.0f) : 0.0f;

			// A drag keeps going over UI windows; a new one only starts in the 3D view.
			const bool held = Input::IsMouseButtonPressed(MouseButton::Left) && (m_Gizmo.IsDragging() || !app.IsUIUsingMouse());
			Ray ray;
			if (GetMouseRay(ray))
			{
				gizmoUsed = m_Gizmo.Update(m_Scene, m_Selected, ray, m_EditorCamera.GetPosition(), held);
			}
		}

		// Click in the 3D view: select what is under the cursor (main view only, not the ImGui panel).
		if (!gizmoUsed && !m_RenderInViewport && !app.IsUIUsingMouse() && Input::IsMouseButtonDown(MouseButton::Left))
		{
			PickUnderCursor();
		}

		if (m_Selected && !m_Selected.IsValid())
		{
			m_Selected = {};
		}
	}

	void OnRender(RHICommandList& cmd) override
	{
		RHIDevice& device = Application::Get().GetDevice();

		SceneRenderSettings settings;
		settings.ClearColor = { m_ClearColor[0], m_ClearColor[1], m_ClearColor[2], 1.0f };
		settings.AntiAliasing = m_AntiAliasing;

		const bool inViewport = m_RenderInViewport && m_ViewportSize.Width > 0 && m_ViewportSize.Height > 0;
		const Extent2D size = inViewport ? m_ViewportSize : device.GetSwapchainExtent();

		// Edit mode: free editor camera. Play mode: the scene's primary camera (driven by scripts).
		if (!IsPlaying() && size.Width > 0 && size.Height > 0)
		{
			settings.OverrideCamera = true;
			settings.View = m_EditorCamera.GetView();
			settings.Projection = m_EditorCamera.GetProjection(static_cast<float>(size.Width) / static_cast<float>(size.Height));
			settings.CameraPosition = m_EditorCamera.GetPosition();
		}

		DrawEditorOverlay(size.Height > 0 ? static_cast<float>(size.Width) / static_cast<float>(size.Height) : 1.0f);

		if (inViewport)
		{
			EnsureViewport(device);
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

	// ---- Engine UI ----
	void OnUI(UI::Context& ui) override
	{
		DrawHud(ui);
		DrawSceneWindow(ui);
		DrawInspectorWindow(ui);
		DrawSettingsWindow(ui);
	}

	// ---- ImGui debug tools ----
	void OnUIRender() override
	{
		DrawMenuBar();
		if (m_ShowStats)   DrawStatsPanel();
		if (m_ShowReloads) DrawReloadPanel();
		if (m_ShowDemo)    ImGui::ShowDemoWindow(&m_ShowDemo);
		DrawViewportPanel();
	}

private:
	// Values written by tngine_add_script_module() (Sandbox/CMakeLists.txt).
	static ScriptModuleDesc GetScriptModuleDesc()
	{
		ScriptModuleDesc desc;
		desc.Name = TNGINE_SCRIPT_MODULE_NAME;
		desc.Directory = Platform::GetExecutableDirectory().String();
#if defined(TNGINE_ENABLE_HOT_RELOAD)
		// Live coding: edits in Sandbox/Scripts rebuild the module through CMake.
		desc.SourceDirectory = TNGINE_SCRIPT_SOURCE_DIR;
		desc.BuildCommand = std::string("\"") + TNGINE_CMAKE_COMMAND + "\" --build \"" + TNGINE_BUILD_DIR + "\" --target " +
			TNGINE_SCRIPT_MODULE_NAME + " --config " + TNGINE_BUILD_CONFIG;
		desc.BuildEnvironmentFile = TNGINE_SCRIPT_BUILD_ENV;   // empty except MSVC + Ninja
#endif
		return desc;
	}

	// ------------------------------------------------------------------------------------------------
	// Scene setup: everything here is plain ECS data; behaviour lives in C++ scripts (Sandbox/Scripts).
	// ------------------------------------------------------------------------------------------------
	Entity SpawnMesh(const std::string& name, const std::string& mesh, glm::vec3 position, glm::vec4 color, Entity parent = {})
	{
		Entity e = m_Scene.CreateEntity(name, parent);
		e.GetTransform().Position = position;
		auto& renderer = e.AddComponent<MeshRendererComponent>();
		renderer.MeshAsset = m_Assets->GetMeshes().Get(mesh);
		renderer.Color = color;
		return e;
	}

	// ------------------------------------------------------------------------------------------------
	// Save / load (Scenes:// maps to Content/Assets/Scenes in development builds)
	// ------------------------------------------------------------------------------------------------
	static constexpr const char* kScenePath = "Scenes://Sandbox.tscene";

	std::filesystem::path GetSceneFile() const
	{
		if (auto path = FileSystem::VirtualFileSystem::Instance().ResolveWritePath(FileSystem::Path(kScenePath)))
		{
			return std::filesystem::path(path->String());
		}
		// No Scenes folder mounted yet: next to the executable's assets.
		return std::filesystem::path(Platform::GetExecutableDirectory().String()) / "Assets" / "Scenes" / "Sandbox.tscene";
	}

	SceneSerializerContext GetSerializerContext() const
	{
		SceneSerializerContext context;
		context.Meshes = &m_Assets->GetMeshes();
		context.Textures = &m_Assets->GetTextures();
		return context;
	}

	// ------------------------------------------------------------------------------------------------
	// Play / Stop: Play snapshots the scene in memory and runs the scripts; Stop throws the
	// simulated state away and restores the snapshot (same UUIDs, so the selection survives).
	// ------------------------------------------------------------------------------------------------
	bool IsPlaying() const { return m_Playing; }

	void Play()
	{
		if (m_Playing) return;

		m_EditSnapshot = SceneSerializer::Save(m_Scene, GetSerializerContext());
		m_History.Capture(m_EditSnapshot);   // pending edits become an undo step
		m_Playing = true;
		m_Paused = false;
	}

	void Stop()
	{
		if (!m_Playing) return;

		const uint64 selected = m_Selected ? m_Selected.GetUUID() : 0;

		std::string error;
		if (!SceneSerializer::Load(m_Scene, m_EditSnapshot, GetSerializerContext(), &error))
		{
			CLOG_ERROR("[Sandbox] cannot restore the scene: {}", error);
		}
		m_EditSnapshot = {};
		m_Playing = false;
		m_Paused = false;
		m_Selected = selected ? m_Scene.FindEntityByUUID(selected) : Entity();
	}

	// Leaves play mode without restoring (the scene is about to be replaced).
	void DiscardPlay()
	{
		m_EditSnapshot = {};
		m_Playing = false;
		m_Paused = false;
	}

	bool SaveScene()
	{
		// What is saved is the edited scene, never a simulated state (crates, moved player...).
		if (m_Playing)
		{
			m_SceneStatus = "Stop playing to save";
			return false;
		}

		std::string error;
		const bool ok = SceneSerializer::SaveToFile(m_Scene, GetSceneFile(), GetSerializerContext(), &error);
		m_SceneStatus = ok ? "Saved " + GetSceneFile().filename().string() : "Save failed: " + error;
		if (!ok) CLOG_ERROR("[Sandbox] {}", m_SceneStatus);
		if (ok)
		{
			m_History.Capture(SceneSerializer::Save(m_Scene, GetSerializerContext()));
			m_SavedState = m_History.GetCurrent();
			m_Dirty = false;
		}
		return ok;
	}

	// ------------------------------------------------------------------------------------------------
	// Undo / redo (edit mode): whole-scene snapshots, captured once an edit is finished
	// ------------------------------------------------------------------------------------------------
	void ResetHistory()
	{
		m_History.Reset(SceneSerializer::Save(m_Scene, GetSerializerContext()));
		m_SavedState = m_History.GetCurrent();
		m_Dirty = false;
	}

	void CaptureHistoryWhenIdle(float dt)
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

		m_History.Capture(SceneSerializer::Save(m_Scene, GetSerializerContext()));
		m_Dirty = m_History.GetCurrent() != m_SavedState;
	}

	void ApplyHistory(bool redo)
	{
		if (IsPlaying())
		{
			m_SceneStatus = "Undo / redo works in edit mode";
			return;
		}

		// Record what changed since the last check first, so it can be undone too.
		m_History.Capture(SceneSerializer::Save(m_Scene, GetSerializerContext()));

		SceneSerializer::Json state;
		if (!(redo ? m_History.Redo(state) : m_History.Undo(state)))
		{
			return;
		}

		const uint64 selected = m_Selected ? m_Selected.GetUUID() : 0;
		SceneSerializer::Load(m_Scene, state, GetSerializerContext());
		m_Selected = selected ? m_Scene.FindEntityByUUID(selected) : Entity();
		m_Dirty = m_History.GetCurrent() != m_SavedState;
		m_HistoryTimer = 0.0f;
	}

	void Undo() { ApplyHistory(false); }
	void Redo() { ApplyHistory(true); }

	bool LoadScene()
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
		if (!ok) CLOG_ERROR("[Sandbox] {}", m_SceneStatus);
		m_Selected = ok ? m_Scene.FindEntityByName("Player") : Entity();
		if (ok) ResetHistory();   // a freshly opened file starts a new history
		return ok;
	}

	void ResetScene()
	{
		DiscardPlay();
		m_Scene.Clear();
		m_Scene.SetName("Sandbox");
		BuildScene();
		m_SceneStatus = "Default scene";
	}

	void BuildScene()
	{
		Entity sun = m_Scene.CreateEntity("Sun");
		sun.GetTransform().Rotation = { glm::radians(-55.0f), glm::radians(35.0f), 0.0f };
		sun.AddComponent<DirectionalLightComponent>();

		Entity camera = m_Scene.CreateEntity("Camera");
		camera.AddComponent<CameraComponent>();
		camera.AddComponent<ScriptComponent>("OrbitCamera");

		Entity ground = SpawnMesh("Ground", "plane", { 0, 0, 0 }, { 0.36f, 0.42f, 0.36f, 1.0f });
		ground.GetTransform().Scale = { 24.0f, 1.0f, 24.0f };

		Entity spinner = SpawnMesh("Spinner", "cube", { 0, 1.2f, 0 }, { 0.95f, 0.55f, 0.25f, 1.0f });
		spinner.GetTransform().Scale = glm::vec3(1.4f);
		spinner.AddComponent<ScriptComponent>("Rotator");

		// Child: inherits the spinner's rotation, so it orbits around it.
		Entity moon = SpawnMesh("Moon", "sphere", { 1.1f, 0.0f, 0.0f }, { 0.55f, 0.75f, 1.0f, 1.0f }, spinner);
		moon.GetTransform().Scale = glm::vec3(0.35f);
		auto& moonMaterial = moon.GetComponent<MeshRendererComponent>();
		moonMaterial.Emissive = { 0.45f, 0.65f, 1.0f };   // glows without any light
		moonMaterial.EmissiveStrength = 2.5f;   // above the bloom threshold: it glows

		Entity bouncer = SpawnMesh("Bouncer", "sphere", { -3.0f, 1.0f, -1.0f }, { 0.85f, 0.3f, 0.45f, 1.0f });
		bouncer.AddComponent<ScriptComponent>("Bob");

		Entity player = SpawnMesh("Player", "cube", { 3.0f, 0.5f, 1.5f }, { 0.35f, 0.85f, 0.45f, 1.0f });
		player.AddComponent<ScriptComponent>("Player");

		// Imported glTF model: a hierarchy of plain entities (Content/Assets/Models/Table).
		if (Entity table = ImportModel(kSampleModel, { -2.5f, 0.0f, 2.5f }))
		{
			table.GetTransform().Rotation.y = glm::radians(20.0f);
		}

		// PBR material samples: polished to rough gold, then polished to rough plastic.
		Entity materials = m_Scene.CreateEntity("Materials");
		materials.GetTransform().Position = { 0.0f, 0.45f, -4.0f };
		for (int row = 0; row < 2; ++row)
		{
			for (int i = 0; i < 5; ++i)
			{
				const bool metal = row == 0;
				const std::string name = std::string(metal ? "Gold " : "Plastic ") + std::to_string(i + 1);
				const glm::vec4 color = metal ? glm::vec4(1.0f, 0.78f, 0.34f, 1.0f) : glm::vec4(0.8f, 0.12f, 0.1f, 1.0f);
				Entity ball = SpawnMesh(name, "sphere", { float(i - 2) * 1.1f, 0.0f, float(row) * 1.1f }, color, materials);
				ball.GetTransform().Scale = glm::vec3(0.45f);
				auto& material = ball.GetComponent<MeshRendererComponent>();
				material.Metallic = metal ? 1.0f : 0.0f;
				material.Roughness = 0.08f + 0.22f * float(i);
			}
		}

		// Local lights: a cyan lamp over the sample spheres, a spot on the player's start.
		Entity lamp = m_Scene.CreateEntity("Lamp", materials);
		lamp.GetTransform().Position = { 0.0f, 1.3f, 0.55f };
		auto& lampLight = lamp.AddComponent<PointLightComponent>();
		lampLight.Color = { 0.3f, 0.85f, 1.0f };
		lampLight.Intensity = 6.0f;
		lampLight.Range = 5.0f;

		Entity spot = m_Scene.CreateEntity("Spotlight");
		spot.GetTransform().Position = { 3.0f, 4.0f, 3.5f };
		spot.GetTransform().Rotation = { glm::radians(-65.0f), 0.0f, 0.0f };
		auto& spotLight = spot.AddComponent<SpotLightComponent>();
		spotLight.Color = { 1.0f, 0.45f, 0.8f };
		spotLight.Intensity = 30.0f;

		Entity spawner = m_Scene.CreateEntity("Spawner");
		spawner.AddComponent<ScriptComponent>("Spawner");

		m_Selected = player;
	}

	void EnsureViewport(RHIDevice& device)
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
	// Engine UI
	// ------------------------------------------------------------------------------------------------
	void DrawHud(UI::Context& ui)
	{
		Application& app = Application::Get();
		char text[160];

		UI::BoxStyle hud;
		hud.Floating = true;
		hud.Anchor = { 1.0f, 0.0f };
		hud.Pivot = { 1.0f, 0.0f };
		hud.Offset = { -16.0f, 44.0f };
		hud.Pad = UI::Padding::XY(14.0f, 10.0f);
		hud.Gap = 2.0f;
		hud.Radius = 10.0f;
		hud.CrossAlign = UI::Align::End;
		hud.Background = UI::Color::Hex(0x0B0D12, 0.55f);

		ui.BeginBox("hud", hud);
		std::snprintf(text, sizeof(text), "%.0f FPS", app.GetFPS());
		ui.Text(text, 20.0f, UI::Color::Hex(0xFFFFFF));
		const SceneRenderStats& stats = m_Renderer->GetStats();
		std::snprintf(text, sizeof(text), "%u entities  |  %u draws (+%u shadow)  |  %u lights  |  %zu scripts", stats.Entities, stats.DrawCalls, stats.ShadowDrawCalls, stats.Lights, IsPlaying() ? m_Scripts.GetRunningScriptCount() : size_t(0));
		ui.Text(text, 14.0f, UI::Color::Hex(0xB8C0D0));
		if (!IsPlaying())
		{
			ui.Text("EDIT MODE  -  Ctrl+P to play", 14.0f, UI::Color::Hex(0x7FB8FF));
			ui.Text("RMB orbit  -  MMB pan  -  wheel zoom", 13.0f, UI::Color::Hex(0xD0D6E2));
			ui.Text("W move  -  E rotate  -  R scale  -  Ctrl snap", 13.0f, UI::Color::Hex(0xD0D6E2));
		}
		else if (m_Paused)
		{
			ui.Text("PAUSED", 14.0f, UI::Color::Hex(0xFFD166));
		}
		else
		{
			ui.Text("WASD move  -  Space jump  -  E crate  -  RMB orbit", 13.0f, UI::Color::Hex(0xD0D6E2));
		}
		if (m_Scripts.IsBuilding())
		{
			ui.Text("Compiling scripts...", 14.0f, UI::Color::Hex(0xFFD166));
		}
		else
		{
			std::snprintf(text, sizeof(text), "Scripts: module v%u", m_Scripts.GetModuleVersion());
			ui.Text(text, 13.0f, UI::Color::Hex(0x9AD1A0));
		}
		ui.EndBox();
	}

	void DrawEntityTree(UI::Context& ui, Entity entity, int depth)
	{
		ui.PushID(static_cast<int32>(entt::to_integral(entity.GetHandle())));
		ui.BeginRow(0.0f);
		if (depth > 0)
		{
			ui.Spacer(UI::Size::Fixed(14.0f * depth), UI::Size::Fixed(1.0f));
		}

		std::string label = entity.GetName();
		if (auto* script = entity.TryGetComponent<ScriptComponent>()) label += "   \xE2\x80\xA2 " + script->ClassName;
		if (ui.Button(label + "##entity", { .Width = UI::Size::Grow(), .Primary = entity == m_Selected, .Height = 24.0f, .AlignLeft = true }))
		{
			m_Selected = entity;
		}
		ui.EndRow();
		ui.PopID();

		for (entt::entity child : entity.GetChildren())
		{
			DrawEntityTree(ui, m_Scene.Wrap(child), depth + 1);
		}
	}

	void DrawSceneWindow(UI::Context& ui)
	{
		UI::WindowOptions options;
		options.Position = { 16.0f, 50.0f };
		options.Width = 270.0f;
		options.MaxHeight = 440.0f;

		if (!ui.BeginWindow("Scene", nullptr, options))
		{
			return;
		}

		ui.BeginRow();
		if (ui.Button(IsPlaying() ? "Stop" : "Play", { .Width = UI::Size::Grow(), .Primary = !IsPlaying() }))
		{
			IsPlaying() ? Stop() : Play();
		}
		if (IsPlaying() && ui.Button(m_Paused ? "Resume" : "Pause", { .Width = UI::Size::Grow() }))
		{
			m_Paused = !m_Paused;
		}
		ui.EndRow();
		ui.LabelDim(IsPlaying() ? "Playing: changes are lost on Stop (Ctrl+P)" : "Editing (Ctrl+P to play)");

		ui.Separator();

		ui.LabelDim("Hierarchy");
		int crates = 0;
		for (Entity root : m_Scene.GetRootEntities())
		{
			// Crates come and go: summarise them instead of listing each one.
			if (root.GetName() == "Crate") { ++crates; continue; }
			DrawEntityTree(ui, root, 0);
		}
		if (crates > 0)
		{
			ui.LabelDim(std::to_string(crates) + " crate(s) falling");
		}

		ui.BeginRow();
		if (ui.Button("New", { .Width = UI::Size::Grow() })) CreateEntity();
		if (ui.Button("Duplicate", { .Width = UI::Size::Grow() })) DuplicateSelected();
		if (ui.Button("Delete", { .Width = UI::Size::Grow() })) DeleteSelected();
		ui.EndRow();

		// glTF / GLB import (paths: Models://, Assets:// or a disk path).
		ui.BeginRow();
		ui.InputText("###import", m_ImportPath, { .Placeholder = "Models://file.gltf" });
		if (ui.Button("Import", { .Height = 26.0f }))
		{
			ImportModel(m_ImportPath, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target);
		}
		ui.EndRow();

		ui.Separator();

		if (!IsPlaying())
		{
			ui.BeginRow();
			const std::string undo = "Undo (" + std::to_string(m_History.GetUndoCount()) + ")###undo";
			const std::string redo = "Redo (" + std::to_string(m_History.GetRedoCount()) + ")###redo";
			if (ui.Button(undo, { .Width = UI::Size::Grow() })) Undo();
			if (ui.Button(redo, { .Width = UI::Size::Grow() })) Redo();
			ui.EndRow();
		}

		ui.BeginRow();
		if (ui.Button("Save", { .Width = UI::Size::Grow(), .Primary = !IsPlaying() })) SaveScene();
		if (ui.Button("Load", { .Width = UI::Size::Grow() })) LoadScene();
		if (ui.Button("Reset", { .Width = UI::Size::Grow() })) ResetScene();
		ui.EndRow();
		if (!m_SceneStatus.empty())
		{
			ui.LabelDim((m_Dirty ? "* " : "") + m_SceneStatus + "  (Ctrl+S / Ctrl+L)");
		}

		// Scene-wide rendering: exposure, tone mapping, bloom (saved with the scene).
		ui.Separator();
		ui.Toggle("Environment", m_ShowEnvironment);
		if (m_ShowEnvironment)
		{
			ui.PushID("environment");
			SceneEnvironment& environment = m_Scene.GetEnvironment();
			ui.DragFloat("Exposure", environment.Exposure, 0.01f, 0.0f, 16.0f);
			ui.BeginRow();
			for (ToneMapping mode : { ToneMapping::None, ToneMapping::Neutral, ToneMapping::ACES })
			{
				if (ui.Button(ToString(mode), { .Width = UI::Size::Grow(), .Primary = environment.Tonemapper == mode, .Height = 24.0f }))
				{
					environment.Tonemapper = mode;
				}
			}
			ui.EndRow();
			ui.Checkbox("Bloom", environment.Bloom);
			if (environment.Bloom)
			{
				ui.SliderFloat("Bloom intensity", environment.BloomIntensity, 0.0f, 0.5f, "%.3f");
				ui.DragFloat("Bloom threshold", environment.BloomThreshold, 0.01f, 0.0f, 20.0f);
			}
			ui.PopID();
		}

		// Script errors (cleared on fix + reload).
		const auto& errors = m_Scripts.GetErrors();
		if (!errors.empty())
		{
			ui.Separator();
			ui.LabelColored("Script errors", UI::Color::Hex(0xFF6B6B));
			for (size_t i = 0; i < std::min<size_t>(errors.size(), 3); ++i)
			{
				ui.TextWrapped("[" + errors[i].Source + "] " + errors[i].Message);
			}
			if (ui.Button("Clear errors"))
			{
				m_Scripts.ClearErrors();
			}
		}

		ui.EndWindow();
	}

	// ------------------------------------------------------------------------------------------------
	// Viewport tools: picking and overlay lines
	// ------------------------------------------------------------------------------------------------

	// Camera the main view renders from this frame (editor camera, or the scene's primary camera).
	void GetViewCamera(float aspect, glm::mat4& view, glm::mat4& projection)
	{
		if (!IsPlaying())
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
	bool GetMouseRay(Ray& ray)
	{
		IWindow& window = Application::Get().GetWindow();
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

	void PickUnderCursor()
	{
		Ray ray;
		if (!GetMouseRay(ray))
		{
			return;
		}
		const PickResult hit = PickEntity(m_Scene, ray);

		// Children are picked directly; clicking empty sky clears the selection.
		m_Selected = hit.Hit;
	}

	void DrawEditorOverlay(float aspect)
	{
		if (!IsPlaying())
		{
			// Grid around the point the editor camera looks at, just above y = 0 (no z-fighting with the ground).
			const glm::vec3 center(m_EditorCamera.Target.x, 0.01f, m_EditorCamera.Target.z);
			m_Renderer->DrawGrid(center, 20.0f, 1.0f, { 0.85f, 0.88f, 0.95f, 0.35f });

			// Invisible objects (cameras, lights) get a dimmed symbol so they can be seen and clicked.
			const glm::vec4 dim(0.95f, 0.95f, 0.75f, 0.55f);
			for (auto [handle, camera] : m_Scene.View<CameraComponent>().each())
			{
				if (m_Scene.Wrap(handle) != m_Selected) m_Renderer->DrawEntityShape(m_Scene, m_Scene.Wrap(handle), dim, aspect);
			}
			for (auto [handle, light] : m_Scene.View<DirectionalLightComponent>().each())
			{
				if (m_Scene.Wrap(handle) != m_Selected) m_Renderer->DrawEntityShape(m_Scene, m_Scene.Wrap(handle), dim, aspect);
			}
			for (auto [handle, light] : m_Scene.View<PointLightComponent>().each())
			{
				if (m_Scene.Wrap(handle) != m_Selected) m_Renderer->DrawEntityShape(m_Scene, m_Scene.Wrap(handle), dim, aspect);
			}
			for (auto [handle, light] : m_Scene.View<SpotLightComponent>().each())
			{
				if (m_Scene.Wrap(handle) != m_Selected) m_Renderer->DrawEntityShape(m_Scene, m_Scene.Wrap(handle), dim, aspect);
			}
		}

		// The selection follows the object's shape: mesh edges, camera frustum, light symbol.
		if (m_Selected)
		{
			m_Renderer->DrawEntityShape(m_Scene, m_Selected, { 1.0f, 0.62f, 0.15f, 1.0f }, aspect);

			if (!IsPlaying())
			{
				m_Gizmo.Draw(*m_Renderer, m_Scene, m_Selected, m_EditorCamera.GetPosition());
			}
		}
	}

	// ------------------------------------------------------------------------------------------------
	// Editing: entities and components (allowed while playing too; Stop discards those changes)
	// ------------------------------------------------------------------------------------------------
	void CreateEntity()
	{
		Entity e = m_Scene.CreateEntity("Entity");
		e.GetTransform().Position = IsPlaying() ? glm::vec3(0.0f, 1.0f, 0.0f) : m_EditorCamera.Target;
		auto& renderer = e.AddComponent<MeshRendererComponent>();
		renderer.MeshAsset = m_Assets->GetMeshes().Get("cube");
		m_Selected = e;
	}

	static constexpr const char* kSampleModel = "Models://Table/table.gltf";

	// Places a glTF model in the scene; returns its root entity (invalid when it fails to load).
	Entity ImportModel(const std::string& path, const glm::vec3& position)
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

	void DuplicateSelected()
	{
		if (!m_Selected) return;
		if (Entity copy = SceneSerializer::Duplicate(m_Scene, m_Selected, GetSerializerContext()))
		{
			copy.GetComponent<TagComponent>().Name += " Copy";
			copy.GetTransform().Position.x += 1.0f;   // side by side, not hidden inside the original
			m_Selected = copy;
		}
	}

	void DeleteSelected()
	{
		if (!m_Selected) return;
		m_Scene.DestroyEntity(m_Selected);   // with its children, at the end of the frame
		m_Selected = {};
	}

	static void ColorSliders(UI::Context& ui, float* rgb)
	{
		ui.SliderFloat("Red", rgb[0], 0.0f, 1.0f);
		ui.SliderFloat("Green", rgb[1], 0.0f, 1.0f);
		ui.SliderFloat("Blue", rgb[2], 0.0f, 1.0f);
	}

	// Component section header with a remove button. Returns false once removed.
	template<typename T>
	bool ComponentHeader(UI::Context& ui, const char* title, bool removable = true)
	{
		ui.Separator();
		ui.BeginRow();
		ui.Label(title);
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		const bool remove = removable && ui.Button("Remove", { .Height = 22.0f });
		ui.EndRow();
		if (remove)
		{
			m_Selected.RemoveComponent<T>();
			return false;
		}
		return true;
	}

	void DrawInspectorWindow(UI::Context& ui)
	{
		UI::WindowOptions options;
		options.Position = { 296.0f, 50.0f };
		options.Width = 320.0f;
		options.MaxHeight = 560.0f;

		if (!ui.BeginWindow("Inspector", nullptr, options))
		{
			return;
		}

		if (!m_Selected)
		{
			ui.LabelDim("Select an entity in the Scene window");
			ui.EndWindow();
			return;
		}

		// Per-entity widget ids: switching selection never carries a text edit over.
		ui.PushID(static_cast<int32>(entt::to_integral(m_Selected.GetHandle())));

		ui.InputText("Name", m_Selected.GetComponent<TagComponent>().Name, { .MaxLength = 48 });

		// Transform (rotation edited in degrees).
		ComponentHeader<TransformComponent>(ui, "Transform", false);
		TransformComponent& t = m_Selected.GetTransform();
		ui.DragFloat3("Position", &t.Position.x, 0.02f);
		glm::vec3 degrees = glm::degrees(t.Rotation);
		if (ui.DragFloat3("Rotation", &degrees.x, 0.5f, "%.1f"))
		{
			t.Rotation = glm::radians(degrees);
		}
		ui.DragFloat3("Scale", &t.Scale.x, 0.01f);

		if (m_Selected.HasComponent<MeshRendererComponent>() && ComponentHeader<MeshRendererComponent>(ui, "Mesh Renderer"))
		{
			ui.PushID("mesh");
			auto& renderer = m_Selected.GetComponent<MeshRendererComponent>();
			MeshLibrary& meshes = m_Assets->GetMeshes();
			const std::string current = meshes.FindName(renderer.MeshAsset);
			ui.BeginRow();
			for (const std::string& name : meshes.GetNames())
			{
				if (name.find('#') != std::string::npos) continue;   // model parts: listed below when used
				if (ui.Button(name, { .Width = UI::Size::Grow(), .Primary = name == current, .Height = 24.0f }))
				{
					renderer.MeshAsset = meshes.Get(name);
				}
			}
			ui.EndRow();
			if (current.find('#') != std::string::npos) ui.LabelDim(current);
			ColorSliders(ui, &renderer.Color.r);

			ui.SliderFloat("Metallic", renderer.Metallic, 0.0f, 1.0f);
			ui.SliderFloat("Roughness", renderer.Roughness, 0.0f, 1.0f);
			ui.LabelDim("Emissive");
			ui.PushID("emissive");
			ColorSliders(ui, &renderer.Emissive.r);
			ui.PopID();
			ui.DragFloat("Emissive strength", renderer.EmissiveStrength, 0.05f, 0.0f, 100.0f);

			// Textures: pick a slot, then any loaded texture of the right kind (colour or
			// linear data), or load a file by path.
			ui.LabelDim("Textures");
			ui.BeginRow();
			for (size_t i = 0; i < kMaterialTextureSlots.size(); ++i)
			{
				const MaterialTextureSlot& slot = kMaterialTextureSlots[i];
				std::string label = std::string(slot.Label) + (renderer.*slot.Member ? " *" : "") + "###slot_" + slot.Key;
				if (ui.Button(label, { .Width = UI::Size::Grow(), .Primary = i == m_TextureSlot, .Height = 24.0f }))
				{
					m_TextureSlot = i;
				}
			}
			ui.EndRow();

			const MaterialTextureSlot& slot = kMaterialTextureSlots[std::min(m_TextureSlot, kMaterialTextureSlots.size() - 1)];
			Ref<RHITexture>& slotTexture = renderer.*slot.Member;
			TextureLibrary& textures = m_Assets->GetTextures();
			const std::string currentTexture = textures.FindName(slotTexture);
			ui.BeginRow();
			if (ui.Button("None###tex_none", { .Width = UI::Size::Grow(), .Primary = !slotTexture, .Height = 24.0f }))
			{
				slotTexture = nullptr;
			}
			for (const std::string& name : textures.GetNames())
			{
				if (AssetManager::IsLinearName(name) == slot.SRGB) continue;
				const std::string file(AssetManager::StripLinear(name));
				const size_t slash = file.find_last_of("/#");
				const std::string label = (slash == std::string::npos ? file : file.substr(slash + 1)) + "###tex_" + name;
				if (ui.Button(label, { .Width = UI::Size::Grow(), .Primary = name == currentTexture, .Height = 24.0f }))
				{
					slotTexture = textures.Get(name);
				}
			}
			ui.EndRow();
			ui.BeginRow();
			ui.InputText("###texpath", m_TexturePath, { .Placeholder = "Textures://file.png" });
			if (ui.Button("Load", { .Height = 26.0f }))
			{
				const std::string name = slot.SRGB ? m_TexturePath : AssetManager::LinearName(m_TexturePath);
				if (Ref<RHITexture> texture = m_Assets->LoadTexture(name)) slotTexture = texture;
				else m_SceneStatus = "Cannot load " + m_TexturePath + " (see the log)";
			}
			ui.EndRow();
			if (slot.Member == &MaterialParams::NormalMap && slotTexture)
			{
				ui.DragFloat("Normal scale", renderer.NormalScale, 0.01f, 0.0f, 4.0f);
			}
			if (slot.Member == &MaterialParams::OcclusionMap && slotTexture)
			{
				ui.SliderFloat("Occlusion", renderer.OcclusionStrength, 0.0f, 1.0f);
			}
			ui.PopID();
		}

		if (m_Selected.HasComponent<CameraComponent>() && ComponentHeader<CameraComponent>(ui, "Camera"))
		{
			ui.PushID("camera");
			auto& camera = m_Selected.GetComponent<CameraComponent>();
			float fov = glm::degrees(camera.FovY);
			if (ui.DragFloat("Field of view", fov, 0.2f, 10.0f, 120.0f, "%.1f")) camera.FovY = glm::radians(fov);
			ui.DragFloat("Near", camera.Near, 0.002f, 0.01f, 10.0f, "%.3f");
			ui.DragFloat("Far", camera.Far, 1.0f, 1.0f, 5000.0f, "%.0f");
			ui.Checkbox("Primary", camera.Primary);
			ui.PopID();
		}

		if (m_Selected.HasComponent<DirectionalLightComponent>() && ComponentHeader<DirectionalLightComponent>(ui, "Directional Light"))
		{
			ui.PushID("light");
			auto& light = m_Selected.GetComponent<DirectionalLightComponent>();
			ColorSliders(ui, &light.Color.r);
			ui.DragFloat("Intensity", light.Intensity, 0.01f, 0.0f, 20.0f);
			ui.SliderFloat("Ambient", light.Ambient, 0.0f, 1.0f);
			ui.Checkbox("Cast shadows", light.CastShadows);
			if (light.CastShadows) ui.DragFloat("Shadow distance", light.ShadowDistance, 0.5f, 1.0f, 500.0f, "%.0f");
			ui.PopID();
		}

		if (m_Selected.HasComponent<PointLightComponent>() && ComponentHeader<PointLightComponent>(ui, "Point Light"))
		{
			ui.PushID("point");
			auto& light = m_Selected.GetComponent<PointLightComponent>();
			ColorSliders(ui, &light.Color.r);
			ui.DragFloat("Intensity", light.Intensity, 0.05f, 0.0f, 200.0f);
			ui.DragFloat("Range", light.Range, 0.05f, 0.1f, 200.0f);
			ui.PopID();
		}

		if (m_Selected.HasComponent<SpotLightComponent>() && ComponentHeader<SpotLightComponent>(ui, "Spot Light"))
		{
			ui.PushID("spot");
			auto& light = m_Selected.GetComponent<SpotLightComponent>();
			ColorSliders(ui, &light.Color.r);
			ui.DragFloat("Intensity", light.Intensity, 0.05f, 0.0f, 200.0f);
			ui.DragFloat("Range", light.Range, 0.05f, 0.1f, 200.0f);
			float inner = glm::degrees(light.InnerAngle);
			float outer = glm::degrees(light.OuterAngle);
			if (ui.SliderFloat("Inner angle", inner, 0.0f, 89.0f, "%.0f")) light.InnerAngle = glm::radians(std::min(inner, outer));
			if (ui.SliderFloat("Outer angle", outer, 1.0f, 89.0f, "%.0f")) light.OuterAngle = glm::radians(std::max(outer, inner));
			ui.PopID();
		}

		// Scripts are attached / renamed in edit mode only: running instances are tied to their class.
		if (m_Selected.HasComponent<ScriptComponent>() && ComponentHeader<ScriptComponent>(ui, "Script", !IsPlaying()))
		{
			ui.PushID("script");
			auto& script = m_Selected.GetComponent<ScriptComponent>();
			if (IsPlaying())
			{
				ui.LabelDim(script.ClassName + "  (Sandbox/Scripts)");
			}
			else
			{
				ui.InputText("Class", script.ClassName, { .Placeholder = "e.g. Rotator" });
			}
			ui.PopID();
		}

		// Add the components the entity doesn't have yet.
		ui.Separator();
		ui.LabelDim("Add component");
		ui.BeginRow();
		if (!m_Selected.HasComponent<MeshRendererComponent>() && ui.Button("Mesh", { .Width = UI::Size::Grow(), .Height = 24.0f }))
		{
			m_Selected.AddComponent<MeshRendererComponent>().MeshAsset = m_Assets->GetMeshes().Get("cube");
		}
		if (!m_Selected.HasComponent<CameraComponent>() && ui.Button("Camera", { .Width = UI::Size::Grow(), .Height = 24.0f }))
		{
			m_Selected.AddComponent<CameraComponent>().Primary = false;   // don't steal the view
		}
		if (!m_Selected.HasComponent<DirectionalLightComponent>() && ui.Button("Sun", { .Width = UI::Size::Grow(), .Height = 24.0f }))
		{
			m_Selected.AddComponent<DirectionalLightComponent>();
		}
		if (!m_Selected.HasComponent<PointLightComponent>() && ui.Button("Point", { .Width = UI::Size::Grow(), .Height = 24.0f }))
		{
			m_Selected.AddComponent<PointLightComponent>();
		}
		if (!m_Selected.HasComponent<SpotLightComponent>() && ui.Button("Spot", { .Width = UI::Size::Grow(), .Height = 24.0f }))
		{
			m_Selected.AddComponent<SpotLightComponent>();
		}
		if (!IsPlaying() && !m_Selected.HasComponent<ScriptComponent>() && ui.Button("Script", { .Width = UI::Size::Grow(), .Height = 24.0f }))
		{
			m_Selected.AddComponent<ScriptComponent>("Rotator");
		}
		ui.EndRow();

		ui.PopID();
		ui.EndWindow();
	}

	void DrawSettingsWindow(UI::Context& ui)
	{
		RHIDevice& device = Application::Get().GetDevice();

		UI::WindowOptions options;
		options.Position = { 630.0f, 50.0f };
		options.Width = 300.0f;
		options.MaxHeight = 360.0f;

		if (!ui.BeginWindow("Settings", &m_ShowSettings, options))
		{
			return;
		}

		ui.Toggle("Pause simulation", m_Paused);

		bool vsync = device.IsVSync();
		if (ui.Toggle("VSync", vsync))
		{
			device.SetVSync(vsync);
		}

		ui.Checkbox("Render in viewport panel (ImGui)", m_RenderInViewport);
		ui.Checkbox("Anti-aliasing (FXAA)", m_AntiAliasing);

		ui.Separator();
		ui.InputText("Player name", m_PlayerName, { .Placeholder = "Enter your name", .MaxLength = 24 });
		ui.InputText("Chat", m_ChatInput, { .Placeholder = "Type and press Enter" });
		if (ui.IsLastItemSubmitted() && !m_ChatInput.empty())
		{
			m_ChatLog.push_back((m_PlayerName.empty() ? std::string("Player") : m_PlayerName) + ": " + m_ChatInput);
			if (m_ChatLog.size() > 4) m_ChatLog.erase(m_ChatLog.begin());
			m_ChatInput.clear();
			ui.SetKeyboardFocus("Chat");
		}
		for (const std::string& line : m_ChatLog)
		{
			ui.LabelDim(line);
		}

		ui.Separator();
		ui.BeginRow();
		if (ui.Button("Rebuild scripts", { .Width = UI::Size::Grow() }))
		{
			m_Scripts.RequestRebuild();
		}
		if (ui.Button("Reload shaders", { .Width = UI::Size::Grow() }))
		{
			Application::Get().GetShaderLibrary().ReloadAll();
		}
		if (ui.Button(m_LightTheme ? "Dark theme" : "Light theme", { .Width = UI::Size::Grow(), .Primary = true }))
		{
			m_LightTheme = !m_LightTheme;
			ui.SetTheme(m_LightTheme ? UI::Theme::Light() : UI::Theme::Dark());
		}
		ui.EndRow();

		ui.EndWindow();
	}

	// ------------------------------------------------------------------------------------------------
	// ImGui debug tools
	// ------------------------------------------------------------------------------------------------
	void DrawMenuBar()
	{
		if (!ImGui::BeginMainMenuBar())
		{
			return;
		}

		if (ImGui::BeginMenu("File"))
		{
			if (ImGui::MenuItem("Reload shaders", "F5")) Application::Get().GetShaderLibrary().ReloadAll();
			ImGui::Separator();
			if (ImGui::MenuItem("Quit", "Esc")) Application::Get().Close();
			ImGui::EndMenu();
		}

		if (ImGui::BeginMenu("Windows"))
		{
			ImGui::MenuItem("Engine stats", nullptr, &m_ShowStats);
			ImGui::MenuItem("Shader hot reload", nullptr, &m_ShowReloads);
			ImGui::MenuItem("Render in viewport panel", nullptr, &m_RenderInViewport);
			ImGui::MenuItem("Engine UI settings", "F2", &m_ShowSettings);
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
		ImGui::Text("Bindless  %u textures / %u samplers / %u buffers", caps.MaxBindlessTextures, caps.MaxBindlessSamplers, caps.MaxBindlessBuffers);

		ImGui::SeparatorText("Scene");
		const SceneRenderStats& stats = m_Renderer->GetStats();
		ImGui::Text("%u entities, %u draw calls (+%u shadow), %u post passes, %zu scripts", stats.Entities, stats.DrawCalls, stats.ShadowDrawCalls, stats.PostPasses, m_Scripts.GetRunningScriptCount());
		ImGui::Checkbox("Pause simulation", &m_Paused);
		ImGui::ColorEdit3("Clear colour", m_ClearColor);

		ImGui::End();
	}

	void DrawReloadPanel()
	{
		const ImGuiViewport* main = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(ImVec2(main->WorkPos.x + main->WorkSize.x - 16.0f, main->Pos.y + ImGui::GetFrameHeight() + 16.0f), ImGuiCond_FirstUseEver, ImVec2(1.0f, 0.0f));
		ImGui::SetNextWindowSize(ImVec2(main->WorkSize.x * 0.35f, main->WorkSize.y * 0.45f), ImGuiCond_FirstUseEver);
		ImGui::Begin("Shader hot reload", &m_ShowReloads);

		ImGui::TextDisabled("Edit any file in Content/Assets/Shaders and save.");
		if (ImGui::Button("Reload all (F5)")) Application::Get().GetShaderLibrary().ReloadAll();
		ImGui::Separator();

		if (m_ReloadLog.empty()) ImGui::TextDisabled("No reload yet.");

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
		m_ViewportSize.Width = static_cast<uint32>(std::max(0.0f, available.x * scale.x));
		m_ViewportSize.Height = static_cast<uint32>(std::max(0.0f, available.y * scale.y));

		if (m_Viewport)
		{
			ImGui::Image(ImTextureRef(UI::ToImTextureID(m_Viewport.get())), available);
		}

		ImGui::End();
		ImGui::PopStyleVar();
	}

private:
	// Destruction order matters: the scene (declared after) is destroyed first, and
	// stops its scripts while the script module of the ScriptEngine is still loaded.
	ScriptEngine m_Scripts;
	Scene m_Scene;
	std::unique_ptr<SceneRenderer> m_Renderer;
	std::unique_ptr<AssetManager> m_Assets;   // meshes, textures, models (loaded on demand)
	std::string m_ImportPath = "Models://Table/table.gltf";
	std::string m_TexturePath = "Textures://dwall.jpg";
	size_t m_TextureSlot = 0;
	bool m_ShowEnvironment = false;
	bool m_AntiAliasing = true;   // inspector: index in kMaterialTextureSlots

	std::string m_SceneStatus;   // last save / load result, shown in the Scene window

	bool m_Playing = false;
	SceneSerializer::Json m_EditSnapshot;   // scene as edited, restored by Stop()

	SceneHistory m_History;              // undo / redo (edit mode)
	SceneSerializer::Json m_SavedState;   // last saved / loaded state, for the unsaved marker
	float m_HistoryTimer = 0.0f;
	bool m_Dirty = false;
	EditorCamera m_EditorCamera;
	TransformGizmo m_Gizmo;              // W move / E rotate / R scale (edit mode)

	Entity m_Selected;
	Ref<RHITexture> m_Viewport;
	Extent2D m_ViewportSize;

	uint64 m_ReloadListener = 0;
	std::deque<ShaderReloadEvent> m_ReloadLog;

	bool m_Paused = false;
	float m_ClearColor[3] = { 0.42f, 0.55f, 0.72f };   // linear sky blue

	bool m_ShowSettings = false;  // F2
	bool m_ShowStats = false;
	bool m_ShowReloads = false;
	bool m_ShowDemo = false;
	bool m_RenderInViewport = false;
	bool m_LightTheme = false;

	std::string m_PlayerName = "Player";
	std::string m_ChatInput;
	std::vector<std::string> m_ChatLog;
};

class SandboxApp final : public Application
{
public:
	explicit SandboxApp(const ApplicationSpecification& spec) : Application(spec)
	{
		PushLayer<GameLayer>();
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
