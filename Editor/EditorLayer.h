#ifndef EDITOR_LAYER_H__INCLUDED
#define EDITOR_LAYER_H__INCLUDED

#include <deque>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <memory>
#include <string>
#include <map>
#include <vector>

#include <Audio/AudioEngine.h>
#include "EditorStyle.h"
#include <Core/Logging/LogHistory.h>
#include <Engine/EditorCamera.h>
#include <Engine/SceneRuntime.h>
#include <Engine/Layer.h>
#include <Render/Assets/AssetManager.h>
#include <Render/Shaders/ShaderLibrary.h>
#include <Scene/Animation.h>
#include <Scene/Particles.h>
#include <Scene/Physics.h>
#include <Scene/Prefab.h>
#include <Scene/Navigation.h>
#include <Scene/Scene.h>
#include <Scene/SceneHistory.h>
#include <Scene/ScenePicking.h>
#include <Scene/SceneRenderer.h>
#include <Scene/SceneSerializer.h>
#include <Scene/TransformGizmo.h>
#include <Scripting/ScriptEngine.h>
#include <UI/Native/UITypes.h>

namespace TNgine
{
	class EditorLayer;
	class ThumbnailCache;

	// What a game gives the editor: where its scene lives, its scripts, its default scene
	// and its own UI. Everything else (play / stop, undo, picking, gizmos, panels) is the editor's.
	struct EditorSettings
	{
		std::string ScenePath = "Scenes://Untitled.tscene";   // saved / loaded with Ctrl+S / Ctrl+L
		std::string SceneName = "Untitled";                   // name of a new (default) scene
		std::string SelectOnLoad;                             // entity selected after loading (by name)
		ScriptModuleDesc Scripts;                             // Name empty: no script module
		bool PlayOnStart = false;                             // a game: start in play mode
		std::string PlayHint;                                 // HUD line while playing (controls)
		bool ShowAssets = false;                              // Assets window open at start (floating layout)
		// Unity / Unreal style: toolbar, hierarchy, viewport, inspector and content browser as
		// panels. false: the scene fills the window and the tools are floating windows.
		bool DockedLayout = true;

		// Fills an empty scene: first run (no saved file) and the Reset button.
		// Not set: a starter scene (sun, camera, ground).
		std::function<void(EditorLayer&)> BuildDefaultScene;
		// Extra engine UI drawn every frame (game HUD, windows).
		std::function<void(EditorLayer&, UI::Context&)> DrawGameUI;
		// Extra content at the end of the Settings window (F2).
		std::function<void(EditorLayer&, UI::Context&)> DrawSettings;
	};

	// The TNgine editor as a layer: push it in any Application to edit and play a scene.
	//
	//   EditorSettings settings;
	//   settings.ScenePath = "Scenes://MyGame.tscene";
	//   settings.BuildDefaultScene = [](EditorLayer& editor) { editor.CreateMeshEntity("Ground", "plane", {}, glm::vec4(1.0f)); };
	//   PushLayer<EditorLayer>(settings);
	//
	// Edit mode: free camera (RMB orbit, MMB pan, wheel), click to select, W / E / R gizmo,
	// Ctrl+Z / Ctrl+Y undo, Ctrl+D duplicate, Del delete, Ctrl+S / Ctrl+L save / load.
	// Ctrl+P plays the scene (scripts run) and stops it again, restoring the edited state.
	class EditorLayer final : public Layer
	{
	public:
		explicit EditorLayer(EditorSettings settings);
		~EditorLayer() override;

		void OnAttach() override;
		void OnDetach() override;
		void OnUpdate(Timestep dt) override;
		void OnRender(RHICommandList& cmd) override;
		void OnUI(UI::Context& ui) override;

		// ---- For games and tools ----
		Scene& GetScene() { return m_Scene; }
		AssetManager& GetAssets() { return *m_Assets; }
		SceneRenderer& GetRenderer() { return *m_Renderer; }
		ScriptEngine& GetScripts() { return m_Scripts; }
		Physics::PhysicsWorld& GetPhysics() { return m_Runtime.GetPhysics(); }
		SceneRuntime& GetRuntime() { return m_Runtime; }

		// Sound preview in edit mode (inspector, content browser); none: stops it.
		void PreviewSound(const std::string& path);
		// An entity playing the sound (or the sound given to `onto`): long files loop flat (ambience),
		// short ones are 3D one-shots.
		Entity CreateAudioSource(const std::string& path, const glm::vec3& position, Entity parent = {}, Entity onto = {});
		bool IsPreviewing(const std::string& path) const;
		const EditorSettings& GetSettings() const { return m_Settings; }

		// How Play shows the game (Unity / Unreal): in the viewport (Game tab), with the panels
		// hidden, or in a separate Game window while the viewport keeps the editor camera.
		enum class PlayMode { InViewport, Maximized, GameWindow };

		bool IsPlaying() const { return m_Playing; }
		// The game gets the keyboard and the mouse (scripts) only while it has the focus:
		// a click in the game view gives it, Escape or a click in the editor takes it back.
		bool HasGameFocus() const { return m_GameFocus; }
		bool IsPaused() const { return m_Paused; }
		void Play();
		void Stop();

		// Selection: one primary entity (inspector, gizmo) and possibly more (Ctrl / Shift click).
		Entity GetSelected() const { return m_Selected; }
		void Select(Entity entity) { m_Selected = entity; }
		std::vector<Entity> GetSelection() const;     // primary first
		bool IsSelected(Entity entity) const;

		bool SaveScene();
		bool LoadScene();
		void ResetScene();

		// Scene files: "Scenes://Level.tscene" (or a disk path).
		const std::string& GetScenePath() const { return m_Settings.ScenePath; }
		bool OpenScene(const std::string& path);         // keeps the current scene when it fails
		void NewScene(const std::string& path);          // starter scene, saved on the next Ctrl+S
		bool SaveSceneAs(const std::string& path);

		// Helpers for building scenes.
		Entity CreateMeshEntity(const std::string& name, const std::string& mesh, const glm::vec3& position, const glm::vec4& color, Entity parent = {});
		Entity ImportModel(const std::string& path, const glm::vec3& position);   // glTF; invalid entity on failure
		Entity InstantiatePrefab(const std::string& path, const glm::vec3& position, Entity parent = {});
		// Models and prefabs from the content browser dropped on the hierarchy: under `parent`
		// (at its origin), or at the scene root at the camera target. Several paths: one per line.
		void PlaceAssetsIn(const std::string& paths, Entity parent);
		bool SavePrefab(Entity root, const std::string& path);                    // "Prefabs://Name.tprefab"
		// "Empty", "Cube", "Sphere", "Plane", "Directional Light", "Point Light", "Spot Light", "Camera".
		Entity CreatePrimitive(const std::string& kind, Entity parent = {});
		void FocusSelected();     // F: the editor camera frames the selection
		void FrameAll();          // Shift+F: frames every active mesh (big flat grounds left out)
		void DropToFloor();       // End: the selection falls onto what is below it (or y = 0)
		void CopySelected();      // Ctrl+C (with its children)
		void PasteEntities();     // Ctrl+V
		PrefabLibrary& GetPrefabs() { return m_Prefabs; }

		// Prefab instances (roots with a PrefabInstanceComponent)
		Entity PrefabRootOf(Entity entity) const;          // the entity or the parent that is a prefab copy
		bool ApplyPrefab(Entity root);                     // save it as its prefab, then update the other copies
		Entity RevertPrefab(Entity root);                  // replace it with a fresh copy (same place)
		const SceneSerializer::Json* GetPrefabData(const std::string& path);   // the prefab as saved (cached; null when unreadable)
		int UpdatePrefabInstances(const std::string& path, Entity except);   // fresh copies for every other one

	private:
		// Scene file, history
		std::filesystem::path GetSceneFile() const;
		SceneSerializerContext GetSerializerContext() const;
		void DiscardPlay();
		void BuildStarterScene();
		bool ConfirmDiscard(const std::string& action);
		void ResetHistory();
		void CaptureHistoryWhenIdle(float dt);
		void ApplyHistory(bool redo);
		bool CaptureNamed();                          // Capture() + the step's name
		void Undo() { ApplyHistory(false); }
		void Redo() { ApplyHistory(true); }

		// Viewport tools
		void GetViewCamera(float aspect, glm::mat4& view, glm::mat4& projection);
		bool GetMouseRay(Ray& ray);
		void PickUnderCursor();
		void DrawEditorOverlay(float aspect);
		void EnsureViewport(RHIDevice& device);

		// Editing
		void CreateEntity();
		void SyncSelection();                         // m_Selected set elsewhere: it becomes the only one
		void ClickSelect(Entity entity, bool ctrl, bool shift);
		void ApplyGroupTransform(const glm::mat4& before, const glm::mat4& after, bool includePrimary = false);   // gizmo on several
		bool UsesCenterGizmo() const;                 // several selected and Center mode: the gizmo is the group's
		void PlaceGizmoProxy();                       // the hidden pivot at the selection's centre
		void UpdateMarquee(bool pressedInView);       // box selection in the viewport
		glm::vec2 MouseInViewport() const;            // UI units, relative to the viewport panel
		void DuplicateSelected();
		void DeleteSelected();

		// Engine UI panels
		void DrawHud(UI::Context& ui, bool docked);
		// Hierarchy (EditorHierarchy.cpp)
		void DrawHierarchy(UI::Context& ui);
		void DrawEntityRow(UI::Context& ui, Entity entity, int depth, bool recursive, bool odd);
		void DrawHierarchyMenus(UI::Context& ui);
		void HandleHierarchyBackground(UI::Context& ui, std::string_view boxId);
		void BeginRename(Entity entity);
		void DrawSceneWindow(UI::Context& ui);
		void DrawSceneContents(UI::Context& ui, bool docked);
		void DrawInspectorContents(UI::Context& ui);
		void DrawMultiInspector(UI::Context& ui);
		void DrawPrefabHeader(UI::Context& ui);
		void DrawScriptFields(UI::Context& ui, Entity entity, size_t slot = 0);
		void UpdateAudio();

		// Shared materials (.tmat): loaded once, kept equal on every renderer that names them,
		// saved shortly after an edit.
		MaterialParams* GetMaterial(const std::string& path);
		void SyncMaterials(float dt);
		bool SaveMaterialAs(Entity entity, const std::string& path);   // its renderer's material into a file, linked
		void AssignMaterial(Entity entity, const std::string& path);
		// Play mode: another scene replaces the running one (scripts' LoadScene); Stop still goes
		// back to the scene being edited.
		bool LoadGameScene(const std::string& path);

		// Build game: Builds/<name>/ next to the editor with the player (named after the game), the
		// content, the script module and game.json; run: start it. False with a status on failure.
		bool BuildGame(const std::string& name, bool run, bool reveal = true);
		std::string GetBuildFolder(const std::string& name) const;
		void DrawBuildMenu(UI::Context& ui);
		void DrawInputWindow(UI::Context& ui);
		void DrawAnimatorWindow(UI::Context& ui);   // the selected animator's states as a graph
		void DrawProfilerWindow(UI::Context& ui);   // where each frame's CPU time goes
		void CaptureInputBinding();
		void DrawGameGUI(UI::Context& ui, const UI::Rect& area);
		void DrawScriptClassPicker(UI::Context& ui, Entity entity, size_t slot = 0);
		void DrawNewScriptPopup(UI::Context& ui);
		void OpenNewScript(const std::vector<Entity>& targets);
		void OpenScriptSource(const std::string& className);
		// A section's title bar: folds it, remembers it by its title. menu: asked for its menu (null: none).
		bool FoldHeader(UI::Context& ui, const char* title, UI::Icon icon, UI::Color color, bool* menu = nullptr);
		void DrawComponentMenu(UI::Context& ui);
		void DrawAddComponentMenu(UI::Context& ui, const std::vector<Entity>& targets);
		template<typename T> void OnComponentHeaderRightClick(UI::Context& ui, const char* title, bool removable);
		template<typename T> bool MultiComponentHeader(UI::Context& ui, const char* title, const std::vector<Entity>& selection, bool removable = true);

		// Docked layout (EditorDock.cpp)
		void DrawDockedLayout(UI::Context& ui);
		void DrawToolbar(UI::Context& ui, float width);
		void DrawContentBrowser(UI::Context& ui, float height);
		void DrawBottomTabs(UI::Context& ui);
		void DrawMenuBar(UI::Context& ui, float width);
		void DrawStatusBar(UI::Context& ui, float width);
		void DrawCreateItems(UI::Context& ui);          // the things one can add to a scene, in a menu
		void DrawFolderTree(UI::Context& ui, float height);
		void DrawEnvironment(UI::Context& ui);          // the scene's light, sky, fog, picture
		enum class SceneDialog { None, New, SaveAs };
		void OpenSceneDialog(SceneDialog dialog);
		void DrawSceneDialog(UI::Context& ui);
		void InvalidateThumbnail(const std::string& path);
		void DrawConsole(UI::Context& ui, float height);
		// Docking (EditorDocking.cpp): the windows below as tabs of a panel, or floating.
		enum class DockArea : uint8 { Floating, Left, Right, Bottom };
		struct DockPanel
		{
			std::string Title;
			UI::Icon Icon = UI::Icon::None;
			bool* Shown = nullptr;
			void (EditorLayer::*Draw)(UI::Context&) = nullptr;
			DockArea Area = DockArea::Floating;
			bool WasShown = false;
		};
		void RegisterPanels();
		DockPanel* FindPanel(std::string_view title);
		// In place of BeginWindow / EndWindow for those windows: in a panel when docked there.
		bool BeginPanel(UI::Context& ui, const char* title, bool* open, const UI::WindowOptions& options);
		void EndPanel(UI::Context& ui);
		void AddPanelTabs(DockArea area, std::vector<EditorStyle::Tab>& tabs);
		// A panel's tabs: its own, then the windows docked in it. Returns which own one was clicked.
		int DockTabs(UI::Context& ui, std::string_view id, DockArea area, std::vector<EditorStyle::Tab> tabs, int active);
		bool DrawAreaPanel(UI::Context& ui, DockArea area);   // false: the panel shows one of its own tabs
		void DockPanelIn(DockPanel& panel, DockArea area);
		void DrawDockTargets(UI::Context& ui);
		std::string SaveDocking() const;
		void LoadDocking(const std::string& line);
		void DrawViewportOverlay(UI::Context& ui);
		void DrawViewModeLegend(UI::Context& ui);   // the colours of a heat view, and what they count
		void DrawViewTabs(UI::Context& ui);
		void DrawPlayMenu(UI::Context& ui);
		void DrawGameWindow(UI::Context& ui);
		// The main viewport shows the editor camera (scene view) rather than the game camera.
		// (The Game tab also works in edit mode: a preview through the scene's primary camera.)
		bool ShowsSceneView() const { return m_ViewMode == ViewMode::Scene || (m_Playing && m_PlayMode == PlayMode::GameWindow); }
		void SetGameFocus(bool focus);
		void DrawAssetMenu(UI::Context& ui);
		bool RenameAsset(const std::string& path, const std::string& newStem);
		bool DuplicateAsset(const std::string& path);
		bool DeleteAsset(const std::string& path);
		void DrawAssetTile(UI::Context& ui, const std::string& path);
		void DrawFolderTile(UI::Context& ui, const std::string& path, const std::string& label);
		bool IsAssetSelected(const std::string& path) const;
		void ClickSelectAsset(const std::string& path, bool ctrl, bool shift);
		std::vector<std::string> SelectedAssets() const;   // primary first
		std::string DragData(const std::string& path) const;   // the dragged tile, or the whole selection
		void DrawBreadcrumbs(UI::Context& ui);
		void DrawToasts(UI::Context& ui);
		void DrawHistoryMenu(UI::Context& ui);
		void DrawAssetInspector(UI::Context& ui, const std::string& path);
		void HandleNavigationKeys();
		UI::BoxStyle TileStyle(UI::Context& ui, const std::string& id, bool selected, bool dropHover) const;
		bool MoveAsset(const std::string& path, const std::string& folder);
		bool CreateFolder();
		void SaveEntityAsPrefabIn(Entity entity, const std::string& folder);
		void RefreshBrowser();
		void ActivateAsset(const std::string& path, const glm::vec3& position, Entity target);   // open / place / apply
		void DropAssetInViewport(const std::string& path);
		void DrawInspectorWindow(UI::Context& ui);
		void DrawSettingsWindow(UI::Context& ui);
		void DrawAssetsWindow(UI::Context& ui);
		template<typename T> bool ComponentHeader(UI::Context& ui, const char* title, bool removable = true);

		void DrawStatsWindow(UI::Context& ui);
		void DrawReloadWindow(UI::Context& ui);
		std::filesystem::path GetLayoutFile() const;

	private:
		EditorSettings m_Settings;

		// Destruction order matters: the scene (declared after) is destroyed first, and
		// stops its scripts while the script module of the ScriptEngine is still loaded.
		ScriptEngine m_Scripts;
		SceneRuntime m_Runtime;                   // the game while playing: animation, physics, scripts, sounds
		bool m_ShowFps = true;
		// Reflection probes waiting to be baked (by UUID), and the one rendered last frame (read back now).
		std::vector<uint64> m_ProbeBakes;
		uint64 m_ProbeCaptured = 0;
		std::unique_ptr<SceneRenderer> m_ProbeRenderer;
		void BakeProbes(bool all);   // the selected one, or every one of the scene
		void UpdateProbeBakes();     // a capture of last frame read back, made a panorama, saved
		SceneViewMode m_SceneViewMode = SceneViewMode::Lit;   // what the scene view shows (Alt+2..7)
		bool m_ShowColliders = false;             // every collider, not only the selection's
		bool m_ShowNavigation = false;            // the walkable grid (and agents' paths while playing)
		Navigation::NavGrid m_NavPreview;         // baked in edit mode for the display
		float m_NavPreviewAge = 1e9f;
		AudioVoiceId m_PreviewVoice = 0;
		std::string m_PreviewPath;
		float m_MasterVolume = 1.0f;
		Scene m_Scene;
		std::unique_ptr<SceneRenderer> m_Renderer;
		std::unique_ptr<AssetManager> m_Assets;   // meshes, textures, models (loaded on demand)
		PrefabLibrary m_Prefabs;                  // .tprefab files, cached

		std::string m_ImportPath = "Models://Table/table.gltf";
		std::string m_TexturePath = "Textures://dwall.jpg";
		size_t m_TextureSlot = 0;                 // inspector: index in kMaterialTextureSlots
		std::string m_SceneStatus;                // last save / load result, shown in the Scene window
		std::string m_PendingDiscard;             // action waiting for a second click (unsaved changes)

		// Assets window
		bool m_ShowAssets = false;
		int m_AssetTab = 0;                       // scenes, models, textures
		std::vector<std::string> m_AssetList;
		bool m_AssetListValid = false;
		std::string m_ScenePathInput;             // new / save as

		bool m_Playing = false;
		bool m_Paused = false;
		bool m_StepFrame = false;                 // paused: run exactly one frame (Step button)
		bool m_StopRequested = false;             // a script quit the game (play mode stops at the start of the next frame)
		bool m_GameSceneRequested = false;        // a script asked for a scene (loaded at the start of the next frame)
		std::string m_GameSceneRequest;           // empty: the running one again
		std::string m_GameScenePath;              // the scene running in play mode
		struct MaterialEntry
		{
			MaterialParams Params;
			bool Failed = false;
			float DirtyFor = -1.0f;                // seconds since the last unsaved edit (< 0: saved)
		};
		std::unordered_map<std::string, MaterialEntry> m_Materials;
		float m_AnimationPreview = 0.0f;          // inspector timeline position (edit mode)
		std::unordered_map<std::string, SceneSerializer::Json> m_PrefabData;   // prefab files as saved (overrides)
		std::string m_BuildName;                  // Build game: the game's name (the scene's by default)
		bool m_BuildShowFps = false;
		SceneSerializer::Json m_EditSnapshot;     // scene as edited, restored by Stop()

		SceneHistory m_History;                   // undo / redo (edit mode)
		std::vector<std::string> m_HistoryNames;  // what each undo step did (oldest first), parallel to the undo stack
		std::vector<std::string> m_RedoNames;     // the redo stack's names (next first)
		SceneSerializer::Json m_SavedState;       // last saved / loaded state, for the unsaved marker
		float m_HistoryTimer = 0.0f;
		bool m_Dirty = false;

		EditorCamera m_EditorCamera;
		TransformGizmo m_Gizmo;                   // W move / E rotate / R scale (edit mode)
		Entity m_Selected;

		Ref<RHITexture> m_Viewport;               // the docked 3D view
		Extent2D m_ViewportSize;

		uint64 m_ReloadListener = 0;
		std::deque<ShaderReloadEvent> m_ReloadLog;

		float m_ClearColor[3] = { 0.42f, 0.55f, 0.72f };   // linear sky blue
		bool m_AntiAliasing = true;
		bool m_ShowEnvironment = false;
		int m_RightTab = 0;                       // inspector, world
		uint64 m_RightTabEntity = 0;              // a new selection brings the inspector back
		SceneDialog m_SceneDialog = SceneDialog::None;
		bool m_SceneDialogOpen = false;
		bool m_SceneDialogFocus = false;
		std::unordered_set<std::string> m_OpenFolders;                       // folder tree
		std::map<std::string, std::vector<std::string>> m_FolderTree;        // folder -> its folders (asked once)
		float m_FolderTreeWidth = 190.0f;
		bool m_ShowSettings = false;              // F2
		bool m_ShowInput = false;                 // the game's controls
		// Animator window
		bool m_ShowAnimator = false;
		uint64 m_AnimatorEntity = 0;              // the animator it shows (kept when a bone is selected)
		glm::vec2 m_GraphPan = glm::vec2(0.0f);
		int m_GraphState = -1;                    // selected: index in States (kAnyState: "any state")
		int m_GraphTransition = -1;               // or in Transitions
		int m_GraphLink = -1;                     // a transition being drawn from this state to the mouse
		int m_GraphMenu = -1;                     // the state its context menu is about
		glm::vec2 m_GraphMouse = glm::vec2(0.0f);
		static constexpr int kAnyState = 1000;
		bool m_ShowProfiler = false;              // Ctrl+7, like Unity
		// Terrain sculpting (the selected terrain's inspector picks the tool; left mouse paints).
		enum class TerrainTool : uint8 { None, Raise, Lower, Smooth, Flatten, Paint };
		TerrainTool m_TerrainTool = TerrainTool::None;
		float m_BrushRadius = 4.0f;               // metres
		float m_BrushStrength = 3.0f;             // metres per second (raise / lower), speed (smooth / flatten)
		int m_FoliageType = 0;                    // inspector: the foliage type unfolded
		int m_PaintLayer = 0;                     // Paint: the layer painted (-1: erase to the base)
		float m_PaintSlope = 30.0f;               // "Paint slopes": from this steepness (degrees)
		bool m_Sculpting = false;                 // a stroke in progress
		float m_FlattenTo = 0.0f;                 // Flatten: the height where the stroke started
		bool m_BrushVisible = false;              // the brush circle (under the cursor, on the terrain)
		glm::vec3 m_BrushPoint = glm::vec3(0.0f); // world
		// A terrain tool is picked and its terrain selected: no gizmo, the mouse sculpts.
		bool UsesTerrainTool() const { return m_TerrainTool != TerrainTool::None && m_Selected && m_SelectionSet.size() <= 1 && m_Selected.HasComponent<TerrainComponent>(); }
		bool UpdateTerrainBrush(float dt);        // true: the mouse is the brush's this frame
		struct GpuSectionTime { std::string Name; uint32 Depth = 0; float Average = 0.0f; float Last = 0.0f; uint32 Seen = 0; };
		std::vector<GpuSectionTime> m_GpuTimes;   // smoothed GPU scope times for the Profiler
		float m_GpuFrameAverage = 0.0f;
		int m_InputCapture = -1;                  // mapping waiting for a key / button (-1: none)
		bool m_InputCaptureNegative = false;
		float m_InputCaptureTime = 0.0f;
		bool m_ShowStats = false;
		bool m_ShowReloads = false;
		bool m_LightTheme = false;

		// Multi-selection (UUIDs; m_Selected is the primary and is in the set)
		std::vector<uint64> m_SelectionSet;
		std::string m_MultiNameBuffer;            // typed name for several entities with different names
		std::string m_AddComponentSearch;         // Add Component menu filter
		bool m_AddComponentFocus = false;
		std::string m_ScriptSearch;               // script class picker filter
		bool m_ScriptSearchFocus = false;
		bool m_OpenNewScript = false;             // open the New script popup next frame
		bool m_NewScriptFocus = false;
		std::string m_NewScriptName;
		std::string m_NewScriptError;
		std::vector<uint64> m_NewScriptTargets;   // entities that get the new script
		bool m_NewScriptReplaces = false;         // from a slot's class picker: it becomes that slot's class
		size_t m_NewScriptSlot = 0;
		std::string m_PendingScriptClass;         // created, waiting for the module to have it

		// Component values clipboard (header right-click: copy / paste / reset)
		std::string m_ComponentClipboardName;     // serializer name ("MeshRenderer"...)
		SceneSerializer::Json m_ComponentClipboard;
		std::string m_ContextComponent;           // right-clicked header (serializer name)
		std::string m_ContextComponentTitle;
		bool m_ContextComponentRemovable = true;
		std::function<void(Entity)> m_ContextComponentReset;
		std::function<void(Entity)> m_ContextComponentRemove;
		Entity m_SelectionPrimary;

		// Gizmo for several entities (Unity's Center mode): it drives a hidden pivot entity placed at
		// the selection's centre, in a scene of its own (not saved, not in the history); its change
		// is applied to every selected entity.
		bool m_PivotCenter = true;                // false: the gizmo sits on the primary entity (Pivot)
		Scene m_GizmoScene;
		Entity m_GizmoProxy;

		// Box selection: drag from empty space in the scene view
		bool m_MarqueeArmed = false;              // pressed in the view, not on the gizmo
		bool m_MarqueeActive = false;             // moved far enough: a box, not a click
		glm::vec2 m_MarqueeStart = glm::vec2(0.0f);
		glm::vec2 m_MarqueeEnd = glm::vec2(0.0f);

		// Play modes and views
		enum class ViewMode { Scene, Game };
		PlayMode m_PlayMode = PlayMode::InViewport;
		ViewMode m_ViewMode = ViewMode::Scene;
		bool m_FocusOnPlay = true;
		bool m_GameFocus = false;
		bool m_MaximizedBeforePlay = false;
		bool m_ShowGameWindow = false;
		std::unique_ptr<SceneRenderer> m_GameRenderer;   // the Game window (its own buffers)
		Ref<RHITexture> m_GameTexture;
		UI::Rect m_GameRect;                      // Game window image, UI units

		// Docked layout
		bool m_Docked = true;
		bool m_ViewportMaximized = false;
		float m_LeftWidth = 270.0f;
		float m_RightWidth = 340.0f;
		float m_BottomHeight = 270.0f;   // fits a row of tiles under the header and the path bar
		UI::Rect m_ViewportRect;                  // UI units, last frame
		float m_EditorTime = 0.0f;
		std::unique_ptr<ThumbnailCache> m_Thumbnails;
		std::vector<std::string> m_BrowserItems;
		bool m_BrowserValid = false;
		int m_BrowserFilter = 0;                  // all, scenes, prefabs, models, textures
		std::string m_BrowserSearch;
		std::string m_BrowserSelected;            // primary file (asset inspector, keys)
		std::vector<std::string> m_BrowserSelection;   // every selected file / folder (Ctrl / Shift click)
		float m_LastTileClick = -10.0f;

		// Hierarchy
		std::string m_HierarchySearch;
		std::unordered_set<uint64> m_CollapsedEntities;
		std::unordered_set<std::string> m_CollapsedComponents;
		uint64 m_RenamingEntity = 0;
		std::string m_RenameBuffer;
		bool m_RenameFocusPending = false;
		bool m_OpenEntityMenu = false;
		std::string m_EntityClipboard;            // Ctrl+C: entity tree as prefab JSON
		float m_PasteOffset = 0.0f;

		// Viewport and bottom panel
		bool m_SnapAlways = false;                // snap without holding Ctrl

		// Editor preferences (Settings window, kept in the layout file)
		float m_SnapMove = 0.5f;                  // metres
		float m_SnapRotate = 15.0f;               // degrees
		float m_GridStep = 1.0f;                  // metres between grid lines
		float m_GridExtent = 20.0f;               // half size of the grid
		float m_DefaultFlySpeed = 6.0f;           // fly speed at start
		bool m_ShowGrid = true;
		int m_BottomTab = 0;                      // content, console
		int m_SeenBottomTab = 0;                  // (a menu that opens the console shows it over a docked window)
		std::vector<DockPanel> m_Panels;
		std::string m_AreaPanel[4];               // by DockArea: the docked window shown (empty: the panel's own tab)
		const DockPanel* m_DrawingPanel = nullptr;
		bool m_PanelInBox = false;
		bool m_ConsoleShow[3] = { true, true, true };   // info, warnings, errors
		std::string m_ConsoleSearch;
		std::vector<Core::LogEntry> m_ConsoleLines;

		// Content browser actions
		std::string m_ContextAsset;               // right-clicked tile
		bool m_ContextIsFolder = false;
		std::string m_RenamingAsset;
		std::string m_AssetRenameBuffer;
		bool m_AssetRenameFocusPending = false;
		std::string m_PendingAssetDelete;         // second click confirms
		std::string m_BrowserFolder;              // "" = the content roots, else e.g. "Models://Table"
		std::vector<std::string> m_FolderFolders; // listing of m_BrowserFolder
		std::vector<std::string> m_FolderFiles;
		std::string m_ListedFolder;               // what m_FolderFolders / m_FolderFiles describe

		// UX
		enum class Panel { Viewport, Hierarchy, Browser };
		Panel m_FocusPanel = Panel::Viewport;     // where arrow keys / F2 / Enter / Delete go
		bool m_InspectAsset = false;              // the inspector shows m_BrowserSelected
		Entity m_LastSelected;
		struct Toast { std::string Text; float Time; };
		std::vector<Toast> m_Toasts;
		std::string m_LastStatus;
		std::vector<uint64> m_VisibleEntities;    // hierarchy order this frame (arrow keys)
		std::vector<std::string> m_VisibleTiles;  // content browser order this frame
		std::unordered_map<std::string, std::vector<std::string>> m_AssetInfo;   // inspector details, by path
	};
}

#endif // !EDITOR_LAYER_H__INCLUDED
