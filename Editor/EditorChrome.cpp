// What surrounds the editor's panels: the menu bar, the toolbar, the status bar, tabs, and the
// icons everything goes by.

#include "EditorLayer.h"
#include "EditorStyle.h"

#include <algorithm>
#include <cctype>
#include <format>

#include <Engine/TNgine.h>
#include <Render/Assets/AssetFile.h>
#include <Render/Assets/AssetManager.h>

using namespace TNgine;
using namespace TNgine::EditorStyle;
using UI::Icon;

namespace
{
	const UI::Color kGreen = UI::Color::Hex(0x5FBF3F), kRed = UI::Color::Hex(0xE0503F), kYellow = UI::Color::Hex(0xF2B83B);
}

// ------------------------------------------------------------------------------------------------
// Kinds of things
// ------------------------------------------------------------------------------------------------

namespace TNgine::EditorStyle
{
	Kind KindOfComponent(std::string_view title)
	{
		static const std::pair<std::string_view, Kind> kinds[] = {
			{ "Transform", { Icon::Axes, UI::Color::Hex(0xE08A3C), "" } },
			{ "Mesh Renderer", { Icon::Cube, UI::Color::Hex(0x5FB4D9), "" } },
			{ "Camera", { Icon::Camera, UI::Color::Hex(0x8FB8E8), "" } },
			{ "Directional Light", { Icon::Sun, UI::Color::Hex(0xF2C64B), "" } },
			{ "Reflection Probe", { Icon::Sphere, UI::Color::Hex(0x9FD3F0), "" } },
			{ "Point Light", { Icon::Bulb, UI::Color::Hex(0xF2C64B), "" } },
			{ "Spot Light", { Icon::Bulb, UI::Color::Hex(0xF2C64B), "" } },
			{ "Script", { Icon::Code, UI::Color::Hex(0x7BD389), "" } },
			{ "Audio Source", { Icon::Speaker, UI::Color::Hex(0xE8A33D), "" } },
			{ "Particle System", { Icon::Sparkles, UI::Color::Hex(0xD98CF0), "" } },
			{ "Animation", { Icon::Curve, UI::Color::Hex(0xF07A9A), "" } },
			{ "Animator", { Icon::Person, UI::Color::Hex(0xF07A9A), "" } },
			{ "Morph Targets", { Icon::Person, UI::Color::Hex(0xF07A9A), "" } },
			{ "Skinned Mesh", { Icon::Person, UI::Color::Hex(0x5FB4D9), "" } },
			{ "Character Controller", { Icon::Person, UI::Color::Hex(0x8FD08A), "" } },
			{ "Joint", { Icon::Link, UI::Color::Hex(0x8FD08A), "" } },
			{ "Terrain", { Icon::Mountain, UI::Color::Hex(0x8BC06A), "" } },
			{ "Foliage", { Icon::Mountain, UI::Color::Hex(0x5FAE4E), "" } },
			{ "Water", { Icon::Wave, UI::Color::Hex(0x4FA8E0), "" } },
			{ "Text", { Icon::Letter, UI::Color::Hex(0xC9CED6), "" } },
			{ "Billboard", { Icon::Picture, UI::Color::Hex(0xC9CED6), "" } },
			{ "Trail", { Icon::Curve, UI::Color::Hex(0xD98CF0), "" } },
			{ "Spline", { Icon::Curve, UI::Color::Hex(0x7FB8FF), "" } },
			{ "Nav", { Icon::Target, UI::Color::Hex(0x7FB8FF), "" } },
			{ "Radial Force", { Icon::Target, UI::Color::Hex(0x8FD08A), "" } },
			{ "Rotating", { Icon::Rotate, UI::Color::Hex(0x7FB8FF), "" } },
			{ "Projectile", { Icon::Move, UI::Color::Hex(0x7FB8FF), "" } },
			{ "Spring Arm", { Icon::Link, UI::Color::Hex(0x8FB8E8), "" } },
			{ "Rigidbody", { Icon::Sphere, UI::Color::Hex(0x8FD08A), "" } },
		};
		for (const auto& [name, kind] : kinds) if (title.starts_with(name)) return kind;
		if (title.find("Collider") != std::string_view::npos) return { Icon::Cube, UI::Color::Hex(0x8FD08A), "" };
		return { Icon::Dot, UI::Color::Hex(0x9A9A9A), "" };
	}

	Kind KindOf(Entity entity)
	{
		auto as = [](std::string_view component, const char* name) { Kind kind = KindOfComponent(component); kind.Name = name; return kind; };
		if (entity.HasComponent<CameraComponent>()) return as("Camera", "Camera");
		if (entity.HasComponent<DirectionalLightComponent>()) return as("Directional Light", "Sun");
		if (entity.HasComponent<ReflectionProbeComponent>()) return as("Reflection Probe", "Probe");
		if (entity.HasComponent<PointLightComponent>()) return as("Point Light", "Light");
		if (entity.HasComponent<SpotLightComponent>()) return as("Spot Light", "Light");
		if (entity.HasComponent<TerrainComponent>()) return as("Terrain", "Terrain");
		if (entity.HasComponent<WaterComponent>()) return as("Water", "Water");
		if (entity.HasComponent<AnimatorComponent>()) return as("Animator", "Animated");
		if (entity.HasComponent<CharacterControllerComponent>()) return as("Character Controller", "Character");
		if (entity.HasComponent<ParticleEmitterComponent>()) return as("Particle System", "Particles");
		if (entity.HasComponent<TextRenderComponent>()) return as("Text", "Text");
		if (entity.HasComponent<SplineComponent>()) return as("Spline", "Spline");
		if (entity.HasComponent<SkinnedMeshComponent>()) return as("Skinned Mesh", "Skin");
		if (entity.HasComponent<MeshRendererComponent>()) return as("Mesh Renderer", "Mesh");
		if (entity.HasComponent<AudioSourceComponent>()) return as("Audio Source", "Sound");
		if (entity.HasComponent<ScriptComponent>()) return as("Script", "Script");
		if (entity.HasComponent<BoxColliderComponent>() || entity.HasComponent<SphereColliderComponent>() || entity.HasComponent<CapsuleColliderComponent>()) return as("Box Collider", "Collider");
		if (!entity.GetChildren().empty()) return { Icon::Folder, UI::Color::Hex(0xB08D57), "Group" };
		return { Icon::Dot, UI::Color::Hex(0x8A8A8A), "Empty" };
	}

	Kind KindOfAsset(const std::string& path)
	{
		const std::string extension = AssetExtension(path);
		if (extension == ".tscene") return { Icon::Film, UI::Color::Hex(0xE08A3C), "Scene" };
		if (extension == ".tprefab") return { Icon::Cube, UI::Color::Hex(0x3FA9F5), "Prefab" };
		if (AssetManager::IsModelFile(path)) return { Icon::Cube, UI::Color::Hex(0x2FC7C0), "Model" };
		if (AssetManager::IsImageFile(path)) return { Icon::Picture, UI::Color::Hex(0xC23B3B), "Texture" };
		if (extension == ".cube") return { Icon::Chart, UI::Color::Hex(0x9FE0E8), "Colour table" };
		if (extension == ".wav" || extension == ".ogg") return { Icon::Speaker, UI::Color::Hex(0x5E6BE0), "Audio" };
		if (extension == ".tmat") return { Icon::Sphere, UI::Color::Hex(0x4CB04A), "Material" };
		return { Icon::File, UI::Color::Hex(0x8F8F8F), "File" };
	}

	// --------------------------------------------------------------------------------------------
	// Bars
	// --------------------------------------------------------------------------------------------

	int Tabs(UI::Context& ui, std::string_view id, const std::vector<Tab>& tabs, int active)
	{
		const UI::Theme& t = ui.GetTheme();
		UI::BoxStyle strip;
		strip.Dir = UI::Direction::Row;
		strip.Width = UI::Size::Grow();
		strip.Height = UI::Size::Fixed(kTabsHeight);
		strip.Pad = UI::Padding{ 4.0f, 3.0f, 4.0f, 0.0f };
		strip.Gap = 2.0f;
		strip.Background = t.Backdrop;
		strip.ClipChildren = true;
		ui.BeginBox({}, strip);
		ui.PushID(id);
		int clicked = -1, index = 0;
		for (const Tab& tab : tabs)
		{
			const bool on = index == active;
			const std::string key = std::string("##tab") + std::to_string(index);
			UI::BoxStyle box;
			box.Dir = UI::Direction::Row;
			box.Height = UI::Size::Fixed(kTabsHeight - 3.0f);
			box.Pad = UI::Padding::XY(10.0f, 0.0f);
			box.Gap = 6.0f;
			box.CrossAlign = UI::Align::Center;
			box.Radius = 4.0f;
			const bool hovered = ui.PeekInteraction(key).Hovered;
			box.Background = on ? t.WindowBg : hovered ? UI::Color::Lerp(t.Backdrop, t.WindowBg, 0.6f) : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
			if (ui.BeginButtonBox(key, box).Pressed) clicked = index;
			if (!tab.Drag.empty()) ui.BeginDragSource("panel", tab.Drag, tab.Title);   // onto another panel, or out of them
			if (on)
			{
				// The square foot that joins it to its panel, and the line that says it is the one.
				UI::BoxStyle foot;
				foot.Floating = true;
				foot.Anchor = { 0.0f, 1.0f };
				foot.Pivot = { 0.0f, 1.0f };
				foot.Offset = { -10.0f, 0.0f };
				foot.Height = UI::Size::Fixed(6.0f);
				foot.Background = t.WindowBg;
				UI::Rect rect;
				if (ui.GetBoxRect(key, rect))
				{
					foot.Width = UI::Size::Fixed(rect.W);
					ui.BeginBox({}, foot);
					ui.EndBox();
				}
			}
			ui.Symbol(tab.Icon, 13.0f, on ? t.AccentHover : t.TextDim);
			ui.Text(tab.Title, t.FontSize, on ? t.Text : t.TextDim);
			if (!tab.Badge.empty())
			{
				UI::BoxStyle badge;
				badge.Pad = UI::Padding::XY(5.0f, 0.0f);
				badge.Radius = 7.0f;
				badge.Background = kRed.WithAlpha(0.9f);
				ui.BeginBox({}, badge);
				ui.Text(tab.Badge, 11.0f, UI::Color::Hex(0xFFFFFF));
				ui.EndBox();
			}
			if (tab.Open && (on || hovered))
			{
				if (ui.Button("###close" + key, { .Width = UI::Size::Fixed(16.0f), .Height = 16.0f, .Icon = UI::Icon::Close, .Flat = true, .IconSize = 9.0f, .Padding = 0.0f })) *tab.Open = false;
				ui.SetTooltip("Close");
			}
			ui.EndBox();
			++index;
		}
		ui.PopID();
		ui.EndBox();
		return clicked;
	}

	bool ToolButton(UI::Context& ui, const std::string& id, UI::Icon icon, std::string_view tooltip, bool on, UI::Color color)
	{
		UI::ButtonOptions options;
		options.Width = UI::Size::Fixed(28.0f);
		options.Height = 24.0f;
		options.Primary = on;
		options.Flat = true;
		options.Icon = icon;
		options.IconSize = 15.0f;
		options.IconColor = on ? UI::Color(0.0f, 0.0f, 0.0f, 0.0f) : color;
		const bool clicked = ui.Button("###" + id, options);
		ui.SetTooltip(tooltip);
		return clicked;
	}

	void BarSeparator(UI::Context& ui, float height)
	{
		UI::BoxStyle line;
		line.Width = UI::Size::Fixed(1.0f);
		line.Height = UI::Size::Fixed(height);
		line.Background = ui.GetTheme().Widget;
		ui.Spacer(UI::Size::Fixed(3.0f), UI::Size::Fixed(1.0f));
		ui.BeginBox({}, line);
		ui.EndBox();
		ui.Spacer(UI::Size::Fixed(3.0f), UI::Size::Fixed(1.0f));
	}
}

// ------------------------------------------------------------------------------------------------
// Menu bar
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawMenuBar(UI::Context& ui, float width)
{
	const UI::Theme& t = ui.GetTheme();
	UI::BoxStyle bar;
	bar.Dir = UI::Direction::Row;
	bar.Width = UI::Size::Fixed(width);
	bar.Height = UI::Size::Fixed(kMenuBarHeight);
	bar.Pad = UI::Padding::XY(6.0f, 0.0f);
	bar.Gap = 1.0f;
	bar.CrossAlign = UI::Align::Center;
	bar.Background = t.Backdrop;
	bar.ClipChildren = true;
	ui.BeginBox("##menubar", bar);

	UI::BoxStyle logo;
	logo.Width = UI::Size::Fixed(18.0f);
	logo.Height = UI::Size::Fixed(18.0f);
	logo.Radius = 4.0f;
	logo.CrossAlign = UI::Align::Center;
	logo.MainJustify = UI::Justify::Center;
	logo.Background = t.Accent;
	ui.BeginBox({}, logo);
	ui.Symbol(Icon::Cube, 13.0f, t.AccentText);
	ui.EndBox();
	ui.Spacer(UI::Size::Fixed(5.0f), UI::Size::Fixed(1.0f));

	// One menu open: going over another's name opens that one instead.
	static const char* kMenus[] = { "File", "Edit", "Entity", "Window", "Help" };
	bool anyOpen = false;
	for (const char* name : kMenus) anyOpen = anyOpen || ui.IsPopupOpen(std::string("##menu_") + name);
	for (const char* name : kMenus)
	{
		const std::string popup = std::string("##menu_") + name, button = std::string(name) + "###menubar_" + name;
		const bool open = ui.IsPopupOpen(popup);
		const bool clicked = ui.Button(button, { .Height = 22.0f, .Flat = !open, .Padding = 9.0f });
		if ((clicked && !open) || (anyOpen && !open && ui.IsLastItemHovered()))
		{
			UI::Rect rect;
			if (ui.GetBoxRect(button, rect)) ui.OpenPopup(popup, { rect.X, rect.Y + rect.H + 2.0f });
		}
	}

	const bool playing = IsPlaying(), selected = static_cast<bool>(m_Selected);
	if (ui.BeginPopup("##menu_File"))
	{
		if (ui.MenuItem("New scene...", {}, !playing, Icon::File)) OpenSceneDialog(SceneDialog::New);
		if (ui.MenuItem("Open scene...", {}, !playing, Icon::Folder)) { m_BottomTab = 0; m_BrowserFolder = "Scenes://"; m_BrowserSearch.clear(); m_ViewportMaximized = false; }
		if (ui.MenuItem("Reload from disk", "Ctrl+L", !playing, Icon::Refresh) && ConfirmDiscard("load")) LoadScene();
		ui.MenuSeparator();
		if (ui.MenuItem("Save scene", "Ctrl+S", !playing, Icon::Save)) SaveScene();
		if (ui.MenuItem("Save scene as...", {}, !playing)) OpenSceneDialog(SceneDialog::SaveAs);
		ui.MenuSeparator();
		if (ui.MenuItem("Exit")) Application::Get().Close();
		ui.EndPopup();
	}
	if (ui.BeginPopup("##menu_Edit"))
	{
		if (ui.MenuItem("Undo", "Ctrl+Z", !playing && m_History.GetUndoCount() > 0, Icon::Undo)) Undo();
		if (ui.MenuItem("Redo", "Ctrl+Y", !playing && m_History.GetRedoCount() > 0, Icon::Redo)) Redo();
		ui.MenuSeparator();
		if (ui.MenuItem("Copy", "Ctrl+C", selected)) CopySelected();
		if (ui.MenuItem("Paste", "Ctrl+V", !m_EntityClipboard.empty())) PasteEntities();
		if (ui.MenuItem("Duplicate", "Ctrl+D", selected)) DuplicateSelected();
		if (ui.MenuItem("Rename", "F2", selected)) BeginRename(m_Selected);
		if (ui.MenuItem("Delete", "Del", selected, Icon::Trash)) DeleteSelected();
		ui.MenuSeparator();
		if (ui.MenuItem("Settings", {}, true, Icon::Gear)) m_ShowSettings = true;
		if (ui.MenuItem("Input actions", {}, true, Icon::Gamepad)) m_ShowInput = true;
		ui.EndPopup();
	}
	if (ui.BeginPopup("##menu_Entity"))
	{
		DrawCreateItems(ui);
		ui.MenuSeparator();
		if (ui.MenuItem("Frame the selection", "F", selected, Icon::Target)) FocusSelected();
		if (ui.MenuItem("Drop to the floor", "End", selected)) DropToFloor();
		if (ui.MenuItem("Save as prefab", {}, selected)) SavePrefab(m_Selected, "Prefabs://" + m_Selected.GetName() + ".tprefab");
		ui.MenuSeparator();
		if (ui.MenuItem("Bake reflection probes", {}, !IsPlaying(), Icon::Sphere)) BakeProbes(true);
		ui.EndPopup();
	}
	if (ui.BeginPopup("##menu_Window"))
	{
		auto window = [&](const char* name, bool& shown, const char* shortcut = "") { if (ui.MenuItem(name, shortcut, true, shown ? Icon::Check : Icon::None)) shown = !shown; };
		if (ui.MenuItem("Panels", {}, true, m_ViewportMaximized ? Icon::None : Icon::Check)) m_ViewportMaximized = !m_ViewportMaximized;
		if (ui.MenuItem("Content browser", {}, true, !m_ViewportMaximized && m_BottomTab == 0 ? Icon::Check : Icon::None)) { m_BottomTab = 0; m_ViewportMaximized = false; }
		if (ui.MenuItem("Console", {}, true, !m_ViewportMaximized && m_BottomTab == 1 ? Icon::Check : Icon::None)) { m_BottomTab = 1; m_ViewportMaximized = false; }
		ui.MenuSeparator();
		window("Animator", m_ShowAnimator);
		window("Profiler", m_ShowProfiler, "Ctrl+7");
		window("Input actions", m_ShowInput);
		window("Engine stats", m_ShowStats);
		window("Shader hot reload", m_ShowReloads);
		window("Settings", m_ShowSettings);
		ui.EndPopup();
	}
	if (ui.BeginPopup("##menu_Help"))
	{
		// The mouse and keys in the view, all in one place.
		for (const auto& [what, keys] : { std::pair{ "Look around", "Right mouse" }, std::pair{ "Fly", "Right mouse + WASD, Q E" }, std::pair{ "Pan", "Middle mouse" }, std::pair{ "Zoom", "Wheel" },
			std::pair{ "Move / rotate / scale", "W / E / R" }, std::pair{ "World or local axes", "X" }, std::pair{ "Pivot or centre", "Z" }, std::pair{ "Snap while held", "Ctrl" },
			std::pair{ "Frame the selection", "F" }, std::pair{ "Play / stop", "Ctrl+P" }, std::pair{ "Pause", "Ctrl+Shift+P" }, std::pair{ "One frame", "Ctrl+Alt+P" } })
		{
			ui.MenuItem(what, keys, false);
		}
		ui.EndPopup();
	}

	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	// The open scene, as a document's name in a title bar.
	ui.Symbol(Icon::Film, 13.0f, UI::Color::Hex(0xE08A3C));
	ui.Spacer(UI::Size::Fixed(5.0f), UI::Size::Fixed(1.0f));
	std::string scene = m_Settings.ScenePath;
	if (const size_t slash = scene.find_last_of('/'); slash != std::string::npos) scene = scene.substr(slash + 1);
	ui.Text(scene + (m_Dirty ? " *" : ""), t.FontSize, t.Text);
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	ui.LabelDim("TNgine");
	ui.Spacer(UI::Size::Fixed(6.0f), UI::Size::Fixed(1.0f));
	ui.EndBox();
}

void EditorLayer::DrawCreateItems(UI::Context& ui)
{
	const std::tuple<const char*, Icon> solids[] = { { "Empty", Icon::Dot }, { "Cube", Icon::Cube }, { "Sphere", Icon::Sphere }, { "Capsule", Icon::Cube }, { "Cylinder", Icon::Cube }, { "Cone", Icon::Cube },
		{ "Plane", Icon::Grid }, { "Terrain", Icon::Mountain }, { "Water", Icon::Wave } };
	const std::tuple<const char*, Icon> others[] = { { "Directional Light", Icon::Sun }, { "Point Light", Icon::Bulb }, { "Spot Light", Icon::Bulb }, { "Camera", Icon::Camera }, { "Reflection Probe", Icon::Sphere } };
	for (const auto& [kind, icon] : solids) if (ui.MenuItem(kind, {}, true, icon)) CreatePrimitive(kind, {});
	ui.MenuSeparator();
	for (const auto& [kind, icon] : others) if (ui.MenuItem(kind, {}, true, icon)) CreatePrimitive(kind, {});
}

// ------------------------------------------------------------------------------------------------
// Toolbar
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawToolbar(UI::Context& ui, float width)
{
	const UI::Theme& t = ui.GetTheme();
	DrawMenuBar(ui, width);

	UI::BoxStyle bar;
	bar.Dir = UI::Direction::Row;
	bar.Width = UI::Size::Fixed(width);
	bar.ClipChildren = true;
	bar.Height = UI::Size::Fixed(kToolbarHeight);
	bar.Pad = UI::Padding::XY(8.0f, 0.0f);
	bar.Gap = 3.0f;
	bar.CrossAlign = UI::Align::Center;
	// Playing: a tinted toolbar, so edits that will be lost on Stop are not made by mistake.
	bar.Background = IsPlaying() ? UI::Color::Lerp(t.WindowBg, m_Paused ? kYellow : kGreen, 0.16f).WithAlpha(1.0f) : t.WindowBg;
	ui.BeginBox("##toolbar", bar);

	if (ToolButton(ui, "save", Icon::Save, "Save " + m_Settings.ScenePath + " (Ctrl+S)", false, m_Dirty ? kYellow : UI::Color(0.0f, 0.0f, 0.0f, 0.0f))) SaveScene();
	BarSeparator(ui);
	if (!IsPlaying())
	{
		if (ToolButton(ui, "undo", Icon::Undo, std::format("Undo (Ctrl+Z)  -  {} steps", m_History.GetUndoCount()))) Undo();
		if (ToolButton(ui, "redo", Icon::Redo, std::format("Redo (Ctrl+Y)  -  {} steps", m_History.GetRedoCount()))) Redo();
		if (ui.Button("###history", { .Width = UI::Size::Fixed(18.0f), .Height = 24.0f, .Icon = Icon::ChevronDown, .Flat = true, .IconSize = 10.0f })) ui.OpenPopup("##history_menu");
		ui.SetTooltip("Every undo step: click one to go back (or forward) to it");
		DrawHistoryMenu(ui);
		BarSeparator(ui);
		if (ui.Button("Add###add", { .Height = 24.0f, .Icon = Icon::Plus, .TrailIcon = Icon::ChevronDown, .Flat = true, .IconColor = kGreen })) ui.OpenPopup("##add_menu");
		ui.SetTooltip("Put something in the scene");
		if (ui.BeginPopup("##add_menu"))
		{
			DrawCreateItems(ui);
			ui.EndPopup();
		}
		BarSeparator(ui);
	}

	// Play, pause, one frame, stop: in one recessed group.
	UI::BoxStyle group;
	group.Dir = UI::Direction::Row;
	group.Pad = UI::Padding::XY(3.0f, 2.0f);
	group.Gap = 1.0f;
	group.Radius = t.WidgetRadius + 1.0f;
	group.CrossAlign = UI::Align::Center;
	group.Background = t.Backdrop;
	ui.BeginBox("##play_group", group);
	if (ToolButton(ui, "play", Icon::Play, IsPlaying() ? (m_Paused ? "Resume (Ctrl+Shift+P)" : "Playing") : "Play the scene: scripts run (Ctrl+P)", false, IsPlaying() && !m_Paused ? t.TextDim.WithAlpha(0.5f) : kGreen))
	{
		if (!IsPlaying()) Play();
		else m_Paused = false;
	}
	if (ToolButton(ui, "pause", Icon::Pause, "Pause / resume the game (Ctrl+Shift+P)", IsPlaying() && m_Paused, IsPlaying() ? t.Text : t.TextDim.WithAlpha(0.5f)) && IsPlaying()) m_Paused = !m_Paused;
	if (ToolButton(ui, "step", Icon::Step, "Pause and advance the game by one frame (Ctrl+Alt+P)", false, IsPlaying() ? t.Text : t.TextDim.WithAlpha(0.5f)) && IsPlaying())
	{
		m_Paused = true;
		m_StepFrame = true;
	}
	if (ToolButton(ui, "stop", Icon::Stop, "Stop: back to the edited scene (Ctrl+P)", false, IsPlaying() ? kRed : t.TextDim.WithAlpha(0.5f)) && IsPlaying()) Stop();
	if (ToolButton(ui, "playmode", Icon::More, "Where Play shows the game, and whether it takes the input at once")) ui.OpenPopup("##play_menu");
	DrawPlayMenu(ui);
	ui.EndBox();

	if (!IsPlaying())
	{
		BarSeparator(ui);
		if (ui.Button("Build###build", { .Height = 24.0f, .Icon = Icon::Hammer, .TrailIcon = Icon::ChevronDown, .Flat = true })) ui.OpenPopup("##build_menu");
		ui.SetTooltip("Build the game: a folder that runs without the editor (Build and Run starts it)");
		DrawBuildMenu(ui);
	}

	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	if (ToolButton(ui, "animator", Icon::Person, "Animator: the states of the selected character as a graph", m_ShowAnimator)) m_ShowAnimator = !m_ShowAnimator;
	if (ToolButton(ui, "profiler", Icon::Chart, "Where each frame's time goes: scripts, physics, rendering... (Ctrl+7)", m_ShowProfiler)) m_ShowProfiler = !m_ShowProfiler;
	if (ToolButton(ui, "input", Icon::Gamepad, "The game's controls by name: keys, mouse and gamepads", m_ShowInput)) m_ShowInput = !m_ShowInput;
	BarSeparator(ui);
	if (ui.Button("Settings", { .Height = 24.0f, .Icon = Icon::Gear, .Flat = !m_ShowSettings })) m_ShowSettings = !m_ShowSettings;
	ui.SetTooltip("VSync, anti-aliasing, theme, window layout, debug tools");
	ui.EndBox();
}

// ------------------------------------------------------------------------------------------------
// Status bar
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawStatusBar(UI::Context& ui, float width)
{
	const UI::Theme& t = ui.GetTheme();
	const Core::LogHistory& log = Core::LogHistory::Instance();
	UI::BoxStyle bar;
	bar.Dir = UI::Direction::Row;
	bar.Width = UI::Size::Fixed(width);
	bar.Height = UI::Size::Fixed(kStatusHeight);
	bar.Pad = UI::Padding::XY(6.0f, 0.0f);
	bar.Gap = 4.0f;
	bar.CrossAlign = UI::Align::Center;
	bar.Background = t.Backdrop;
	bar.ClipChildren = true;
	ui.BeginBox("##statusbar", bar);

	auto panel = [&](const char* label, Icon icon, int tab, const std::string& tip)
	{
		const bool shown = !m_ViewportMaximized && m_BottomTab == tab;
		if (ui.Button(label, { .Height = 20.0f, .Dim = !shown, .Icon = icon, .Flat = true, .Padding = 8.0f })) { m_BottomTab = tab; m_ViewportMaximized = false; }
		ui.SetTooltip(tip);
	};
	panel("Content###status_content", Icon::Folder, 0, "The project's files");
	panel("Console###status_console", Icon::Terminal, 1, "What the engine and the scripts say");
	const size_t errors = log.GetCount(Core::LogLevel::Error), warnings = log.GetCount(Core::LogLevel::Warning);
	if (errors > 0) ui.Text(std::format("{} error{}", errors, errors > 1 ? "s" : ""), t.FontSize, UI::Color::Hex(0xFF6B5E));
	else if (warnings > 0) ui.Text(std::format("{} warning{}", warnings, warnings > 1 ? "s" : ""), t.FontSize, kYellow);
	BarSeparator(ui, 14.0f);
	ui.LabelDim(!m_SceneStatus.empty() ? m_SceneStatus : std::string("Ready"));

	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	const SceneRenderStats& stats = m_Renderer->GetStats();
	ui.LabelDim(std::format("{} entities", stats.Entities));
	BarSeparator(ui, 14.0f);
	ui.LabelDim(std::format("{} draws, {} shadow, {} instanced, {} culled", stats.DrawCalls, stats.ShadowDrawCalls, stats.Instanced, stats.Culled));
	BarSeparator(ui, 14.0f);
	ui.LabelDim(std::format("{} lights", stats.Lights));
	BarSeparator(ui, 14.0f);
	if (m_Scripts.IsBuilding()) ui.Text("Compiling scripts...", t.FontSize, kYellow);
	else ui.Text(IsPlaying() ? std::format("{} scripts running", m_Scripts.GetRunningScriptCount()) : std::format("Scripts v{}", m_Scripts.GetModuleVersion()), t.FontSize, UI::Color::Hex(0x7FBF6A));
	BarSeparator(ui, 14.0f);
	ui.Symbol(m_Dirty ? Icon::Dot : Icon::Check, 11.0f, m_Dirty ? kYellow : kGreen);
	ui.LabelDim(m_Dirty ? "Unsaved" : "Saved");
	ui.EndBox();
}

// ------------------------------------------------------------------------------------------------
// New scene / save as
// ------------------------------------------------------------------------------------------------

void EditorLayer::OpenSceneDialog(SceneDialog dialog)
{
	m_SceneDialog = dialog;
	m_SceneDialogOpen = true;
	m_SceneDialogFocus = true;
	m_ScenePathInput.clear();
}

void EditorLayer::DrawSceneDialog(UI::Context& ui)
{
	if (m_SceneDialog == SceneDialog::None) return;
	if (!m_SceneDialogOpen) { m_SceneDialog = SceneDialog::None; return; }
	const bool create = m_SceneDialog == SceneDialog::New;
	IWindow& window = Application::Get().GetWindow();
	const float scale = std::max(0.5f, window.GetContentScale());
	UI::WindowOptions options;
	options.Width = 380.0f;
	options.Position = { static_cast<float>(window.GetWidth()) / scale * 0.5f - 190.0f, static_cast<float>(window.GetHeight()) / scale * 0.35f };
	options.Resizable = false;
	if (!ui.BeginWindow(create ? "New scene" : "Save scene as", &m_SceneDialogOpen, options)) return;
	if (m_SceneDialogFocus)
	{
		ui.SetKeyboardFocus("Name");
		m_SceneDialogFocus = false;
	}
	ui.InputText("Name", m_ScenePathInput, { .Placeholder = "Level 2", .MaxLength = 120 });
	bool accept = ui.IsLastItemSubmitted();
	ui.LabelDim("In Scenes, or a path: Scenes://Levels/Level 2");
	ui.BeginRow();
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	const bool cancel = ui.Button("Cancel", { .Width = UI::Size::Fixed(84.0f) });
	accept = ui.Button(create ? "Create" : "Save", { .Width = UI::Size::Fixed(84.0f), .Primary = true }) || accept;
	ui.EndRow();
	ui.EndWindow();

	if (accept && !m_ScenePathInput.empty())
	{
		std::string path = m_ScenePathInput;
		if (path.find("://") == std::string::npos) path = "Scenes://" + path;
		if (AssetExtension(path) != ".tscene") path += ".tscene";
		if (create)
		{
			if (ConfirmDiscard("new")) { NewScene(path); m_SceneDialogOpen = false; }
		}
		else if (SaveSceneAs(path))
		{
			m_BrowserValid = false;
			InvalidateThumbnail(path);
			m_SceneDialogOpen = false;
		}
	}
	if (cancel) m_SceneDialogOpen = false;
}
