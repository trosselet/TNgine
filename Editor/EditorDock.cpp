// Editor docked layout (Unity / Unreal style):
//
//   +--------------------------------------------------------------+
//   | toolbar: play / pause, save, undo / redo, gizmo, scene        |
//   +------------+------------------------------------+------------+
//   | Hierarchy  |            3D viewport             | Inspector  |
//   |            |                                    |            |
//   +------------+------------------------------------+------------+
//   | Content browser: previews of scenes, prefabs, models, textures |
//   +--------------------------------------------------------------+
//
// Panels are resized with the splitters between them. Drag a file from the content browser
// into the viewport to place it (or onto an object, for a texture); drag an entity from the
// hierarchy into the content browser to make a prefab of it.

#include "EditorLayer.h"

#include <algorithm>
#include <cmath>

#include <cstdlib>
#include <filesystem>

#include <Engine/TNgine.h>
#include <Platform/OS/PlatformUtils.h>
#include <Render/Assets/AssetFile.h>

#include "ThumbnailCache.h"

using namespace TNgine;

namespace
{
	constexpr float kToolbarHeight = 46.0f;
	constexpr float kPanelTitleHeight = 32.0f;
	constexpr float kTileWidth = 116.0f;
	constexpr float kThumbnailSize = 100.0f;

	struct AssetType
	{
		const char* Name;
		UI::Color Color;
	};

	AssetType TypeOf(const std::string& path)
	{
		const std::string extension = AssetExtension(path);
		if (extension == ".tscene") return { "Scene", UI::Color::Hex(0x7FB8FF) };
		if (extension == ".tprefab") return { "Prefab", UI::Color::Hex(0x5CD6A9) };
		if (AssetManager::IsModelFile(path)) return { "Model", UI::Color::Hex(0xFFB35C) };
		if (AssetManager::IsImageFile(path)) return { "Texture", UI::Color::Hex(0xD58CFF) };
		if (extension == ".cube") return { "Colour table", UI::Color::Hex(0x9FE0E8) };
		if (extension == ".wav") return { "Audio", UI::Color::Hex(0xFFD45C) };
		if (extension == ".tmat") return { "Material", UI::Color::Hex(0xFF7FB0) };
		return { "File", UI::Color::Hex(0x8B93A5) };
	}

	std::string FileName(const std::string& path)
	{
		const size_t slash = path.find_last_of("/\\");
		return slash == std::string::npos ? path : path.substr(slash + 1);
	}

	std::string Stem(const std::string& path)
	{
		std::string name = FileName(path);
		const size_t dot = name.rfind('.');
		return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
	}

	std::string Lower(std::string text)
	{
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
		return text;
	}

	// A file name from an entity name ("Lamp: big" -> "Lamp_ big").
	std::string SafeFileName(std::string name)
	{
		for (char& c : name)
		{
			if (std::string_view("\\/:*?\"<>|").find(c) != std::string_view::npos) c = '_';
		}
		return name.empty() ? std::string("Prefab") : name;
	}

	UI::BoxStyle PanelStyle(const UI::Theme& t)
	{
		UI::BoxStyle panel;
		panel.Dir = UI::Direction::Column;
		panel.Background = t.WindowBg;
		panel.BorderColor = t.WindowBorder;
		panel.BorderWidth = t.BorderWidth;
		panel.Radius = 8.0f;
		panel.ClipChildren = true;
		return panel;
	}

	void PanelTitle(UI::Context& ui, std::string_view title)
	{
		const UI::Theme& t = ui.GetTheme();
		UI::BoxStyle bar;
		bar.Dir = UI::Direction::Row;
		bar.Width = UI::Size::Grow();
		bar.Height = UI::Size::Fixed(kPanelTitleHeight);
		bar.Pad = UI::Padding::XY(12.0f, 0.0f);
		bar.CrossAlign = UI::Align::Center;
		ui.BeginBox({}, bar);
		ui.Text(title, t.TitleSize, t.TitleText);
		ui.EndBox();
		ui.Separator();
	}

	// Scrolling content area of a fixed height (the rest of its panel).
	void BeginPanelContent(UI::Context& ui, std::string_view id, float height)
	{
		const UI::Theme& t = ui.GetTheme();
		UI::BoxStyle content;
		content.Dir = UI::Direction::Column;
		content.Width = UI::Size::Grow();
		content.Height = UI::Size::Fixed(std::max(height, 0.0f));
		content.Pad = UI::Padding::All(10.0f);
		content.Gap = t.Spacing;
		content.ScrollY = true;
		ui.BeginBox(id, content);
	}
}

// ------------------------------------------------------------------------------------------------
// Layout
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawDockedLayout(UI::Context& ui)
{
	const UI::Theme& t = ui.GetTheme();

	// Every size is computed from the window: panels never push each other off screen.
	IWindow& window = Application::Get().GetWindow();
	const float scale = std::max(0.5f, window.GetContentScale());
	const UI::Vec2 display = { static_cast<float>(window.GetWidth()) / scale, static_cast<float>(window.GetHeight()) / scale };
	const float splitter = 6.0f, margin = 6.0f;

	m_BottomHeight = std::clamp(m_BottomHeight, 120.0f, std::max(120.0f, display.Y - kToolbarHeight - 200.0f));
	m_LeftWidth = std::clamp(m_LeftWidth, 180.0f, std::max(180.0f, display.X * 0.4f));
	m_RightWidth = std::clamp(m_RightWidth, 240.0f, std::max(240.0f, display.X * 0.45f));

	const float middleHeight = m_ViewportMaximized
		? display.Y - kToolbarHeight - margin
		: display.Y - kToolbarHeight - splitter - m_BottomHeight - margin;
	const float sides = m_ViewportMaximized ? 0.0f : m_LeftWidth + m_RightWidth + 2.0f * splitter;
	const float viewportWidth = std::max(100.0f, display.X - 2.0f * margin - sides);
	const float panelContent = middleHeight - kPanelTitleHeight - 1.0f;

	DrawToolbar(ui, display.X);

	// ---- Middle: hierarchy | viewport | inspector ----
	UI::BoxStyle middle;
	middle.Dir = UI::Direction::Row;
	middle.Width = UI::Size::Fixed(display.X);
	middle.Height = UI::Size::Fixed(std::max(middleHeight, 50.0f));
	middle.Pad = UI::Padding{ margin, 0.0f, margin, 0.0f };
	ui.BeginBox("##middle", middle);

	if (!m_ViewportMaximized)
	{
		UI::BoxStyle left = PanelStyle(t);
		left.Width = UI::Size::Fixed(m_LeftWidth);
		left.Height = UI::Size::Fixed(middleHeight);
		ui.BeginBox("##hierarchy", left);
		PanelTitle(ui, "Hierarchy");
		BeginPanelContent(ui, "##hierarchy_content", panelContent);
		DrawSceneContents(ui, true);
		ui.EndBox();
		ui.EndBox();
		HandleHierarchyBackground(ui, "##hierarchy_content");
		ui.Splitter("##split_left", true, m_LeftWidth, 180.0f, 600.0f);
	}

	// The viewport: the scene rendered into a texture of exactly this size (OnRender).
	UI::BoxStyle view;
	view.Width = UI::Size::Fixed(viewportWidth);
	view.Height = UI::Size::Fixed(middleHeight);
	view.ClipChildren = true;
	view.Radius = 6.0f;
	const bool dropHover = ui.IsDropHovered("##viewport", "asset");
	// Playing: an accent outline, bright while the game has the input.
	view.BorderColor = dropHover ? t.Accent : IsPlaying() ? t.Accent.WithAlpha(m_GameFocus && !ShowsSceneView() ? 1.0f : 0.35f) : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
	view.BorderWidth = dropHover ? 2.0f : IsPlaying() ? 2.0f : 0.0f;
	ui.BeginBox("##viewport", view);
	if (m_Viewport && m_ViewportRect.W > 0.0f)
	{
		UI::BoxStyle image;
		image.Floating = true;   // does not push the viewport's size
		image.Width = UI::Size::Fixed(m_ViewportRect.W);
		image.Height = UI::Size::Fixed(m_ViewportRect.H);
		ui.BeginBox({}, image);
		ui.Image(m_Viewport->GetBindlessIndex(), { m_ViewportRect.W, m_ViewportRect.H }, 0.0f, true);   // live: redrawn every frame
		ui.EndBox();
	}
	if (IsPlaying() && !ShowsSceneView()) DrawGameGUI(ui, m_ViewportRect);   // the scripts' interface over the game
	DrawViewportOverlay(ui);
	DrawHud(ui, true);
	DrawToasts(ui);
	if (m_MarqueeActive)
	{
		const glm::vec2 lo = glm::min(m_MarqueeStart, m_MarqueeEnd), hi = glm::max(m_MarqueeStart, m_MarqueeEnd);
		UI::BoxStyle box;
		box.Floating = true;
		box.Offset = { lo.x, lo.y };
		box.Width = UI::Size::Fixed(std::max(1.0f, hi.x - lo.x));
		box.Height = UI::Size::Fixed(std::max(1.0f, hi.y - lo.y));
		box.Background = t.Accent.WithAlpha(0.12f);
		box.BorderColor = t.Accent.WithAlpha(0.9f);
		box.BorderWidth = 1.0f;
		ui.BeginBox("##marquee", box);
		ui.EndBox();
	}
	if (IsPlaying() && !ShowsSceneView() && !m_GameFocus)
	{
		// Unfocused game: say how to give it the input.
		UI::BoxStyle hint;
		hint.Floating = true;
		hint.Anchor = { 0.5f, 1.0f };
		hint.Pivot = { 0.5f, 1.0f };
		hint.Offset = { 0.0f, -16.0f };
		hint.Pad = UI::Padding::XY(14.0f, 8.0f);
		hint.Radius = t.WidgetRadius + 2.0f;
		hint.Background = UI::Color::Hex(0x0B0D12, 0.75f);
		ui.BeginBox("##focus_hint", hint);
		ui.Text("Click in the game to give it the keyboard and mouse  -  Esc gives them back", 14.0f, t.Text);
		ui.EndBox();
	}
	ui.EndBox();
	ui.GetBoxRect("##viewport", m_ViewportRect);

	UI::DragPayload drop;
	if (ui.AcceptDrop("##viewport", "asset", &drop))
	{
		DropAssetInViewport(drop.Data);
	}

	if (!m_ViewportMaximized)
	{
		ui.Splitter("##split_right", true, m_RightWidth, 240.0f, 700.0f, true);
		UI::BoxStyle right = PanelStyle(t);
		right.Width = UI::Size::Fixed(m_RightWidth);
		right.Height = UI::Size::Fixed(middleHeight);
		ui.BeginBox("##inspector", right);
		PanelTitle(ui, "Inspector");
		BeginPanelContent(ui, "##inspector_content", panelContent);
		if (m_InspectAsset && !m_BrowserSelected.empty()) DrawAssetInspector(ui, m_BrowserSelected);
		else DrawInspectorContents(ui);
		ui.EndBox();
		ui.EndBox();
	}
	ui.EndBox();   // middle

	DrawGameWindow(ui);

	// ---- Bottom: content browser ----
	if (!m_ViewportMaximized)
	{
		UI::BoxStyle splitRow;
		splitRow.Width = UI::Size::Fixed(display.X);
		splitRow.Pad = UI::Padding::XY(margin, 0.0f);
		ui.BeginBox({}, splitRow);
		ui.Splitter("##split_bottom", false, m_BottomHeight, 120.0f, 600.0f, true);
		ui.EndBox();

		UI::BoxStyle bottomRow;
		bottomRow.Width = UI::Size::Fixed(display.X);
		bottomRow.Height = UI::Size::Fixed(m_BottomHeight);
		bottomRow.Pad = UI::Padding{ margin, 0.0f, margin, 0.0f };
		ui.BeginBox({}, bottomRow);
		if (m_BottomTab == 0) DrawContentBrowser(ui, m_BottomHeight);
		else DrawConsole(ui, m_BottomHeight);
		ui.EndBox();
	}
}

void EditorLayer::DrawToolbar(UI::Context& ui, float width)
{
	const UI::Theme& t = ui.GetTheme();

	UI::BoxStyle bar;
	bar.Dir = UI::Direction::Row;
	bar.Width = UI::Size::Fixed(width);
	bar.ClipChildren = true;
	bar.Height = UI::Size::Fixed(kToolbarHeight);
	bar.Pad = UI::Padding::XY(10.0f, 0.0f);
	bar.Gap = 6.0f;
	bar.CrossAlign = UI::Align::Center;
	// Playing: a tinted toolbar, so edits that will be lost on Stop are not made by mistake.
	bar.Background = IsPlaying() ? UI::Color::Lerp(t.WindowBg, t.Accent, m_Paused ? 0.18f : 0.32f).WithAlpha(1.0f) : t.WindowBg;
	ui.BeginBox("##toolbar", bar);

	const float h = 30.0f;
	if (ui.Button(IsPlaying() ? "Stop###play" : "Play###play", { .Width = UI::Size::Fixed(76.0f), .Primary = !IsPlaying(), .Height = h }))
	{
		IsPlaying() ? Stop() : Play();
	}
	ui.SetTooltip(IsPlaying() ? "Stop: back to the edited scene (Ctrl+P)" : "Play the scene: scripts run (Ctrl+P)");
	{
		const char* mode = m_PlayMode == PlayMode::InViewport ? "In viewport" : m_PlayMode == PlayMode::Maximized ? "Maximized" : "Game window";
		if (ui.Button(std::string(mode) + "###playmode", { .Height = h, .TrailIcon = UI::Icon::ChevronDown })) ui.OpenPopup("##play_menu");
		ui.SetTooltip("Where Play shows the game, and whether it takes the input at once");
		DrawPlayMenu(ui);
	}
	if (IsPlaying() && ui.Button(m_Paused ? "Resume###pause" : "Pause###pause", { .Width = UI::Size::Fixed(80.0f), .Height = h }))
	{
		m_Paused = !m_Paused;
	}
	if (IsPlaying())
	{
		ui.SetTooltip("Pause / resume the game (Ctrl+Shift+P)");
		if (ui.Button("Step###step", { .Height = h }))
		{
			m_Paused = true;
			m_StepFrame = true;
		}
		ui.SetTooltip("Pause and advance the game by one frame: physics, scripts, sound (Ctrl+Alt+P)");
	}
	ui.Spacer(UI::Size::Fixed(8.0f), UI::Size::Fixed(1.0f));

	if (ui.Button("Save", { .Height = h }) ) SaveScene();
	ui.SetTooltip("Save " + m_Settings.ScenePath + " (Ctrl+S)");
	if (!IsPlaying())
	{
		if (ui.Button("Build###build", { .Height = h })) ui.OpenPopup("##build_menu");
		ui.SetTooltip("Build the game: a folder that runs without the editor (Build and Run starts it)");
		DrawBuildMenu(ui);
	}
	if (!IsPlaying())
	{
		const std::string undo = "Undo (" + std::to_string(m_History.GetUndoCount()) + ")###undo";
		const std::string redo = "Redo (" + std::to_string(m_History.GetRedoCount()) + ")###redo";
		if (ui.Button(undo, { .Height = h })) Undo();
		ui.SetTooltip("Undo (Ctrl+Z)");
		if (ui.Button(redo, { .Height = h })) Redo();
		ui.SetTooltip("Redo (Ctrl+Y)");
		if (ui.Button("History", { .Height = h })) ui.OpenPopup("##history_menu");
		ui.SetTooltip("Every undo step: click one to go back (or forward) to it");
		DrawHistoryMenu(ui);
	}
	ui.Spacer(UI::Size::Fixed(8.0f), UI::Size::Fixed(1.0f));

	if (!IsPlaying())
	{
		if (ui.Button("Move (W)", { .Primary = m_Gizmo.Mode == GizmoMode::Translate, .Height = h })) m_Gizmo.Mode = GizmoMode::Translate;
		ui.SetTooltip("Move the selection along an axis (W)");
		if (ui.Button("Rotate (E)", { .Primary = m_Gizmo.Mode == GizmoMode::Rotate, .Height = h })) m_Gizmo.Mode = GizmoMode::Rotate;
		ui.SetTooltip("Rotate the selection around an axis (E)");
		if (ui.Button("Scale (R)", { .Primary = m_Gizmo.Mode == GizmoMode::Scale, .Height = h })) m_Gizmo.Mode = GizmoMode::Scale;
		ui.SetTooltip("Scale the selection along an axis (R)");
		if (ui.Button(m_Gizmo.LocalSpace ? "Local###space" : "World###space", { .Height = h })) m_Gizmo.LocalSpace = !m_Gizmo.LocalSpace;
		ui.SetTooltip(m_Gizmo.LocalSpace ? "Move / rotate along the object's own axes (X: world axes)" : "Move / rotate along the world axes (X: the object's own axes)");
		if (ui.Button(m_PivotCenter ? "Center###pivot" : "Pivot###pivot", { .Height = h })) m_PivotCenter = !m_PivotCenter;
		ui.SetTooltip(m_PivotCenter ? "Several selected: the gizmo sits at their centre and turns / scales them around it (Z: on the active object)"
			: "The gizmo sits on the active object, the others follow it (Z: at the centre of the selection)");
	}

	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	ui.LabelDim((m_Dirty ? "* " : "") + m_Settings.ScenePath + (m_SceneStatus.empty() ? std::string() : "   -   " + m_SceneStatus));
	ui.Spacer(UI::Size::Fixed(8.0f), UI::Size::Fixed(1.0f));
	if (ui.Button(m_ViewportMaximized ? "Panels" : "Maximize", { .Height = h })) m_ViewportMaximized = !m_ViewportMaximized;
	ui.SetTooltip(m_ViewportMaximized ? "Show the panels again" : "Hide the panels: the viewport fills the window");
	if (ui.Button("Profiler", { .Height = h })) m_ShowProfiler = !m_ShowProfiler;
	ui.SetTooltip("Where each frame's time goes: scripts, physics, rendering... (Ctrl+7)");
	if (ui.Button("Input", { .Height = h })) m_ShowInput = !m_ShowInput;
	ui.SetTooltip("The game's controls by name: keys, mouse and gamepads (Xbox, PlayStation...)");
	if (ui.Button("Settings", { .Height = h })) m_ShowSettings = !m_ShowSettings;
	ui.SetTooltip("VSync, anti-aliasing, theme, window layout, debug tools");
	ui.EndBox();
}

// ------------------------------------------------------------------------------------------------
// Content browser
// ------------------------------------------------------------------------------------------------

void EditorLayer::RefreshBrowser()
{
	m_BrowserItems.clear();
	auto add = [this](const std::vector<std::string>& paths) { m_BrowserItems.insert(m_BrowserItems.end(), paths.begin(), paths.end()); };
	add(ListAssetFiles("Scenes://", [](std::string_view p) { return AssetExtension(p) == ".tscene"; }));
	add(ListAssetFiles("Prefabs://", [](std::string_view p) { return AssetExtension(p) == ".tprefab"; }));
	add(ListAssetFiles("Models://", [](std::string_view p) { return AssetManager::IsModelFile(p); }));
	add(ListAssetFiles("Textures://", [](std::string_view p) { return AssetManager::IsImageFile(p); }));
	add(ListAssetFiles("Audio://", [](std::string_view p) { return AssetExtension(p) == ".wav"; }));
	add(ListAssetFiles("Materials://", [](std::string_view p) { return AssetExtension(p) == ".tmat"; }));
	m_BrowserValid = true;
}

void EditorLayer::DrawContentBrowser(UI::Context& ui, float height)
{
	const UI::Theme& t = ui.GetTheme();
	if (!m_BrowserValid) RefreshBrowser();

	UI::BoxStyle panel = PanelStyle(t);
	panel.Width = UI::Size::Grow();
	panel.Height = UI::Size::Fixed(height);
	const bool dropHover = ui.IsDropHovered("##browser", "entity");
	if (dropHover)
	{
		panel.BorderColor = t.Accent;
		panel.BorderWidth = 2.0f;
	}
	ui.BeginBox("##browser", panel);

	// ---- Header: filters, search, scene files ----
	UI::BoxStyle header;
	header.Dir = UI::Direction::Row;
	header.Width = UI::Size::Grow();
	header.Height = UI::Size::Fixed(40.0f);
	header.Pad = UI::Padding::XY(12.0f, 0.0f);
	header.Gap = 6.0f;
	header.CrossAlign = UI::Align::Center;
	ui.BeginBox({}, header);
	DrawBottomTabs(ui);
	ui.Spacer(UI::Size::Fixed(10.0f), UI::Size::Fixed(1.0f));
	static const char* kFilters[] = { "All", "Scenes", "Prefabs", "Models", "Textures", "Materials", "Audio" };
	for (int i = 0; i < 7; ++i)
	{
		if (ui.Button(std::string(kFilters[i]) + "###filter" + std::to_string(i), { .Primary = m_BrowserFilter == i, .Height = 26.0f }))
		{
			m_BrowserFilter = i;
		}
	}
	ui.Spacer(UI::Size::Fixed(10.0f), UI::Size::Fixed(1.0f));
	ui.InputText("###browser_search", m_BrowserSearch, { .Placeholder = "Search", .Width = UI::Size::Fixed(170.0f) });
	if (ui.Button("Refresh", { .Height = 26.0f })) { m_BrowserValid = false; }
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	ui.InputText("###scenename", m_ScenePathInput, { .Placeholder = "Scene name", .Width = UI::Size::Fixed(150.0f) });
	if (ui.Button("New scene", { .Height = 26.0f }) && !m_ScenePathInput.empty() && ConfirmDiscard("new"))
	{
		std::string path = m_ScenePathInput;
		if (path.find("://") == std::string::npos) path = "Scenes://" + path;
		if (AssetExtension(path) != ".tscene") path += ".tscene";
		NewScene(path);
	}
	if (ui.Button("Save as", { .Height = 26.0f }) && !m_ScenePathInput.empty())
	{
		std::string path = m_ScenePathInput;
		if (path.find("://") == std::string::npos) path = "Scenes://" + path;
		if (AssetExtension(path) != ".tscene") path += ".tscene";
		if (SaveSceneAs(path))
		{
			m_BrowserValid = false;
			if (m_Thumbnails) m_Thumbnails->Invalidate(path);
		}
	}
	ui.EndBox();
	ui.Separator();

	// ---- Path: Content > Models > Table ----
	DrawBreadcrumbs(ui);
	m_VisibleTiles.clear();

	// ---- Tiles ----
	BeginPanelContent(ui, "##browser_content", height - 41.0f - 34.0f);
	static const char* kFilterTypes[] = { nullptr, "Scene", "Prefab", "Model", "Texture", "Material", "Audio" };
	const std::string search = Lower(m_BrowserSearch);
	auto passesFilter = [&](const std::string& path)
	{
		const char* type = TypeOf(path).Name;
		if (std::string_view(type) == "File") return false;   // only what the editor can use
		return !kFilterTypes[m_BrowserFilter] || std::string_view(type) == kFilterTypes[m_BrowserFilter];
	};

	// What to show: search results (everywhere), the content roots, or one folder.
	std::vector<std::pair<std::string, std::string>> folders;   // path, label
	std::vector<const std::string*> files;
	if (!search.empty())
	{
		for (const std::string& path : m_BrowserItems)
		{
			if (passesFilter(path) && Lower(FileName(path)).find(search) != std::string::npos) files.push_back(&path);
		}
	}
	else if (m_BrowserFolder.empty())
	{
		std::vector<std::string> unusedFolders, unusedFiles;
		for (const char* root : { "Scenes://", "Prefabs://", "Models://", "Textures://", "Materials://", "Audio://" })
		{
			if (ListAssetFolder(root, unusedFolders, unusedFiles)) folders.emplace_back(root, std::string(root).substr(0, std::string(root).size() - 3));
		}
		// A type filter at the top level: every file of that type, wherever it is.
		if (m_BrowserFilter != 0)
		{
			for (const std::string& path : m_BrowserItems)
			{
				if (passesFilter(path)) files.push_back(&path);
			}
		}
	}
	else
	{
		if (m_ListedFolder != m_BrowserFolder || !m_BrowserValid)
		{
			ListAssetFolder(m_BrowserFolder, m_FolderFolders, m_FolderFiles);
			m_ListedFolder = m_BrowserFolder;
		}
		for (const std::string& folder : m_FolderFolders) folders.emplace_back(folder, FileName(folder));
		for (const std::string& path : m_FolderFiles)
		{
			if (passesFilter(path)) files.push_back(&path);
		}
	}

	if (folders.empty() && files.empty())
	{
		ui.LabelDim(!search.empty() ? "Nothing matches" : "Empty folder - drag an entity here to make a prefab");
	}

	UI::Rect area;
	const float width = ui.GetBoxRect("##browser_content", area) ? area.W - 20.0f : 800.0f;
	const float gap = 8.0f;
	const size_t columns = static_cast<size_t>(std::max(1, static_cast<int>((width + gap) / (kTileWidth + gap))));
	const size_t count = folders.size() + files.size();
	for (size_t i = 0; i < count; i += columns)
	{
		ui.BeginRow(gap, UI::Align::Start);
		for (size_t j = i; j < std::min(count, i + columns); ++j)
		{
			if (j < folders.size()) DrawFolderTile(ui, folders[j].first, folders[j].second);
			else DrawAssetTile(ui, *files[j - folders.size()]);
		}
		ui.EndRow();
	}

	ui.LabelDim(ui.IsDragging("entity") ? "Drop here to save it as a prefab (in this folder)"
		: ui.IsDragging("asset") ? "Drop on a folder to move the file there"
		: "Double-click a folder to open it - drag a file into the view to place it - drag an entity here to make a prefab");
	ui.EndBox();   // content
	ui.EndBox();   // panel
	DrawAssetMenu(ui);

	UI::DragPayload drop;
	if (ui.AcceptDrop("##browser", "entity", &drop))
	{
		if (Entity entity = m_Scene.FindEntityByUUID(std::strtoull(drop.Data.c_str(), nullptr, 10)))
		{
			SaveEntityAsPrefabIn(entity, m_BrowserFolder);
		}
	}
}

void EditorLayer::SaveEntityAsPrefabIn(Entity entity, const std::string& folder)
{
	// In the open folder; at the content roots, in Prefabs://.
	const std::string directory = folder.empty() ? std::string("Prefabs://") : folder;
	const std::string path = directory + (directory.ends_with("://") ? "" : "/") + SafeFileName(entity.GetName()) + ".tprefab";
	if (SavePrefab(entity, path))
	{
		m_BrowserValid = false;
		m_BrowserSelected = path;
	}
}

void EditorLayer::DrawBreadcrumbs(UI::Context& ui)
{
	UI::BoxStyle bar;
	bar.Dir = UI::Direction::Row;
	bar.Width = UI::Size::Grow();
	bar.Height = UI::Size::Fixed(34.0f);
	bar.Pad = UI::Padding::XY(12.0f, 0.0f);
	bar.Gap = 2.0f;
	bar.CrossAlign = UI::Align::Center;
	ui.BeginBox({}, bar);

	if (ui.Button("Content###crumb_root", { .Primary = m_BrowserFolder.empty() && m_BrowserSearch.empty(), .Height = 24.0f }))
	{
		m_BrowserFolder.clear();
		m_BrowserSearch.clear();
	}
	if (!m_BrowserFolder.empty())
	{
		// "Models://Table/Rocks" -> Models, Table, Rocks; each one opens its folder.
		const size_t root = m_BrowserFolder.find("://");
		std::string current = m_BrowserFolder.substr(0, root + 3);
		std::vector<std::pair<std::string, std::string>> crumbs = { { current, m_BrowserFolder.substr(0, root) } };
		std::string rest = m_BrowserFolder.substr(root + 3);
		size_t pos = 0;
		while (pos < rest.size())
		{
			size_t slash = rest.find('/', pos);
			if (slash == std::string::npos) slash = rest.size();
			const std::string part = rest.substr(pos, slash - pos);
			if (!part.empty())
			{
				current += (current.ends_with("://") ? "" : "/") + part;
				crumbs.emplace_back(current, part);
			}
			pos = slash + 1;
		}
		for (size_t i = 0; i < crumbs.size(); ++i)
		{
			ui.Symbol(UI::Icon::ChevronRight, 9.0f, ui.GetTheme().TextDim);
			if (ui.Button(crumbs[i].second + "###crumb" + std::to_string(i), { .Primary = i + 1 == crumbs.size(), .Height = 24.0f }))
			{
				m_BrowserFolder = crumbs[i].first;
				m_BrowserSearch.clear();
			}
		}
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		if (ui.Button("New folder", { .Height = 24.0f })) CreateFolder();
	}
	ui.EndBox();
}

void EditorLayer::DrawFolderTile(UI::Context& ui, const std::string& path, const std::string& label)
{
	const UI::Theme& t = ui.GetTheme();
	const UI::Color folderColor = UI::Color::Hex(0xE8C46A);
	const std::string id = "##folder_" + path;
	const bool dropHover = ui.IsDropHovered(id, "asset") || ui.IsDropHovered(id, "entity");

	m_VisibleTiles.push_back(path);
	ui.BeginButtonBox(id, TileStyle(ui, id, IsAssetSelected(path), dropHover));

	UI::BoxStyle icon;
	icon.Width = UI::Size::Fixed(kThumbnailSize);
	icon.Height = UI::Size::Fixed(kThumbnailSize);
	icon.Radius = 4.0f;
	icon.Background = folderColor.WithAlpha(0.16f);
	icon.CrossAlign = UI::Align::Center;
	icon.MainJustify = UI::Justify::Center;
	ui.BeginBox({}, icon);
	// A folder shape: a tab over a body.
	UI::BoxStyle tab;
	tab.Width = UI::Size::Fixed(30.0f);
	tab.Height = UI::Size::Fixed(8.0f);
	tab.Radius = 2.0f;
	tab.Background = folderColor.WithAlpha(0.85f);
	UI::BoxStyle body;
	body.Width = UI::Size::Fixed(62.0f);
	body.Height = UI::Size::Fixed(40.0f);
	body.Radius = 4.0f;
	body.Background = folderColor;
	UI::BoxStyle tabRow;
	tabRow.Width = UI::Size::Fixed(62.0f);
	ui.BeginBox({}, tabRow);
	ui.BeginBox({}, tab);
	ui.EndBox();
	ui.EndBox();
	ui.BeginBox({}, body);
	ui.EndBox();
	ui.EndBox();

	if (m_RenamingAsset == path)
	{
		if (m_AssetRenameFocusPending)
		{
			ui.SetKeyboardFocus("###asset_rename");
			m_AssetRenameFocusPending = false;
		}
		ui.InputText("###asset_rename", m_AssetRenameBuffer, { .Width = UI::Size::Fixed(kThumbnailSize), .MaxLength = 64 });
		const bool escape = Input::IsKeyDown(Key::Escape);
		if (ui.IsLastItemSubmitted() || (!ui.WantsKeyboard() && !escape))
		{
			const std::string target = m_AssetRenameBuffer;
			m_RenamingAsset.clear();
			if (!target.empty() && target != label) RenameAsset(path, target);
		}
		else if (escape)
		{
			m_RenamingAsset.clear();
		}
	}
	else
	{
		ui.Text(label, 13.0f, t.Text);
	}
	ui.Text("Folder", 11.0f, folderColor);
	ui.EndBox();
	ui.SetTooltip(path + "\nDouble-click to open, drop files here to move them");
	if (ui.IsLastItemHovered() && Input::IsMouseButtonDown(MouseButton::Left) && !path.ends_with("://"))
	{
		const bool ctrl = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
		const bool shift = Input::IsKeyPressed(Key::LeftShift) || Input::IsKeyPressed(Key::RightShift);
		if (ctrl || shift || !IsAssetSelected(path)) ClickSelectAsset(path, ctrl, shift);   // keeps a group to drag it
		m_FocusPanel = Panel::Browser;
	}
	if (!path.ends_with("://"))
	{
		const std::string data = DragData(path);
		const size_t count = static_cast<size_t>(std::count(data.begin(), data.end(), '\n')) + 1;
		ui.BeginDragSource("asset", data, count > 1 ? std::to_string(count) + " items" : label);
	}

	// Top-level content folders are mount points: they are not renamed or deleted.
	const bool topLevel = path.ends_with("://");
	if (ui.IsLastItemRightClicked() && !topLevel)
	{
		m_ContextAsset = path;
		m_ContextIsFolder = true;
		ui.OpenPopup("##asset_menu");
	}

	if (ui.IsLastItemDoubleClicked())
	{
		m_BrowserFolder = path;
		m_BrowserSearch.clear();
	}

	UI::DragPayload drop;
	if (ui.AcceptDrop(id, "asset", &drop))
	{
		size_t start = 0;
		while (start <= drop.Data.size())
		{
			size_t end = drop.Data.find('\n', start);
			if (end == std::string::npos) end = drop.Data.size();
			const std::string item = drop.Data.substr(start, end - start);
			if (!item.empty() && item != path) MoveAsset(item, path);
			start = end + 1;
		}
		m_BrowserSelection.clear();
	}
	else if (ui.AcceptDrop(id, "entity", &drop))
	{
		if (Entity entity = m_Scene.FindEntityByUUID(std::strtoull(drop.Data.c_str(), nullptr, 10))) SaveEntityAsPrefabIn(entity, path);
	}
}

void EditorLayer::DrawAssetTile(UI::Context& ui, const std::string& path)
{
	const UI::Theme& t = ui.GetTheme();
	const AssetType type = TypeOf(path);
	const bool selected = IsAssetSelected(path);

	m_VisibleTiles.push_back(path);
	const std::string id = "##tile_" + path;
	const UI::Interaction in = ui.BeginButtonBox(id, TileStyle(ui, id, selected, false));

	// Preview, or a placeholder with the type while it renders.
	const uint32 preview = m_Thumbnails ? m_Thumbnails->Get(path) : 0;
	if (preview != 0)
	{
		ui.Image(preview, { kThumbnailSize, kThumbnailSize }, 4.0f);
	}
	else
	{
		UI::BoxStyle placeholder;
		placeholder.Width = UI::Size::Fixed(kThumbnailSize);
		placeholder.Height = UI::Size::Fixed(kThumbnailSize);
		placeholder.Radius = 4.0f;
		placeholder.Background = type.Color.WithAlpha(0.18f);
		placeholder.CrossAlign = UI::Align::Center;
		placeholder.MainJustify = UI::Justify::Center;
		ui.BeginBox({}, placeholder);
		ui.Text(type.Name, 14.0f, type.Color);
		ui.EndBox();
	}

	if (m_RenamingAsset == path)
	{
		if (m_AssetRenameFocusPending)
		{
			ui.SetKeyboardFocus("###asset_rename");
			m_AssetRenameFocusPending = false;
		}
		ui.InputText("###asset_rename", m_AssetRenameBuffer, { .Width = UI::Size::Fixed(kThumbnailSize), .MaxLength = 64 });
		const bool escape = Input::IsKeyDown(Key::Escape);
		if (ui.IsLastItemSubmitted() || (!ui.WantsKeyboard() && !escape))
		{
			const std::string target = m_AssetRenameBuffer;
			m_RenamingAsset.clear();
			if (!target.empty() && target != Stem(path)) RenameAsset(path, target);
		}
		else if (escape)
		{
			m_RenamingAsset.clear();
		}
	}
	else
	{
		ui.Text(Stem(path), 13.0f, t.Text);
	}
	ui.Text(type.Name, 11.0f, type.Color);
	ui.EndBox();
	ui.SetTooltip(path + "\n" + type.Name + "  -  double-click to " + (std::string(type.Name) == "Scene" ? "open" : std::string(type.Name) == "Texture" ? "apply" : "place")
		+ ", drag into the view, right-click for more");

	if (ui.IsLastItemRightClicked())
	{
		m_ContextAsset = path;
		m_ContextIsFolder = false;
		m_FocusPanel = Panel::Browser;
		m_BrowserSelected = path;
		ui.OpenPopup("##asset_menu");
	}
	{
		const std::string data = DragData(path);
		const size_t count = static_cast<size_t>(std::count(data.begin(), data.end(), '\n')) + 1;
		ui.BeginDragSource("asset", data, count > 1 ? std::to_string(count) + " files" : Stem(path));
	}

	if (in.Clicked)
	{
		const bool ctrl = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
		const bool shift = Input::IsKeyPressed(Key::LeftShift) || Input::IsKeyPressed(Key::RightShift);
		// Double-click: open / place / apply.
		const float now = m_EditorTime;
		if (!ctrl && !shift && m_BrowserSelected == path && now - m_LastTileClick < 0.4f)
		{
			ActivateAsset(path, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target, {});
		}
		ClickSelectAsset(path, ctrl, shift);
		m_LastTileClick = now;
		m_InspectAsset = true;   // the inspector shows this file (or the selection)
		m_FocusPanel = Panel::Browser;
	}
}

UI::BoxStyle EditorLayer::TileStyle(UI::Context& ui, const std::string& id, bool selected, bool dropHover) const
{
	// Hover lightens the tile smoothly, pressing darkens it a little, the selection is lit up
	// in the accent colour with a stronger border.
	const UI::Theme& t = ui.GetTheme();
	const UI::Interaction peek = ui.PeekInteraction(id);
	const float hover = ui.AnimateTowards(id + "#hover", peek.Hovered || dropHover ? 1.0f : 0.0f);
	const float select = ui.AnimateTowards(id + "#select", selected ? 1.0f : 0.0f);

	UI::Color background = UI::Color::Lerp(t.Widget.WithAlpha(0.45f), t.WidgetActive.WithAlpha(0.95f), hover);
	background = UI::Color::Lerp(background, UI::Color::Lerp(t.Accent.WithAlpha(0.30f), t.Accent.WithAlpha(0.45f), hover), select);
	if (peek.Held) background = UI::Color::Lerp(background, t.Widget, 0.5f);
	if (dropHover) background = UI::Color::Lerp(background, t.Accent.WithAlpha(0.5f), 0.7f);

	UI::BoxStyle tile;
	tile.Dir = UI::Direction::Column;
	tile.Width = UI::Size::Fixed(kTileWidth);
	tile.Pad = UI::Padding::All(7.0f);
	tile.Gap = 3.0f;
	tile.Radius = 7.0f;
	tile.ClipChildren = true;
	tile.CrossAlign = UI::Align::Start;
	tile.Background = background;
	tile.BorderColor = UI::Color::Lerp(UI::Color::Lerp(t.WidgetBorder.WithAlpha(0.5f), t.AccentHover.WithAlpha(0.7f), hover * 0.6f), t.Accent, std::max(select, dropHover ? 1.0f : 0.0f));
	tile.BorderWidth = 1.0f + std::max(select, dropHover ? 1.0f : 0.0f);
	tile.DropShadow = hover > 0.01f || select > 0.01f
		? UI::Shadow{ UI::Color(0.0f, 0.0f, 0.0f, 0.35f * std::max(hover, select)), { 0.0f, 3.0f }, 10.0f }
		: UI::Shadow{};
	return tile;
}

// ------------------------------------------------------------------------------------------------
// Placing assets
// ------------------------------------------------------------------------------------------------

void EditorLayer::ActivateAsset(const std::string& path, const glm::vec3& position, Entity target)
{
	const std::string type = TypeOf(path).Name;
	if (type == "Scene")
	{
		if (path != m_Settings.ScenePath && ConfirmDiscard("open " + path)) OpenScene(path);
	}
	else if (type == "Prefab")
	{
		InstantiatePrefab(path, position);
	}
	else if (type == "Model")
	{
		ImportModel(path, position);
	}
	else if (type == "Audio")
	{
		PreviewSound(IsPreviewing(path) ? std::string() : path);   // double-click: listen (again: stop)
	}
	else if (type == "Material")
	{
		AssignMaterial(target ? target : m_Selected, path);   // onto the object under the mouse, or the selection
	}
	else if (type == "Texture")
	{
		Entity entity = target ? target : m_Selected;
		if (!entity || !entity.HasComponent<MeshRendererComponent>())
		{
			m_SceneStatus = "Drop a texture on an object (or select one)";
			return;
		}
		auto& renderer = entity.GetComponent<MeshRendererComponent>();
		const MaterialTextureSlot& slot = kMaterialTextureSlots[std::min(m_TextureSlot, kMaterialTextureSlots.size() - 1)];
		if (Ref<RHITexture> texture = m_Assets->LoadTexture(slot.SRGB ? path : AssetManager::LinearName(path)))
		{
			renderer.*slot.Member = texture;
			m_Selected = entity;
			m_SceneStatus = std::string(slot.Label) + ": " + FileName(path) + " on " + entity.GetName();
		}
	}
}

void EditorLayer::DropAssetInViewport(const std::string& data)
{
	// Several files: each one placed a little further along X.
	if (data.find('\n') != std::string::npos)
	{
		std::vector<std::string> paths;
		size_t start = 0;
		while (start <= data.size())
		{
			size_t end = data.find('\n', start);
			if (end == std::string::npos) end = data.size();
			if (end > start) paths.push_back(data.substr(start, end - start));
			start = end + 1;
		}
		std::vector<uint64> placed;
		for (size_t i = 0; i < paths.size(); ++i)
		{
			const std::string type = TypeOf(paths[i]).Name;
			if (type != "Model" && type != "Prefab") continue;
			DropAssetInViewport(paths[i]);
			if (m_Selected)
			{
				m_Selected.GetTransform().Position.x += 1.5f * static_cast<float>(placed.size());
				placed.push_back(m_Selected.GetUUID());
			}
		}
		if (!placed.empty())
		{
			m_SelectionSet = placed;
			m_SelectionPrimary = m_Selected;
			m_SceneStatus = "Placed " + std::to_string(placed.size()) + " assets";
		}
		return;
	}
	const std::string& path = data;
	// Where the mouse points: on an object, else on the ground plane (y = 0), else the camera target.
	glm::vec3 position = IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target;
	Entity target;
	Ray ray;
	if (GetMouseRay(ray))
	{
		const PickResult hit = PickEntity(m_Scene, ray);
		if (hit.Hit)
		{
			target = hit.Hit;
			position = hit.Point;
		}
		else if (std::abs(ray.Direction.y) > 1e-4f)
		{
			const float t = -ray.Origin.y / ray.Direction.y;
			if (t > 0.0f && t < 500.0f) position = ray.Origin + ray.Direction * t;
		}
	}
	if (TypeOf(path).Name == std::string_view("Audio"))
	{
		CreateAudioSource(path, position, {}, target);   // onto an object: it plays the sound
		return;
	}
	ActivateAsset(path, position, target);
}

Entity EditorLayer::CreateAudioSource(const std::string& path, const glm::vec3& position, Entity parent, Entity onto)
{
	auto clip = Application::Get().GetAudio().LoadClip(path);
	const bool ambience = clip && clip->GetDuration() > 8.0f;
	Entity entity = onto;
	if (!entity)
	{
		std::string name = FileName(path);
		name = name.substr(0, name.rfind('.'));
		entity = m_Scene.CreateEntity(name.empty() ? std::string("Sound") : name, parent);
		entity.GetTransform().Position = parent ? glm::vec3(0.0f) : position;
	}
	auto& source = entity.HasComponent<AudioSourceComponent>() ? entity.GetComponent<AudioSourceComponent>() : entity.AddComponent<AudioSourceComponent>();
	source.Clip = path;
	if (!onto || !onto.HasComponent<AudioSourceComponent>())
	{
		source.Loop = ambience;
		source.Spatial = !ambience;
		source.Volume = ambience ? 0.5f : 1.0f;
	}
	m_Selected = m_SelectionPrimary = entity;
	m_SelectionSet = { entity.GetUUID() };
	m_CollapsedComponents.erase("Audio Source");
	m_SceneStatus = FileName(path) + (onto ? " on " + entity.GetName() : std::string(ambience ? " added (looping ambience)" : " added (3D sound)"));
	return entity;
}

// ------------------------------------------------------------------------------------------------
// Bottom panel tabs, console
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawBottomTabs(UI::Context& ui)
{
	const Core::LogHistory& log = Core::LogHistory::Instance();
	const size_t warnings = log.GetCount(Core::LogLevel::Warning);
	const size_t errors = log.GetCount(Core::LogLevel::Error);

	if (ui.Button("Content###tab_content", { .Primary = m_BottomTab == 0, .Height = 26.0f })) m_BottomTab = 0;
	std::string console = "Console";
	if (errors > 0) console += "  " + std::to_string(errors) + " error" + (errors > 1 ? "s" : "");
	else if (warnings > 0) console += "  " + std::to_string(warnings) + " warning" + (warnings > 1 ? "s" : "");
	if (ui.Button(console + "###tab_console", { .Primary = m_BottomTab == 1, .Height = 26.0f })) m_BottomTab = 1;
}

void EditorLayer::DrawConsole(UI::Context& ui, float height)
{
	const UI::Theme& t = ui.GetTheme();
	Core::LogHistory& log = Core::LogHistory::Instance();

	UI::BoxStyle panel = PanelStyle(t);
	panel.Width = UI::Size::Grow();
	panel.Height = UI::Size::Fixed(height);
	ui.BeginBox("##console", panel);

	UI::BoxStyle header;
	header.Dir = UI::Direction::Row;
	header.Width = UI::Size::Grow();
	header.Height = UI::Size::Fixed(40.0f);
	header.Pad = UI::Padding::XY(12.0f, 0.0f);
	header.Gap = 6.0f;
	header.CrossAlign = UI::Align::Center;
	ui.BeginBox({}, header);
	DrawBottomTabs(ui);
	ui.Spacer(UI::Size::Fixed(10.0f), UI::Size::Fixed(1.0f));
	if (ui.Button("Clear", { .Height = 26.0f })) log.Clear();
	static const char* kLevels[] = { "Info", "Warnings", "Errors" };
	static const Core::LogLevel kLevelValues[] = { Core::LogLevel::Info, Core::LogLevel::Warning, Core::LogLevel::Error };
	for (int i = 0; i < 3; ++i)
	{
		const std::string label = std::string(kLevels[i]) + " (" + std::to_string(log.GetCount(kLevelValues[i])) + ")###level" + std::to_string(i);
		if (ui.Button(label, { .Primary = m_ConsoleShow[i], .Height = 26.0f })) m_ConsoleShow[i] = !m_ConsoleShow[i];
	}
	ui.Spacer(UI::Size::Fixed(10.0f), UI::Size::Fixed(1.0f));
	ui.InputText("###console_search", m_ConsoleSearch, { .Placeholder = "Filter", .Width = UI::Size::Fixed(200.0f) });
	ui.EndBox();
	ui.Separator();

	// Newest first, so the latest message is always in view.
	BeginPanelContent(ui, "##console_content", height - 41.0f);
	log.Snapshot(m_ConsoleLines);
	const std::string filter = Lower(m_ConsoleSearch);
	int shown = 0;
	for (auto it = m_ConsoleLines.rbegin(); it != m_ConsoleLines.rend() && shown < 300; ++it)
	{
		const int level = it->Level == Core::LogLevel::Error ? 2 : it->Level == Core::LogLevel::Warning ? 1 : 0;
		if (!m_ConsoleShow[level]) continue;
		if (!filter.empty() && Lower(it->Message).find(filter) == std::string::npos) continue;

		const UI::Color color = level == 2 ? UI::Color::Hex(0xFF6B6B) : level == 1 ? UI::Color::Hex(0xFFD166) : t.Text;
		ui.BeginRow(10.0f, UI::Align::Start);
		ui.Text(it->Time, 12.0f, t.TextDim);
		ui.Text(level == 2 ? "ERROR" : level == 1 ? "WARN " : "INFO ", 12.0f, color.WithAlpha(0.9f));
		ui.TextWrapped(it->Message);
		ui.EndRow();
		++shown;
	}
	if (shown == 0) ui.LabelDim("No messages");
	ui.EndBox();
	ui.EndBox();
}

// ------------------------------------------------------------------------------------------------
// Viewport overlay: snapping, grid, camera speed
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawViewportOverlay(UI::Context& ui)
{
	const UI::Theme& t = ui.GetTheme();
	UI::BoxStyle bar;
	bar.Floating = true;
	bar.Offset = { 10.0f, 10.0f };
	bar.Dir = UI::Direction::Row;
	bar.Gap = 4.0f;
	bar.Pad = UI::Padding::All(4.0f);
	bar.Radius = t.WidgetRadius + 2.0f;
	bar.CrossAlign = UI::Align::Center;
	bar.Background = UI::Color::Hex(0x0B0D12, 0.65f);
	ui.BeginBox("##viewport_tools", bar);
	DrawViewTabs(ui);
	if (!ShowsSceneView())
	{
		ui.Text(IsPlaying() ? (m_GameFocus ? "Game has the input (Esc)" : "Click to play") : "Primary camera preview", 12.0f, t.TextDim);
		ui.EndBox();
		return;
	}
	ui.Spacer(UI::Size::Fixed(6.0f), UI::Size::Fixed(1.0f));
	if (ui.Button("Snap", { .Primary = m_SnapAlways, .Height = 26.0f })) m_SnapAlways = !m_SnapAlways;
	{
		char tip[96];
		std::snprintf(tip, sizeof(tip), "Snap moves to %.2f m and rotations to %.0f degrees (Ctrl inverts it; steps in Settings)", m_SnapMove, m_SnapRotate);
		ui.SetTooltip(tip);
	}
	if (ui.Button("Grid", { .Primary = m_ShowGrid, .Height = 26.0f })) m_ShowGrid = !m_ShowGrid;
	ui.SetTooltip("Show the ground grid");
	if (ui.Button("Focus (F)", { .Height = 26.0f })) FocusSelected();
	ui.SetTooltip("Frame the selection (F)");
	ui.Spacer(UI::Size::Fixed(6.0f), UI::Size::Fixed(1.0f));
	// Views (Unity's scene gizmo): axis views are orthographic, Persp goes back to perspective.
	if (ui.Button(m_EditorCamera.Orthographic ? "Ortho###projection" : "Persp###projection", { .Primary = m_EditorCamera.Orthographic, .Height = 26.0f }))
	{
		m_EditorCamera.Orthographic = !m_EditorCamera.Orthographic;
	}
	ui.SetTooltip("Perspective or orthographic projection");
	if (ui.Button("Top", { .Height = 26.0f })) { m_EditorCamera.SetView(m_EditorCamera.Yaw, 1.5707f); m_EditorCamera.Orthographic = true; }
	ui.SetTooltip("Look straight down (orthographic)");
	if (ui.Button("Front", { .Height = 26.0f })) { m_EditorCamera.SetView(0.0f, 0.0f); m_EditorCamera.Orthographic = true; }
	ui.SetTooltip("Look along -Z (orthographic)");
	if (ui.Button("Right", { .Height = 26.0f })) { m_EditorCamera.SetView(1.5707963f, 0.0f); m_EditorCamera.Orthographic = true; }
	ui.SetTooltip("Look along -X (orthographic)");
	char speed[48];
	std::snprintf(speed, sizeof(speed), "Fly %.1f m/s", m_EditorCamera.FlySpeed);
	ui.Text(speed, 12.0f, t.TextDim);
	ui.EndBox();
}

// ------------------------------------------------------------------------------------------------
// Content browser: right-click menu and file actions
// ------------------------------------------------------------------------------------------------

namespace
{
	std::filesystem::path DiskPathOf(const std::string& path)
	{
		if (auto resolved = FileSystem::VirtualFileSystem::Instance().ResolveDiskPath(FileSystem::Path(path)))
		{
			const std::string disk = resolved->String();
			return std::filesystem::path(std::u8string(disk.begin(), disk.end()));
		}
		return {};
	}

	std::string Utf8(const std::filesystem::path& path)
	{
		const std::u8string text = path.u8string();
		return std::string(text.begin(), text.end());
	}
}

void EditorLayer::DrawAssetMenu(UI::Context& ui)
{
	if (!ui.BeginPopup("##asset_menu"))
	{
		return;
	}
	const std::string path = m_ContextAsset;
	const std::string type = TypeOf(path).Name;
	if (m_ContextIsFolder)
	{
		if (ui.MenuItem("Open", "Double-click")) { m_BrowserFolder = path; m_BrowserSearch.clear(); }
	}
	else
	{
		const char* open = type == "Scene" ? "Open" : type == "Texture" ? "Apply to selection" : "Place in scene";
		if (ui.MenuItem(open, "Double-click")) ActivateAsset(path, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target, {});
	}
	ui.MenuSeparator();
	if (ui.MenuItem("Rename"))
	{
		m_RenamingAsset = path;
		m_AssetRenameBuffer = Stem(path);
		m_AssetRenameFocusPending = true;
	}
	const std::vector<std::string> group = IsAssetSelected(path) ? SelectedAssets() : std::vector<std::string>{ path };
	const std::string many = group.size() > 1 ? " " + std::to_string(group.size()) + " items" : "";
	if (!m_ContextIsFolder && ui.MenuItem("Duplicate" + many + "###duplicate"))
	{
		for (const std::string& item : group) if (TypeOf(item).Name != std::string("File")) DuplicateAsset(item);
	}
	const bool confirming = m_PendingAssetDelete == path;
	if (ui.MenuItem(confirming ? "Click again to delete" + many + "###delete" : "Delete" + many + " (to the recycle bin)###delete"))
	{
		if (confirming)
		{
			for (const std::string& item : group) DeleteAsset(item);
			m_BrowserSelection.clear();
		}
		else
		{
			m_PendingAssetDelete = path;
			ui.OpenPopup("##asset_menu");   // keep the menu open for the confirmation
		}
	}
	ui.MenuSeparator();
	if (ui.MenuItem("Show in file browser"))
	{
		const std::filesystem::path disk = DiskPathOf(path);
		if (disk.empty() || !Platform::ShowInFileBrowser(Utf8(disk))) m_SceneStatus = "Cannot show " + path;
	}
	if (ui.MenuItem("Copy path") && ui.SetClipboardText) ui.SetClipboardText(path);
	ui.EndPopup();
}

bool EditorLayer::RenameAsset(const std::string& path, const std::string& newStem)
{
	const std::filesystem::path from = DiskPathOf(path);
	if (from.empty() || newStem.find_first_of("\\/:*?\"<>|") != std::string::npos)
	{
		m_SceneStatus = "Cannot rename " + path;
		return false;
	}
	const std::filesystem::path to = from.parent_path() / std::filesystem::path(std::u8string(newStem.begin(), newStem.end())).concat(from.extension().u8string());
	std::error_code ec;
	if (std::filesystem::exists(to, ec))
	{
		m_SceneStatus = "A file named " + Utf8(to.filename()) + " already exists";
		return false;
	}
	std::filesystem::rename(from, to, ec);
	if (ec)
	{
		m_SceneStatus = "Rename failed: " + ec.message();
		return false;
	}

	const std::string newPath = AssetDirectory(path) + (AssetDirectory(path).ends_with("://") ? "" : "/") + Utf8(to.filename());
	m_Prefabs.Forget(path);
	if (m_Thumbnails) m_Thumbnails->Invalidate(path);
	if (m_Settings.ScenePath == path) m_Settings.ScenePath = newPath;
	m_BrowserSelected = newPath;
	m_BrowserValid = false;
	m_SceneStatus = "Renamed to " + Utf8(to.filename()) + (TypeOf(path).Name == std::string("Scene") ? "" : " (scenes using the old name keep it)");
	return true;
}

bool EditorLayer::DuplicateAsset(const std::string& path)
{
	const std::filesystem::path from = DiskPathOf(path);
	if (from.empty()) return false;
	std::filesystem::path to;
	for (int i = 1; i < 100; ++i)
	{
		const std::string suffix = i == 1 ? " Copy" : " Copy " + std::to_string(i);
		to = from.parent_path() / std::filesystem::path(from.stem().u8string() + std::u8string(suffix.begin(), suffix.end()) + from.extension().u8string());
		std::error_code ec;
		if (!std::filesystem::exists(to, ec)) break;
	}
	std::error_code ec;
	std::filesystem::copy_file(from, to, ec);
	if (ec)
	{
		m_SceneStatus = "Duplicate failed: " + ec.message();
		return false;
	}
	m_BrowserValid = false;
	m_SceneStatus = "Created " + Utf8(to.filename());
	return true;
}

bool EditorLayer::DeleteAsset(const std::string& path)
{
	m_PendingAssetDelete.clear();
	if (path == m_Settings.ScenePath)
	{
		m_SceneStatus = "The open scene cannot be deleted";
		return false;
	}
	const std::filesystem::path disk = DiskPathOf(path);
	if (disk.empty() || !Platform::MoveToTrash(Utf8(disk)))
	{
		m_SceneStatus = "Cannot move " + path + " to the recycle bin";
		return false;
	}
	m_Prefabs.Forget(path);
	if (m_Thumbnails) m_Thumbnails->Invalidate(path);
	if (m_BrowserSelected == path) m_BrowserSelected.clear();
	m_BrowserValid = false;
	m_SceneStatus = "Moved " + FileName(path) + " to the recycle bin";
	return true;
}

bool EditorLayer::MoveAsset(const std::string& path, const std::string& folder)
{
	const std::filesystem::path from = DiskPathOf(path);
	std::filesystem::path to;
	if (auto resolved = FileSystem::VirtualFileSystem::Instance().ResolveWritePath(FileSystem::Path(folder)))
	{
		const std::string disk = resolved->String();
		to = std::filesystem::path(std::u8string(disk.begin(), disk.end())) / from.filename();
	}
	std::error_code ec;
	if (from.empty() || to.empty() || from.parent_path() == to.parent_path())
	{
		return false;
	}
	if (std::filesystem::exists(to, ec))
	{
		m_SceneStatus = "A file named " + Utf8(to.filename()) + " is already there";
		return false;
	}
	std::filesystem::rename(from, to, ec);
	if (ec)
	{
		m_SceneStatus = "Move failed: " + ec.message();
		return false;
	}

	const std::string newPath = folder + (folder.ends_with("://") ? "" : "/") + Utf8(to.filename());
	m_Prefabs.Forget(path);
	if (m_Thumbnails) m_Thumbnails->Invalidate(path);
	if (m_Settings.ScenePath == path) m_Settings.ScenePath = newPath;
	m_BrowserSelected = newPath;
	m_BrowserValid = false;
	m_SceneStatus = "Moved to " + newPath + (TypeOf(path).Name == std::string("Scene") ? "" : " (scenes using the old path keep it)");
	return true;
}

bool EditorLayer::CreateFolder()
{
	if (m_BrowserFolder.empty()) return false;
	auto resolved = FileSystem::VirtualFileSystem::Instance().ResolveWritePath(FileSystem::Path(m_BrowserFolder));
	if (!resolved) return false;
	const std::string disk = resolved->String();
	const std::filesystem::path base(std::u8string(disk.begin(), disk.end()));
	for (int i = 1; i < 100; ++i)
	{
		const std::string name = i == 1 ? "New Folder" : "New Folder " + std::to_string(i);
		std::error_code ec;
		const std::filesystem::path folder = base / std::filesystem::path(std::u8string(name.begin(), name.end()));
		if (std::filesystem::exists(folder, ec)) continue;
		if (!std::filesystem::create_directory(folder, ec)) break;
		m_BrowserValid = false;
		m_SceneStatus = "Created " + name + " (right-click to rename)";
		return true;
	}
	m_SceneStatus = "Cannot create a folder in " + m_BrowserFolder;
	return false;
}

// ------------------------------------------------------------------------------------------------
// Toasts: every status message, bottom-right of the viewport, fading out
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawToasts(UI::Context& ui)
{
	constexpr float kDuration = 3.5f;
	std::erase_if(m_Toasts, [this](const Toast& toast) { return m_EditorTime - toast.Time > kDuration; });
	if (m_Toasts.empty())
	{
		return;
	}

	const UI::Theme& t = ui.GetTheme();
	UI::BoxStyle stack;
	stack.Floating = true;
	stack.Anchor = { 1.0f, 1.0f };
	stack.Pivot = { 1.0f, 1.0f };
	stack.Offset = { -14.0f, -14.0f };
	stack.Dir = UI::Direction::Column;
	stack.Gap = 6.0f;
	stack.CrossAlign = UI::Align::End;
	ui.BeginBox("##toasts", stack);
	for (const Toast& toast : m_Toasts)
	{
		const float age = m_EditorTime - toast.Time;
		const float alpha = std::clamp(std::min(age / 0.15f, (kDuration - age) / 0.6f), 0.0f, 1.0f);   // fade in, then out
		const bool problem = toast.Text.find("fail") != std::string::npos || toast.Text.find("Cannot") != std::string::npos
			|| toast.Text.find("cannot") != std::string::npos;
		UI::BoxStyle box;
		box.Dir = UI::Direction::Row;
		box.Gap = 8.0f;
		box.CrossAlign = UI::Align::Center;
		box.Pad = UI::Padding::XY(12.0f, 8.0f);
		box.Radius = t.WidgetRadius + 2.0f;
		box.Background = UI::Color::Hex(0x11141A, 0.94f * alpha);
		box.BorderColor = (problem ? UI::Color::Hex(0xFF6B6B) : t.Accent).WithAlpha(0.9f * alpha);
		box.BorderWidth = 1.0f;
		box.DropShadow = { UI::Color(0.0f, 0.0f, 0.0f, 0.4f * alpha), { 0.0f, 4.0f }, 12.0f };
		ui.BeginBox({}, box);
		UI::BoxStyle dot;
		dot.Width = UI::Size::Fixed(8.0f);
		dot.Height = UI::Size::Fixed(8.0f);
		dot.Radius = 4.0f;
		dot.Background = (problem ? UI::Color::Hex(0xFF6B6B) : t.Accent).WithAlpha(alpha);
		ui.BeginBox({}, dot);
		ui.EndBox();
		ui.Text(toast.Text, 14.0f, t.Text.WithAlpha(alpha));
		ui.EndBox();
	}
	ui.EndBox();
}

// ------------------------------------------------------------------------------------------------
// Asset inspector: what the selected file is
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawAssetInspector(UI::Context& ui, const std::string& path)
{
	const UI::Theme& t = ui.GetTheme();
	const AssetType type = TypeOf(path);

	if (m_BrowserSelection.size() > 1)
	{
		// Several files: what they are, and the actions that make sense for a group.
		const std::vector<std::string> group = SelectedAssets();
		ui.LabelColored(std::to_string(group.size()) + " items selected", t.Accent);
		std::map<std::string, int> counts;
		uintmax_t bytes = 0;
		for (const std::string& item : group)
		{
			++counts[TypeOf(item).Name];
			std::error_code ec;
			const std::filesystem::path disk = DiskPathOf(item);
			if (!disk.empty() && std::filesystem::is_regular_file(disk, ec)) bytes += std::filesystem::file_size(disk, ec);
		}
		std::string summary;
		for (const auto& [name, count] : counts) summary += (summary.empty() ? "" : ", ") + std::to_string(count) + " " + (name == "File" ? std::string("folder") : name) + (count > 1 ? "s" : "");
		ui.TextWrapped(summary);
		char size[48];
		std::snprintf(size, sizeof(size), "Total size: %.1f KB", double(bytes) / 1024.0);
		ui.LabelDim(size);
		ui.Separator();
		for (size_t i = 0; i < group.size() && i < 12; ++i) ui.LabelDim(FileName(group[i]));
		if (group.size() > 12) ui.LabelDim("... and " + std::to_string(group.size() - 12) + " more");
		ui.Separator();
		if (ui.Button("Place all in the scene", { .Width = UI::Size::Grow(), .Primary = true }))
		{
			std::string data;
			for (const std::string& item : group) data += (data.empty() ? "" : "\n") + item;
			DropAssetInViewport(data);
		}
		ui.LabelDim("Drag them onto a folder to move them, Delete twice to remove them");
		return;
	}

	ui.Text(Stem(path), t.HeadingSize, t.Text);
	ui.Text(type.Name, 13.0f, type.Color);

	// Large preview.
	UI::Rect panel;
	const float size = ui.GetBoxRect("##inspector_content", panel) ? std::clamp(panel.W - 24.0f, 120.0f, 320.0f) : 240.0f;
	if (const uint32 preview = m_Thumbnails ? m_Thumbnails->Get(path) : 0)
	{
		ui.Image(preview, { size, size }, 8.0f);
	}
	else
	{
		UI::BoxStyle placeholder;
		placeholder.Width = UI::Size::Fixed(size);
		placeholder.Height = UI::Size::Fixed(size);
		placeholder.Radius = 8.0f;
		placeholder.Background = type.Color.WithAlpha(0.15f);
		placeholder.CrossAlign = UI::Align::Center;
		placeholder.MainJustify = UI::Justify::Center;
		ui.BeginBox({}, placeholder);
		ui.Text(type.Name, 18.0f, type.Color);
		ui.EndBox();
	}

	// Details, worked out once per file.
	auto it = m_AssetInfo.find(path);
	if (it == m_AssetInfo.end())
	{
		std::vector<std::string> info;
		std::error_code ec;
		const std::filesystem::path disk = DiskPathOf(path);
		if (!disk.empty() && std::filesystem::is_regular_file(disk, ec))
		{
			const auto bytes = std::filesystem::file_size(disk, ec);
			char text[64];
			if (bytes >= 1024 * 1024) std::snprintf(text, sizeof(text), "Size: %.1f MB", double(bytes) / (1024.0 * 1024.0));
			else std::snprintf(text, sizeof(text), "Size: %.1f KB", double(bytes) / 1024.0);
			info.push_back(text);
		}
		const std::string kind = type.Name;
		if (kind == "Texture")
		{
			if (Ref<RHITexture> texture = m_Assets->LoadTexture(path))
				info.push_back("Resolution: " + std::to_string(texture->GetWidth()) + " x " + std::to_string(texture->GetHeight()));
		}
		else if (kind == "Model")
		{
			if (Ref<Model> model = m_Assets->LoadModel(path))
			{
				size_t parts = 0;
				for (const auto& mesh : model->Meshes) parts += mesh.size();
				info.push_back("Nodes: " + std::to_string(model->Nodes.size()));
				info.push_back("Meshes: " + std::to_string(model->Meshes.size()) + " (" + std::to_string(parts) + " parts)");
			}
		}
		else if (kind == "Audio")
		{
			if (auto clip = Application::Get().GetAudio().LoadClip(path))
			{
				char text[64];
				std::snprintf(text, sizeof(text), "Length: %.1f s", clip->GetDuration());
				info.push_back(text);
				info.push_back(std::to_string(clip->SampleRate) + " Hz, " + (clip->Channels == 2 ? "stereo" : "mono"));
			}
		}
		else if (kind == "Prefab" || kind == "Scene")
		{
			std::vector<byte> bytes;
			if (ReadAssetFile(path, bytes))
			{
				try
				{
					const auto data = SceneSerializer::Json::parse(bytes.begin(), bytes.end());
					info.push_back("Entities: " + std::to_string(data.value("entities", SceneSerializer::Json::array()).size()));
				}
				catch (const std::exception&) { info.push_back("Unreadable file"); }
			}
		}
		it = m_AssetInfo.emplace(path, std::move(info)).first;
	}
	ui.Separator();
	ui.LabelDim(path);
	for (const std::string& line : it->second) ui.Label(line);

	ui.Separator();
	ui.BeginRow();
	const std::string kind = type.Name;
	const char* action = kind == "Scene" ? "Open" : (kind == "Texture" || kind == "Material") ? "Apply to selection" : kind == "Audio" ? (IsPreviewing(path) ? "Stop" : "Play") : "Place in scene";
	if (ui.Button(action, { .Width = UI::Size::Grow(), .Primary = true }))
	{
		ActivateAsset(path, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target, {});
	}
	if (kind == "Audio" && ui.Button("Add to scene", { .Width = UI::Size::Grow() }))
	{
		CreateAudioSource(path, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target);
	}
	if (ui.Button("Show file", { .Width = UI::Size::Grow() }))
	{
		const std::filesystem::path disk = DiskPathOf(path);
		if (!disk.empty()) Platform::ShowInFileBrowser(Utf8(disk));
	}
	ui.EndRow();
}

// ------------------------------------------------------------------------------------------------
// Keyboard: arrows move the selection in the focused panel, F2 renames, Enter opens,
// Delete removes (entities at once, files after a second press).
// ------------------------------------------------------------------------------------------------

void EditorLayer::HandleNavigationKeys()
{
	const bool ctrl = Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl);
	if (ctrl || Input::IsMouseButtonPressed(MouseButton::Right)) return;

	if (m_FocusPanel == Panel::Browser)
	{
		auto at = std::find(m_VisibleTiles.begin(), m_VisibleTiles.end(), m_BrowserSelected);
		const int index = at == m_VisibleTiles.end() ? -1 : static_cast<int>(at - m_VisibleTiles.begin());
		int next = index;
		if (Input::IsKeyDown(Key::Right) || Input::IsKeyDown(Key::Down)) next = std::min(index + 1, static_cast<int>(m_VisibleTiles.size()) - 1);
		if (Input::IsKeyDown(Key::Left) || Input::IsKeyDown(Key::Up)) next = std::max(index - 1, 0);
		if (next != index && next >= 0 && next < static_cast<int>(m_VisibleTiles.size()))
		{
			m_BrowserSelected = m_VisibleTiles[static_cast<size_t>(next)];
			m_BrowserSelection = { m_BrowserSelected };
			m_InspectAsset = true;
		}
		if (!m_BrowserSelected.empty() && Input::IsKeyDown(Key::Enter))
		{
			ActivateAsset(m_BrowserSelected, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target, {});
		}
		if (!m_BrowserSelected.empty() && Input::IsKeyDown(Key::F2))
		{
			m_RenamingAsset = m_BrowserSelected;
			m_AssetRenameBuffer = Stem(m_BrowserSelected);
			m_AssetRenameFocusPending = true;
		}
		if (!m_BrowserSelected.empty() && Input::IsKeyDown(Key::Delete))
		{
			const std::vector<std::string> group = SelectedAssets();
			if (m_PendingAssetDelete == m_BrowserSelected)
			{
				for (const std::string& item : group) DeleteAsset(item);
				m_BrowserSelection.clear();
			}
			else
			{
				m_PendingAssetDelete = m_BrowserSelected;
				m_SceneStatus = "Press Delete again to move " + (group.size() > 1 ? std::to_string(group.size()) + " items" : FileName(m_BrowserSelected)) + " to the recycle bin";
			}
		}
		return;
	}

	if (m_FocusPanel == Panel::Hierarchy && !m_VisibleEntities.empty())
	{
		const uint64 current = m_Selected ? m_Selected.GetUUID() : 0;
		auto at = std::find(m_VisibleEntities.begin(), m_VisibleEntities.end(), current);
		const int index = at == m_VisibleEntities.end() ? -1 : static_cast<int>(at - m_VisibleEntities.begin());
		int next = index;
		if (Input::IsKeyDown(Key::Down)) next = std::min(index + 1, static_cast<int>(m_VisibleEntities.size()) - 1);
		if (Input::IsKeyDown(Key::Up)) next = std::max(index - 1, 0);
		if (next != index && next >= 0) m_Selected = m_Scene.FindEntityByUUID(m_VisibleEntities[static_cast<size_t>(next)]);
		if (m_Selected && Input::IsKeyDown(Key::Left)) m_CollapsedEntities.insert(m_Selected.GetUUID());
		if (m_Selected && Input::IsKeyDown(Key::Right)) m_CollapsedEntities.erase(m_Selected.GetUUID());
	}
	if (m_Selected && Input::IsKeyDown(Key::F2)) BeginRename(m_Selected);   // renamed in the hierarchy
}

// ------------------------------------------------------------------------------------------------
// Scene / Game views, play modes, Game window
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawViewTabs(UI::Context& ui)
{
	const bool gameWindow = IsPlaying() && m_PlayMode == PlayMode::GameWindow;
	if (ui.Button("Scene###view_scene", { .Primary = ShowsSceneView(), .Height = 26.0f }))
	{
		m_ViewMode = ViewMode::Scene;
		SetGameFocus(false);   // the editor camera needs the keys
	}
	ui.SetTooltip("Scene view: the editor camera, selection and gizmos (also while playing)");
	if (ui.Button("Game###view_game", { .Primary = !ShowsSceneView(), .Height = 26.0f }) && !gameWindow)
	{
		m_ViewMode = ViewMode::Game;
	}
	ui.SetTooltip(gameWindow ? "The game is in its own window" : "Game view: through the scene's primary camera, as the player sees it");
}

void EditorLayer::DrawPlayMenu(UI::Context& ui)
{
	if (!ui.BeginPopup("##play_menu"))
	{
		return;
	}
	auto item = [&](const char* label, PlayMode mode, const char* hint)
	{
		const std::string text = std::string(m_PlayMode == mode ? "(o)  " : "( )  ") + label;
		if (ui.MenuItem(text, hint, !IsPlaying())) m_PlayMode = mode;
	};
	item("Play in the viewport", PlayMode::InViewport, "Game tab");
	item("Play maximized", PlayMode::Maximized, "panels hidden");
	item("Play in a Game window", PlayMode::GameWindow, "scene view stays");
	ui.MenuSeparator();
	if (ui.MenuItem(std::string(m_FocusOnPlay ? "[x]  " : "[ ]  ") + "Give the game the input on Play")) m_FocusOnPlay = !m_FocusOnPlay;
	if (IsPlaying() && ui.MenuItem(m_GameFocus ? "Release the input (Esc)" : "Give the game the input")) SetGameFocus(!m_GameFocus);
	ui.EndPopup();
}

void EditorLayer::DrawGameWindow(UI::Context& ui)
{
	if (!IsPlaying() || m_PlayMode != PlayMode::GameWindow || !m_ShowGameWindow)
	{
		m_GameRect = {};
		return;
	}

	UI::WindowOptions options;
	options.Position = { m_LeftWidth + 40.0f, 90.0f };
	options.Width = 680.0f;
	if (!ui.BeginWindow("Game", &m_ShowGameWindow, options))
	{
		m_GameRect = {};
		return;
	}

	// The image fills the window: 16:9 until the window is resized, then whatever it is.
	UI::Rect window;
	float width = 640.0f, height = 360.0f;
	if (ui.GetWindowRect("Game", window))
	{
		width = std::max(64.0f, window.W - 2.0f * ui.GetTheme().WindowPadding);
		height = width * 9.0f / 16.0f;
	}
	UI::BoxStyle image;
	image.Width = UI::Size::Fixed(width);
	image.Height = UI::Size::Fixed(height);
	image.Radius = 4.0f;
	image.ClipChildren = true;
	image.Background = UI::Color::Hex(0x05060A);
	image.BorderColor = ui.GetTheme().Accent.WithAlpha(m_GameFocus ? 1.0f : 0.3f);
	image.BorderWidth = 2.0f;
	ui.BeginBox("##game_image", image);
	if (m_GameTexture) ui.Image(m_GameTexture->GetBindlessIndex(), { width, height }, 0.0f, true);
	DrawGameGUI(ui, { 0.0f, 0.0f, width, height });
	ui.EndBox();
	ui.GetBoxRect("##game_image", m_GameRect);
	ui.LabelDim(m_GameFocus ? "The game has the input  -  Esc gives it back to the editor" : "Click in the image to give the game the keyboard and mouse");
	ui.EndWindow();

	if (Input::IsMouseButtonDown(MouseButton::Left) && m_GameRect.Contains(ui.GetMousePosition()))
	{
		SetGameFocus(true);
	}
}

// ------------------------------------------------------------------------------------------------
// Undo history: every step by name, click to jump there
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawHistoryMenu(UI::Context& ui)
{
	if (!ui.BeginPopup("##history_menu"))
	{
		return;
	}
	// Redo steps (future) on top, dimmed, then the current state, then the undo steps (past).
	const size_t redoCount = m_History.GetRedoCount();
	const size_t undoCount = m_History.GetUndoCount();
	int jump = 0;   // > 0: redo that many, < 0: undo that many
	for (size_t i = redoCount; i-- > 0;)
	{
		const std::string name = i < m_RedoNames.size() ? m_RedoNames[i] : std::string("Step");
		if (ui.MenuItem("    " + name + "###redo" + std::to_string(i), "redo")) jump = static_cast<int>(i) + 1;
	}
	ui.MenuItem("Current state###current", {}, false);
	for (size_t i = 0; i < undoCount && i < 30; ++i)
	{
		const size_t index = m_HistoryNames.size() >= i + 1 ? m_HistoryNames.size() - 1 - i : SIZE_MAX;
		const std::string name = index != SIZE_MAX ? m_HistoryNames[index] : std::string("Step");
		if (ui.MenuItem("    " + name + "###undo" + std::to_string(i), i == 0 ? "Ctrl+Z" : "")) jump = -static_cast<int>(i) - 1;
	}
	if (undoCount == 0 && redoCount == 0) ui.MenuItem("Nothing to undo yet", {}, false);
	ui.EndPopup();

	for (; jump > 0; --jump) Redo();
	for (; jump < 0; ++jump) Undo();
}

// ------------------------------------------------------------------------------------------------
// Content browser multi-selection
// ------------------------------------------------------------------------------------------------

bool EditorLayer::IsAssetSelected(const std::string& path) const
{
	return path == m_BrowserSelected || std::find(m_BrowserSelection.begin(), m_BrowserSelection.end(), path) != m_BrowserSelection.end();
}

std::vector<std::string> EditorLayer::SelectedAssets() const
{
	std::vector<std::string> group;
	if (!m_BrowserSelected.empty()) group.push_back(m_BrowserSelected);
	for (const std::string& item : m_BrowserSelection) if (item != m_BrowserSelected) group.push_back(item);
	return group;
}

void EditorLayer::ClickSelectAsset(const std::string& path, bool ctrl, bool shift)
{
	if (ctrl)
	{
		auto it = std::find(m_BrowserSelection.begin(), m_BrowserSelection.end(), path);
		if (it != m_BrowserSelection.end() || path == m_BrowserSelected)
		{
			if (it != m_BrowserSelection.end()) m_BrowserSelection.erase(it);
			if (m_BrowserSelected == path) m_BrowserSelected = m_BrowserSelection.empty() ? std::string() : m_BrowserSelection.back();
		}
		else
		{
			if (!m_BrowserSelected.empty() && std::find(m_BrowserSelection.begin(), m_BrowserSelection.end(), m_BrowserSelected) == m_BrowserSelection.end())
				m_BrowserSelection.push_back(m_BrowserSelected);
			m_BrowserSelection.push_back(path);
			m_BrowserSelected = path;
		}
		return;
	}
	if (shift && !m_BrowserSelected.empty())
	{
		// A range in the order the tiles are shown.
		auto a = std::find(m_VisibleTiles.begin(), m_VisibleTiles.end(), m_BrowserSelected);
		auto b = std::find(m_VisibleTiles.begin(), m_VisibleTiles.end(), path);
		if (a != m_VisibleTiles.end() && b != m_VisibleTiles.end())
		{
			if (a > b) std::swap(a, b);
			m_BrowserSelection.assign(a, b + 1);
			m_BrowserSelected = path;
			return;
		}
	}
	m_BrowserSelection = { path };
	m_BrowserSelected = path;
}

std::string EditorLayer::DragData(const std::string& path) const
{
	// Dragging a selected tile drags the whole selection; any other tile drags itself.
	if (!IsAssetSelected(path) || m_BrowserSelection.size() < 2) return path;
	std::string data = path;
	for (const std::string& item : SelectedAssets()) if (item != path) data += "\n" + item;
	return data;
}

// ------------------------------------------------------------------------------------------------
// The game's own interface: scripts' OnGUI over the game view
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawGameGUI(UI::Context& ui, const UI::Rect& area)
{
	if (area.W <= 0.0f || area.H <= 0.0f) return;
	UI::BoxStyle layer;
	layer.Floating = true;   // over the image, not pushing anything
	layer.Width = UI::Size::Fixed(area.W);
	layer.Height = UI::Size::Fixed(area.H);
	layer.Dir = UI::Direction::Column;
	layer.Pad = UI::Padding::All(16.0f);
	if (area.Y > 0.0f) layer.Pad.Top = 60.0f;   // in the viewport: below its Scene / Game tabs
	layer.Gap = 6.0f;
	layer.ClipChildren = true;
	ui.BeginBox("##game_gui", layer);
	m_Scripts.DrawGUI(m_Scene, ui);
	ui.EndBox();
}
