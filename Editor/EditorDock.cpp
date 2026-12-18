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

#include "EditorStyle.h"
#include "ThumbnailCache.h"

using namespace TNgine;
using namespace TNgine::EditorStyle;

namespace
{
	constexpr float kTileWidth = 104.0f;
	constexpr float kThumbnailSize = 104.0f;

	struct AssetType
	{
		const char* Name;
		UI::Color Color;
	};

	AssetType TypeOf(const std::string& path)
	{
		const Kind kind = KindOfAsset(path);
		return { kind.Name, kind.Color };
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
		panel.ClipChildren = true;
		return panel;
	}

	// Scrolling content area of a fixed height (the rest of its panel).
	void BeginPanelContent(UI::Context& ui, std::string_view id, float height)
	{
		const UI::Theme& t = ui.GetTheme();
		UI::BoxStyle content;
		content.Dir = UI::Direction::Column;
		content.Width = UI::Size::Grow();
		content.Height = UI::Size::Fixed(std::max(height, 0.0f));
		content.Pad = UI::Padding::XY(8.0f, 6.0f);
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
	const float splitter = 4.0f;

	m_BottomHeight = std::clamp(m_BottomHeight, 120.0f, std::max(120.0f, display.Y - kTopHeight - kStatusHeight - 200.0f));
	m_LeftWidth = std::clamp(m_LeftWidth, 180.0f, std::max(180.0f, display.X * 0.4f));
	m_RightWidth = std::clamp(m_RightWidth, 240.0f, std::max(240.0f, display.X * 0.45f));

	const float middleHeight = m_ViewportMaximized
		? display.Y - kTopHeight - kStatusHeight
		: display.Y - kTopHeight - kStatusHeight - splitter - m_BottomHeight;
	const float sides = m_ViewportMaximized ? 0.0f : m_LeftWidth + m_RightWidth + 2.0f * splitter;
	const float viewportWidth = std::max(100.0f, display.X - sides);
	const float panelContent = middleHeight - kTabsHeight;

	DrawToolbar(ui, display.X);
	UI::DragPayload viewportDrop;

	// ---- Middle: hierarchy | viewport | inspector ----
	UI::BoxStyle middle;
	middle.Dir = UI::Direction::Row;
	middle.Width = UI::Size::Fixed(display.X);
	middle.Height = UI::Size::Fixed(std::max(middleHeight, 50.0f));
	middle.Background = t.Backdrop;
	ui.BeginBox("##middle", middle);

	if (!m_ViewportMaximized)
	{
		UI::BoxStyle left = PanelStyle(t);
		left.Width = UI::Size::Fixed(m_LeftWidth);
		left.Height = UI::Size::Fixed(middleHeight);
		ui.BeginBox("##hierarchy", left);
		DockTabs(ui, "left_tabs", DockArea::Left, { { "Hierarchy", UI::Icon::Menu } }, 0);
		const bool other = !m_AreaPanel[static_cast<size_t>(DockArea::Left)].empty();
		BeginPanelContent(ui, other ? "##left_docked" : "##hierarchy_content", panelContent);
		if (!DrawAreaPanel(ui, DockArea::Left)) DrawSceneContents(ui, true);
		ui.EndBox();
		ui.EndBox();
		if (!other) HandleHierarchyBackground(ui, "##hierarchy_content");
		ui.Splitter("##split_left", true, m_LeftWidth, 180.0f, 600.0f);
	}

	// The view, under its tabs: the scene as edited, or the game through its camera.
	UI::BoxStyle center;
	center.Dir = UI::Direction::Column;
	center.Width = UI::Size::Fixed(viewportWidth);
	center.Height = UI::Size::Fixed(middleHeight);
	ui.BeginBox("##center", center);
	DrawViewTabs(ui);

	// The viewport: the scene rendered into a texture of exactly this size (OnRender).
	UI::BoxStyle view;
	view.Width = UI::Size::Fixed(viewportWidth);
	view.Height = UI::Size::Fixed(std::max(middleHeight - kTabsHeight, 20.0f));
	view.ClipChildren = true;
	view.MouseHole = true;   // the scene gets the mouse (camera, selection, gizmos)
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
	DrawViewModeLegend(ui);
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
	const bool assetDropped = ui.AcceptDrop("##viewport", "asset", &viewportDrop);
	ui.EndBox();   // center

	if (assetDropped) DropAssetInViewport(viewportDrop.Data);

	if (!m_ViewportMaximized)
	{
		ui.Splitter("##split_right", true, m_RightWidth, 240.0f, 700.0f, true);
		UI::BoxStyle right = PanelStyle(t);
		right.Width = UI::Size::Fixed(m_RightWidth);
		right.Height = UI::Size::Fixed(middleHeight);
		ui.BeginBox("##inspector", right);
		const uint64 chosen = m_Selected ? static_cast<uint64>(m_Selected.GetUUID()) : 0;
		if (chosen != m_RightTabEntity || m_InspectAsset) m_RightTab = 0;   // something to look at
		m_RightTabEntity = chosen;
		if (const int tab = DockTabs(ui, "right_tabs", DockArea::Right, { { "Inspector", UI::Icon::Filter }, { "World", UI::Icon::Globe } }, m_RightTab); tab >= 0)
		{
			m_RightTab = tab;
			if (tab == 1) m_InspectAsset = false;
		}
		const bool docked = !m_AreaPanel[static_cast<size_t>(DockArea::Right)].empty();
		BeginPanelContent(ui, docked ? "##right_docked" : m_RightTab == 1 ? "##world_content" : "##inspector_content", panelContent);
		if (docked && DrawAreaPanel(ui, DockArea::Right)) {}
		else if (m_RightTab == 1) DrawEnvironment(ui);
		else if (m_InspectAsset && !m_BrowserSelected.empty()) DrawAssetInspector(ui, m_BrowserSelected);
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
		splitRow.Background = t.Backdrop;
		ui.BeginBox({}, splitRow);
		ui.Splitter("##split_bottom", false, m_BottomHeight, 120.0f, 600.0f, true);
		ui.EndBox();

		UI::BoxStyle bottomRow;
		bottomRow.Width = UI::Size::Fixed(display.X);
		bottomRow.Height = UI::Size::Fixed(m_BottomHeight);
		ui.BeginBox("##bottom", bottomRow);
		if (m_BottomTab != m_SeenBottomTab) m_AreaPanel[static_cast<size_t>(DockArea::Bottom)].clear();   // asked for by a menu
		m_SeenBottomTab = m_BottomTab;
		if (!m_AreaPanel[static_cast<size_t>(DockArea::Bottom)].empty() && FindPanel(m_AreaPanel[static_cast<size_t>(DockArea::Bottom)]))
		{
			UI::BoxStyle panel = PanelStyle(t);
			panel.Width = UI::Size::Grow();
			panel.Height = UI::Size::Fixed(m_BottomHeight);
			ui.BeginBox("##bottom_docked_panel", panel);
			DrawBottomTabs(ui);
			BeginPanelContent(ui, "##bottom_docked", m_BottomHeight - kTabsHeight);
			if (!DrawAreaPanel(ui, DockArea::Bottom)) ui.LabelDim("(closed)");
			ui.EndBox();
			ui.EndBox();
		}
		else if (m_BottomTab == 0) DrawContentBrowser(ui, m_BottomHeight);
		else DrawConsole(ui, m_BottomHeight);
		ui.EndBox();
	}
	DrawStatusBar(ui, display.X);
	DrawSceneDialog(ui);
}

void EditorLayer::InvalidateThumbnail(const std::string& path)
{
	if (m_Thumbnails) m_Thumbnails->Invalidate(path);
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
	add(ListAssetFiles("Audio://", [](std::string_view p) { return AssetExtension(p) == ".wav" || AssetExtension(p) == ".ogg"; }));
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

	DrawBottomTabs(ui);

	// ---- Header: new folder, where we are, search, what to show ----
	UI::BoxStyle header;
	header.Dir = UI::Direction::Row;
	header.Width = UI::Size::Grow();
	header.Height = UI::Size::Fixed(34.0f);
	header.Pad = UI::Padding::XY(8.0f, 0.0f);
	header.Gap = 4.0f;
	header.CrossAlign = UI::Align::Center;
	ui.BeginBox({}, header);
	if (ui.Button("Add###browser_add", { .Height = 24.0f, .Icon = UI::Icon::Plus, .TrailIcon = UI::Icon::ChevronDown, .IconColor = UI::Color::Hex(0x5FBF3F) })) ui.OpenPopup("##browser_add_menu");
	if (ui.BeginPopup("##browser_add_menu"))
	{
		if (ui.MenuItem("New folder", {}, !m_BrowserFolder.empty(), UI::Icon::Folder)) CreateFolder();
		if (ui.MenuItem("New scene...", {}, !IsPlaying(), UI::Icon::Film)) OpenSceneDialog(SceneDialog::New);
		if (ui.MenuItem("Prefab of the selection", {}, static_cast<bool>(m_Selected), UI::Icon::Cube)) SaveEntityAsPrefabIn(m_Selected, m_BrowserFolder);
		ui.EndPopup();
	}
	if (ToolButton(ui, "browser_refresh", UI::Icon::Refresh, "Look at the disk again")) { m_BrowserValid = false; }
	BarSeparator(ui);
	DrawBreadcrumbs(ui);
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	static const char* kFilters[] = { "Everything", "Scenes", "Prefabs", "Models", "Textures", "Materials", "Audio" };
	static const char* kFilterFiles[] = { "", "a.tscene", "a.tprefab", "a.gltf", "a.png", "a.tmat", "a.wav" };
	if (ui.Button(std::string(m_BrowserFilter == 0 ? "Filter" : kFilters[m_BrowserFilter]) + "###browser_filter", { .Primary = m_BrowserFilter != 0, .Height = 24.0f, .Icon = UI::Icon::Filter, .TrailIcon = UI::Icon::ChevronDown })) ui.OpenPopup("##filter_menu");
	ui.SetTooltip("Only one kind of file. At the top: wherever it is");
	if (ui.BeginPopup("##filter_menu"))
	{
		for (int i = 0; i < 7; ++i)
		{
			if (ui.MenuItem(kFilters[i], {}, true, m_BrowserFilter == i ? UI::Icon::Check : i == 0 ? UI::Icon::None : KindOfAsset(kFilterFiles[i]).Icon)) m_BrowserFilter = i;
		}
		ui.EndPopup();
	}
	ui.InputText("###browser_search", m_BrowserSearch, { .Placeholder = "Search the content", .Width = UI::Size::Fixed(220.0f) });
	ui.EndBox();
	ui.Separator();

	UI::BoxStyle both;
	both.Dir = UI::Direction::Row;
	both.Width = UI::Size::Grow();
	both.Height = UI::Size::Fixed(height - kTabsHeight - 35.0f);
	ui.BeginBox({}, both);
	DrawFolderTree(ui, both.Height.Value);
	ui.Splitter("##split_folders", true, m_FolderTreeWidth, 110.0f, 420.0f);
	m_VisibleTiles.clear();

	// ---- Tiles ----
	UI::BoxStyle files_box;
	files_box.Dir = UI::Direction::Column;
	files_box.Width = UI::Size::Grow();
	files_box.Height = UI::Size::Fixed(both.Height.Value);
	files_box.Background = UI::Color::Lerp(t.Backdrop, t.WindowBg, 0.45f);
	ui.BeginBox({}, files_box);
	BeginPanelContent(ui, "##browser_content", both.Height.Value - 22.0f);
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
	const float width = ui.GetBoxRect("##browser_content", area) ? area.W - 16.0f : 800.0f;
	const float gap = 7.0f;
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

	ui.EndBox();   // content

	// How many, and what can be done.
	UI::BoxStyle foot;
	foot.Dir = UI::Direction::Row;
	foot.Width = UI::Size::Grow();
	foot.Height = UI::Size::Fixed(22.0f);
	foot.Pad = UI::Padding::XY(9.0f, 0.0f);
	foot.CrossAlign = UI::Align::Center;
	ui.BeginBox({}, foot);
	ui.Text(std::to_string(count) + (count == 1 ? " item" : " items") + (m_BrowserSelection.size() > 1 ? "  (" + std::to_string(m_BrowserSelection.size()) + " selected)" : std::string()), 12.0f, t.TextDim);
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	if (ui.IsDragging("entity")) ui.Text("Drop here to save it as a prefab (in this folder)", 12.0f, t.AccentHover);
	else if (ui.IsDragging("asset")) ui.Text("Drop on a folder to move the file there", 12.0f, t.AccentHover);
	ui.EndBox();
	ui.EndBox();   // files
	ui.EndBox();   // tree and files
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

void EditorLayer::DrawFolderTree(UI::Context& ui, float height)
{
	const UI::Theme& t = ui.GetTheme();
	if (!m_BrowserValid) m_FolderTree.clear();
	auto foldersOf = [&](const std::string& folder) -> const std::vector<std::string>&
	{
		auto [it, added] = m_FolderTree.try_emplace(folder);
		if (added)
		{
			std::vector<std::string> unused;
			ListAssetFolder(folder, it->second, unused);
		}
		return it->second;
	};

	UI::BoxStyle panel;
	panel.Dir = UI::Direction::Column;
	panel.Width = UI::Size::Fixed(m_FolderTreeWidth);
	panel.Height = UI::Size::Fixed(height);
	panel.Pad = UI::Padding::XY(0.0f, 4.0f);
	panel.ScrollY = true;
	ui.BeginBox("##folder_tree", panel);
	auto row = [&](auto&& self, const std::string& path, const std::string& label, int depth, bool open, bool hasChildren) -> void
	{
		const std::string id = "##tree_" + path;
		const bool here = m_BrowserFolder == path && m_BrowserSearch.empty();
		const bool drop = !path.empty() && (ui.IsDropHovered(id, "asset") || ui.IsDropHovered(id, "entity"));
		UI::BoxStyle box;
		box.Dir = UI::Direction::Row;
		box.Width = UI::Size::Grow();
		box.Height = UI::Size::Fixed(kRowHeight);
		box.Pad = UI::Padding{ 4.0f + 13.0f * static_cast<float>(depth), 0.0f, 4.0f, 0.0f };
		box.Gap = 4.0f;
		box.CrossAlign = UI::Align::Center;
		box.ClipChildren = true;
		box.Background = drop ? t.Accent.WithAlpha(0.4f) : here ? t.Accent : ui.PeekInteraction(id).Hovered ? t.RowHover : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
		const UI::Interaction in = ui.BeginButtonBox(id, box);
		const bool twice = ui.IsLastItemDoubleClicked();
		bool folded = false;
		if (hasChildren) folded = ui.Button("###fold_" + path, { .Width = UI::Size::Fixed(14.0f), .Height = 18.0f, .Icon = open ? UI::Icon::CaretDown : UI::Icon::CaretRight, .Flat = true, .IconSize = 10.0f });
		else ui.Spacer(UI::Size::Fixed(14.0f), UI::Size::Fixed(1.0f));
		ui.Symbol(UI::Icon::Folder, 14.0f, UI::Color::Hex(0xB98F57));
		ui.Text(label, t.FontSize, here ? t.AccentText : t.Text);
		ui.EndBox();
		if (folded || (twice && hasChildren))
		{
			if (open) m_OpenFolders.erase(path); else m_OpenFolders.insert(path);
		}
		else if (in.Clicked)
		{
			m_BrowserFolder = path;
			m_BrowserSearch.clear();
			m_FocusPanel = Panel::Browser;
		}
		UI::DragPayload dropped;
		if (!path.empty() && ui.AcceptDrop(id, "asset", &dropped))
		{
			for (size_t start = 0; start <= dropped.Data.size();)
			{
				size_t end = dropped.Data.find('\n', start);
				if (end == std::string::npos) end = dropped.Data.size();
				if (const std::string item = dropped.Data.substr(start, end - start); !item.empty() && item != path) MoveAsset(item, path);
				start = end + 1;
			}
			m_BrowserSelection.clear();
		}
		else if (!path.empty() && ui.AcceptDrop(id, "entity", &dropped))
		{
			if (Entity entity = m_Scene.FindEntityByUUID(std::strtoull(dropped.Data.c_str(), nullptr, 10))) SaveEntityAsPrefabIn(entity, path);
		}
		if (!open || path.empty()) return;
		const std::vector<std::string> children = foldersOf(path);   // (a copy: a move empties the cache)
		for (const std::string& child : children) self(self, child, FileName(child), depth + 1, m_OpenFolders.count(child) != 0, !foldersOf(child).empty());
	};
	row(row, "", "Content", 0, true, false);
	for (const char* root : { "Scenes://", "Prefabs://", "Models://", "Textures://", "Materials://", "Audio://" })
	{
		const std::string path = root;
		row(row, path, path.substr(0, path.size() - 3), 1, m_OpenFolders.count(path) != 0, !foldersOf(path).empty());
	}
	ui.EndBox();
}

void EditorLayer::DrawBreadcrumbs(UI::Context& ui)
{
	if (ui.Button("Content###crumb_root", { .Height = 22.0f, .Icon = UI::Icon::Folder, .Flat = true, .IconColor = UI::Color::Hex(0xB98F57), .Padding = 6.0f }))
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
			if (ui.Button(crumbs[i].second + "###crumb" + std::to_string(i), { .Height = 22.0f, .Dim = i + 1 != crumbs.size(), .Flat = true, .Padding = 6.0f }))
			{
				m_BrowserFolder = crumbs[i].first;
				m_BrowserSearch.clear();
			}
		}
	}
}

void EditorLayer::DrawFolderTile(UI::Context& ui, const std::string& path, const std::string& label)
{
	const UI::Theme& t = ui.GetTheme();
	const UI::Color folderColor = UI::Color::Hex(0xB98F57);
	const std::string id = "##folder_" + path;
	const bool dropHover = ui.IsDropHovered(id, "asset") || ui.IsDropHovered(id, "entity");

	m_VisibleTiles.push_back(path);
	ui.BeginButtonBox(id, TileStyle(ui, id, IsAssetSelected(path), dropHover));

	UI::BoxStyle icon;
	icon.Width = UI::Size::Fixed(kThumbnailSize);
	icon.Height = UI::Size::Fixed(kThumbnailSize - 10.0f);
	icon.CrossAlign = UI::Align::Center;
	icon.MainJustify = UI::Justify::Center;
	ui.BeginBox({}, icon);
	ui.Symbol(UI::Icon::Folder, 78.0f, folderColor);
	ui.EndBox();
	UI::BoxStyle caption;
	caption.Dir = UI::Direction::Column;
	caption.Width = UI::Size::Grow();
	caption.Height = UI::Size::Fixed(24.0f);
	caption.CrossAlign = UI::Align::Center;
	caption.ClipChildren = true;
	ui.BeginBox({}, caption);

	if (m_RenamingAsset == path)
	{
		if (m_AssetRenameFocusPending)
		{
			ui.SetKeyboardFocus("###asset_rename");
			m_AssetRenameFocusPending = false;
		}
		ui.InputText("###asset_rename", m_AssetRenameBuffer, { .Width = UI::Size::Fixed(kThumbnailSize - 10.0f), .MaxLength = 64 });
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
	ui.EndBox();   // caption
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

	// Preview, or its icon while there is none; then a band in its kind's colour.
	const Kind kind = KindOfAsset(path);
	const uint32 preview = m_Thumbnails ? m_Thumbnails->Get(path) : 0;
	if (preview != 0)
	{
		ui.Image(preview, { kThumbnailSize, kThumbnailSize }, 3.0f);
	}
	else
	{
		UI::BoxStyle placeholder;
		placeholder.Width = UI::Size::Fixed(kThumbnailSize);
		placeholder.Height = UI::Size::Fixed(kThumbnailSize);
		placeholder.Background = t.Field;
		placeholder.Radius = 3.0f;
		placeholder.CrossAlign = UI::Align::Center;
		placeholder.MainJustify = UI::Justify::Center;
		ui.BeginBox({}, placeholder);
		ui.Symbol(kind.Icon, 44.0f, kind.Color.WithAlpha(0.9f));
		ui.EndBox();
	}
	UI::BoxStyle band;
	band.Width = UI::Size::Grow();
	band.Height = UI::Size::Fixed(2.0f);
	band.Background = kind.Color;
	ui.BeginBox({}, band);
	ui.EndBox();
	UI::BoxStyle caption;
	caption.Dir = UI::Direction::Column;
	caption.Width = UI::Size::Grow();
	caption.Pad = UI::Padding{ 6.0f, 4.0f, 4.0f, 4.0f };
	caption.Gap = 5.0f;
	caption.ClipChildren = true;
	ui.BeginBox({}, caption);

	if (m_RenamingAsset == path)
	{
		if (m_AssetRenameFocusPending)
		{
			ui.SetKeyboardFocus("###asset_rename");
			m_AssetRenameFocusPending = false;
		}
		ui.InputText("###asset_rename", m_AssetRenameBuffer, { .Width = UI::Size::Fixed(kThumbnailSize - 10.0f), .MaxLength = 64 });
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
	ui.Text(type.Name, 11.0f, t.TextDim);
	ui.EndBox();   // caption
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

	const bool folder = id.starts_with("##folder_");   // no card behind a folder
	UI::Color background = UI::Color::Lerp(folder ? t.Widget.WithAlpha(0.0f) : t.Header, folder ? t.Widget.WithAlpha(0.6f) : t.Widget, hover);
	background = UI::Color::Lerp(background, t.Accent, select);
	if (dropHover) background = UI::Color::Lerp(background, t.Accent, 0.6f);

	UI::BoxStyle tile;
	tile.Dir = UI::Direction::Column;
	tile.Width = UI::Size::Fixed(kTileWidth);
	tile.Radius = 4.0f;
	tile.ClipChildren = true;
	tile.CrossAlign = UI::Align::Start;
	tile.Background = background;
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
	const size_t errors = log.GetCount(Core::LogLevel::Error);

	const int tab = DockTabs(ui, "bottom_tabs", DockArea::Bottom, { { "Content browser", UI::Icon::Folder }, { "Console", UI::Icon::Terminal, errors > 0 ? std::to_string(errors) : std::string() } }, m_BottomTab);
	if (tab >= 0) m_BottomTab = m_SeenBottomTab = tab;
}

void EditorLayer::DrawConsole(UI::Context& ui, float height)
{
	const UI::Theme& t = ui.GetTheme();
	Core::LogHistory& log = Core::LogHistory::Instance();

	UI::BoxStyle panel = PanelStyle(t);
	panel.Width = UI::Size::Grow();
	panel.Height = UI::Size::Fixed(height);
	ui.BeginBox("##console", panel);

	DrawBottomTabs(ui);
	UI::BoxStyle header;
	header.Dir = UI::Direction::Row;
	header.Width = UI::Size::Grow();
	header.Height = UI::Size::Fixed(34.0f);
	header.Pad = UI::Padding::XY(8.0f, 0.0f);
	header.Gap = 4.0f;
	header.CrossAlign = UI::Align::Center;
	ui.BeginBox({}, header);
	if (ui.Button("Clear", { .Height = 24.0f, .Icon = UI::Icon::Trash })) log.Clear();
	BarSeparator(ui);
	static const char* kLevels[] = { "Info", "Warnings", "Errors" };
	static const Core::LogLevel kLevelValues[] = { Core::LogLevel::Info, Core::LogLevel::Warning, Core::LogLevel::Error };
	const UI::Color kLevelColors[] = { t.Text, UI::Color::Hex(0xF2B83B), UI::Color::Hex(0xE0503F) };
	for (int i = 0; i < 3; ++i)
	{
		const std::string label = std::string(kLevels[i]) + "  " + std::to_string(log.GetCount(kLevelValues[i])) + "###level" + std::to_string(i);
		if (ui.Button(label, { .Height = 24.0f, .Dim = !m_ConsoleShow[i], .Icon = UI::Icon::Dot, .Flat = !m_ConsoleShow[i], .IconColor = kLevelColors[i] })) m_ConsoleShow[i] = !m_ConsoleShow[i];
		ui.SetTooltip("Show or hide them");
	}
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	ui.InputText("###console_search", m_ConsoleSearch, { .Placeholder = "Search the log", .Width = UI::Size::Fixed(220.0f) });
	ui.EndBox();
	ui.Separator();

	// Newest first, so the latest message is always in view.
	UI::BoxStyle lines;
	lines.Dir = UI::Direction::Column;
	lines.Width = UI::Size::Grow();
	lines.Background = UI::Color::Lerp(t.Backdrop, t.WindowBg, 0.45f);
	ui.BeginBox({}, lines);
	BeginPanelContent(ui, "##console_content", height - kTabsHeight - 35.0f);
	log.Snapshot(m_ConsoleLines);
	const std::string filter = Lower(m_ConsoleSearch);
	int shown = 0;
	for (auto it = m_ConsoleLines.rbegin(); it != m_ConsoleLines.rend() && shown < 300; ++it)
	{
		const int level = it->Level == Core::LogLevel::Error ? 2 : it->Level == Core::LogLevel::Warning ? 1 : 0;
		if (!m_ConsoleShow[level]) continue;
		if (!filter.empty() && Lower(it->Message).find(filter) == std::string::npos) continue;

		const UI::Color color = level == 2 ? UI::Color::Hex(0xFF6B5E) : level == 1 ? UI::Color::Hex(0xF2B83B) : t.Text;
		ui.BeginRow(10.0f, UI::Align::Start);
		ui.Text(it->Time, 12.0f, t.TextDim);
		UI::BoxStyle line;   // (its colour says how bad it is)
		line.Width = UI::Size::Grow();
		ui.BeginBox({}, line);
		if (level == 0) ui.TextWrapped(it->Message);
		else ui.Text(it->Message, t.FontSize, color);
		ui.EndBox();
		ui.EndRow();
		++shown;
	}
	if (shown == 0) ui.LabelDim("No messages");
	ui.EndBox();
	ui.EndBox();   // lines
	ui.EndBox();
}

// ------------------------------------------------------------------------------------------------
// Viewport overlay: snapping, grid, camera speed
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawViewportOverlay(UI::Context& ui)
{
	const UI::Theme& t = ui.GetTheme();
	auto group = [&](const char* id, float anchor, float offset)
	{
		UI::BoxStyle bar;
		bar.Floating = true;
		bar.Anchor = { anchor, 0.0f };
		bar.Pivot = { anchor, 0.0f };
		bar.Offset = { offset, 8.0f };
		bar.Dir = UI::Direction::Row;
		bar.Gap = 1.0f;
		bar.Pad = UI::Padding::XY(3.0f, 2.0f);
		bar.Radius = 5.0f;
		bar.CrossAlign = UI::Align::Center;
		bar.Background = t.Backdrop.WithAlpha(0.97f);
		ui.BeginBox(id, bar);
	};
	if (!ShowsSceneView())
	{
		group("##viewport_note", 0.0f, 8.0f);
		ui.Text(IsPlaying() ? (m_GameFocus ? "  The game has the input  -  Esc  " : "  Click to play  ") : "  Through the scene's camera  ", 12.0f, t.TextDim);
		ui.EndBox();
		return;
	}

	// ---- Left: how the scene is seen ----
	group("##viewport_view", 0.0f, 8.0f);
	const bool top = m_EditorCamera.Orthographic && m_EditorCamera.Pitch > 1.5f;
	if (ui.Button(std::string(top ? "Top" : m_EditorCamera.Orthographic ? "Orthographic" : "Perspective") + "###projection", { .Height = 24.0f, .Icon = UI::Icon::Camera, .TrailIcon = UI::Icon::ChevronDown, .Flat = true, .Padding = 8.0f })) ui.OpenPopup("##view_menu");
	ui.SetTooltip("Where the scene is seen from");
	if (ui.BeginPopup("##view_menu"))
	{
		if (ui.MenuItem("Perspective", {}, true, m_EditorCamera.Orthographic ? UI::Icon::None : UI::Icon::Check)) m_EditorCamera.Orthographic = false;
		if (ui.MenuItem("Orthographic", {}, true, m_EditorCamera.Orthographic ? UI::Icon::Check : UI::Icon::None)) m_EditorCamera.Orthographic = true;
		ui.MenuSeparator();
		if (ui.MenuItem("Top", "straight down")) { m_EditorCamera.SetView(m_EditorCamera.Yaw, 1.5707f); m_EditorCamera.Orthographic = true; }
		if (ui.MenuItem("Front", "along -Z")) { m_EditorCamera.SetView(0.0f, 0.0f); m_EditorCamera.Orthographic = true; }
		if (ui.MenuItem("Right", "along -X")) { m_EditorCamera.SetView(1.5707963f, 0.0f); m_EditorCamera.Orthographic = true; }
		ui.EndPopup();
	}
	{
		// What the view shows: lit, or what the renderer works from, or what it costs.
		const bool lit = m_SceneViewMode == SceneViewMode::Lit;
		if (ui.Button(std::string(ToString(m_SceneViewMode)) + "###view_mode", { .Height = 24.0f, .Icon = UI::Icon::Sun, .TrailIcon = UI::Icon::ChevronDown, .Flat = true,
			.IconColor = lit ? UI::Color(0.0f, 0.0f, 0.0f, 0.0f) : t.Accent, .Padding = 8.0f })) ui.OpenPopup("##view_mode_menu");
		ui.SetTooltip("View mode (Alt+2 wireframe, 3 unlit, 4 lit, 5 lighting only, 6 light complexity, 7 overdraw)");
		if (ui.BeginPopup("##view_mode_menu"))
		{
			auto item = [&](SceneViewMode mode, std::string_view keys)
			{
				if (ui.MenuItem(ToString(mode), keys, true, m_SceneViewMode == mode ? UI::Icon::Check : UI::Icon::None)) m_SceneViewMode = mode;
			};
			item(SceneViewMode::Lit, "Alt+4");
			item(SceneViewMode::Unlit, "Alt+3");
			item(SceneViewMode::Wireframe, "Alt+2");
			item(SceneViewMode::LightingOnly, "Alt+5");
			ui.MenuSeparator();
			ui.LabelDim("  What it is made of");
			item(SceneViewMode::BaseColor, {});
			item(SceneViewMode::Normals, {});
			item(SceneViewMode::Roughness, {});
			item(SceneViewMode::Metallic, {});
			item(SceneViewMode::AmbientOcclusion, {});
			ui.MenuSeparator();
			ui.LabelDim("  What it costs");
			item(SceneViewMode::LightComplexity, "Alt+6");
			item(SceneViewMode::Overdraw, "Alt+7");
			item(SceneViewMode::ShadowCascades, {});
			ui.EndPopup();
		}
	}
	if (ui.Button("Show###view_show", { .Height = 24.0f, .Icon = UI::Icon::Eye, .TrailIcon = UI::Icon::ChevronDown, .Flat = true, .Padding = 8.0f })) ui.OpenPopup("##show_menu");
	ui.SetTooltip("What is drawn over the scene");
	if (ui.BeginPopup("##show_menu"))
	{
		if (ui.MenuItem("Ground grid", {}, true, m_ShowGrid ? UI::Icon::Check : UI::Icon::None)) m_ShowGrid = !m_ShowGrid;
		if (ui.MenuItem("Every collider", {}, true, m_ShowColliders ? UI::Icon::Check : UI::Icon::None)) m_ShowColliders = !m_ShowColliders;
		if (ui.MenuItem("Frame rate", {}, true, m_ShowFps ? UI::Icon::Check : UI::Icon::None)) m_ShowFps = !m_ShowFps;
		ui.EndPopup();
	}
	ui.EndBox();

	// ---- Right: the tools ----
	group("##viewport_tools", 1.0f, -8.0f);
	auto tool = [&](const char* id, UI::Icon icon, GizmoMode mode, const char* tip) { if (ToolButton(ui, id, icon, tip, m_Gizmo.Mode == mode)) m_Gizmo.Mode = mode; };
	tool("gizmo_move", UI::Icon::Move, GizmoMode::Translate, "Move the selection along an axis (W)");
	tool("gizmo_rotate", UI::Icon::Rotate, GizmoMode::Rotate, "Rotate the selection around an axis (E)");
	tool("gizmo_scale", UI::Icon::Scale, GizmoMode::Scale, "Scale the selection along an axis (R)");
	BarSeparator(ui, 14.0f);
	if (ToolButton(ui, "space", m_Gizmo.LocalSpace ? UI::Icon::Axes : UI::Icon::Globe, m_Gizmo.LocalSpace ? "Along the object's own axes (X: the world's)" : "Along the world's axes (X: the object's own)")) m_Gizmo.LocalSpace = !m_Gizmo.LocalSpace;
	if (ToolButton(ui, "pivot", m_PivotCenter ? UI::Icon::Sphere : UI::Icon::Dot, m_PivotCenter ? "Several selected: the tool sits at their centre (Z: on the active object)" : "The tool sits on the active object (Z: at the centre of the selection)")) m_PivotCenter = !m_PivotCenter;
	BarSeparator(ui, 14.0f);
	{
		char tip[128], step[24];
		std::snprintf(tip, sizeof(tip), "Snap moves to %.2f m and rotations to %.0f degrees (Ctrl inverts it; steps in Settings)", m_SnapMove, m_SnapRotate);
		if (ToolButton(ui, "snap", UI::Icon::Magnet, tip, m_SnapAlways)) m_SnapAlways = !m_SnapAlways;
		std::snprintf(step, sizeof(step), "%g m", static_cast<double>(m_SnapMove));
		ui.Text(step, 12.0f, m_SnapAlways ? t.Text : t.TextDim);
	}
	BarSeparator(ui, 14.0f);
	if (ToolButton(ui, "focus", UI::Icon::Target, "Frame the selection (F)")) FocusSelected();
	if (ToolButton(ui, "maximize", UI::Icon::Maximize, m_ViewportMaximized ? "Show the panels again" : "Hide the panels: the view fills the window", m_ViewportMaximized)) m_ViewportMaximized = !m_ViewportMaximized;
	{
		char speed[32];
		std::snprintf(speed, sizeof(speed), "%g m/s ", static_cast<double>(std::round(m_EditorCamera.FlySpeed * 10.0f) / 10.0f));
		ui.Symbol(UI::Icon::Camera, 13.0f, t.TextDim);
		ui.Text(speed, 12.0f, t.TextDim);
	}
	ui.EndBox();
}

void EditorLayer::DrawViewModeLegend(UI::Context& ui)
{
	const bool lights = m_SceneViewMode == SceneViewMode::LightComplexity, layers = m_SceneViewMode == SceneViewMode::Overdraw;
	const bool cascades = m_SceneViewMode == SceneViewMode::ShadowCascades;
	if (!ShowsSceneView() || (!lights && !layers && !cascades)) return;
	const UI::Theme& t = ui.GetTheme();
	UI::BoxStyle bar;
	bar.Floating = true;
	bar.Anchor = { 0.5f, 1.0f };
	bar.Pivot = { 0.5f, 1.0f };
	bar.Offset = { 0.0f, -14.0f };
	bar.Dir = UI::Direction::Column;
	bar.Gap = 4.0f;
	bar.Pad = UI::Padding::XY(10.0f, 8.0f);
	bar.Radius = 6.0f;
	bar.Background = t.Backdrop.WithAlpha(0.92f);
	ui.BeginBox("##view_legend", bar);
	if (cascades)
	{
		ui.BeginRow(10.0f);
		const UI::Color tints[] = { UI::Color(1.0f, 0.25f, 0.25f, 1.0f), UI::Color(0.3f, 1.0f, 0.3f, 1.0f), UI::Color(0.35f, 0.5f, 1.0f, 1.0f), UI::Color(1.0f, 0.9f, 0.2f, 1.0f), UI::Color(0.5f, 0.5f, 0.5f, 1.0f) };
		const char* names[] = { "1 (nearest)", "2", "3", "4", "no shadow" };
		for (int i = 0; i < 5; ++i)
		{
			UI::BoxStyle swatch;
			swatch.Width = swatch.Height = UI::Size::Fixed(12.0f);
			swatch.Radius = 2.0f;
			swatch.Background = tints[i];
			ui.BeginBox({}, swatch);
			ui.EndBox();
			ui.Text(names[i], 12.0f, t.Text);
		}
		ui.EndRow();
		ui.EndBox();
		return;
	}
	// The ramp of mesh.glsl's Heat(), in 24 steps.
	auto heat = [](float x)
	{
		const glm::vec3 ramp[7] = { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.1f, 0.6f }, { 0.0f, 0.6f, 0.8f }, { 0.1f, 0.8f, 0.1f }, { 0.95f, 0.85f, 0.0f }, { 0.95f, 0.1f, 0.0f }, { 1.0f, 1.0f, 1.0f } };
		const float v = std::clamp(x, 0.0f, 1.0f) * 6.0f;
		const int i = std::min(static_cast<int>(v), 5);
		const glm::vec3 c = glm::mix(ramp[i], ramp[i + 1], v - static_cast<float>(i));
		return UI::Color(c.r, c.g, c.b, 1.0f);
	};
	ui.BeginRow(0.0f);
	for (int i = 0; i < 24; ++i)
	{
		UI::BoxStyle step;
		step.Width = UI::Size::Fixed(12.0f);
		step.Height = UI::Size::Fixed(10.0f);
		step.Background = heat((static_cast<float>(i) + 0.5f) / 24.0f);
		ui.BeginBox({}, step);
		ui.EndBox();
	}
	ui.EndRow();
	ui.BeginRow(0.0f);
	const float most = lights ? 16.0f : 10.0f;
	for (int i = 0; i <= 4; ++i)
	{
		UI::BoxStyle label;
		label.Width = UI::Size::Fixed(i == 0 || i == 4 ? 36.0f : 72.0f);
		label.MainJustify = i == 0 ? UI::Justify::Start : i == 4 ? UI::Justify::End : UI::Justify::Center;
		label.Dir = UI::Direction::Row;
		ui.BeginBox({}, label);
		ui.Text(std::to_string(static_cast<int>(most * static_cast<float>(i) / 4.0f)) + (i == 4 ? "+" : ""), 11.0f, t.TextDim);
		ui.EndBox();
	}
	ui.EndRow();
	ui.Text(lights ? std::format("lights looked at by each pixel (the sun counts 1, 2 with its shadow)  -  most in one place: {}", m_Renderer->GetStats().MostLightsPerCell)
		: std::string("surfaces drawn on each pixel (hidden ones included)"), 12.0f, t.Text);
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
		box.Background = t.Backdrop.WithAlpha(0.95f * alpha);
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
	const int tab = Tabs(ui, "view_tabs", { { "Scene", UI::Icon::Grid, {} }, { "Game", UI::Icon::Gamepad, {} } }, ShowsSceneView() ? 0 : 1);
	if (tab == 0)
	{
		m_ViewMode = ViewMode::Scene;
		SetGameFocus(false);   // the editor camera needs the keys
	}
	else if (tab == 1 && !gameWindow) m_ViewMode = ViewMode::Game;
}

void EditorLayer::DrawPlayMenu(UI::Context& ui)
{
	if (!ui.BeginPopup("##play_menu"))
	{
		return;
	}
	auto item = [&](const char* label, PlayMode mode, const char* hint)
	{
		if (ui.MenuItem(label, hint, !IsPlaying(), m_PlayMode == mode ? UI::Icon::Check : UI::Icon::None)) m_PlayMode = mode;
	};
	item("Play in the viewport", PlayMode::InViewport, "Game tab");
	item("Play maximized", PlayMode::Maximized, "panels hidden");
	item("Play in a Game window", PlayMode::GameWindow, "scene view stays");
	ui.MenuSeparator();
	if (ui.MenuItem("Give the game the input on Play", {}, true, m_FocusOnPlay ? UI::Icon::Check : UI::Icon::None)) m_FocusOnPlay = !m_FocusOnPlay;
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
		if (ui.MenuItem(name + "###redo" + std::to_string(i), "redo")) jump = static_cast<int>(i) + 1;
	}
	ui.MenuItem("Now###current", {}, false, UI::Icon::ChevronRight);
	for (size_t i = 0; i < undoCount && i < 30; ++i)
	{
		const size_t index = m_HistoryNames.size() >= i + 1 ? m_HistoryNames.size() - 1 - i : SIZE_MAX;
		const std::string name = index != SIZE_MAX ? m_HistoryNames[index] : std::string("Step");
		if (ui.MenuItem(name + "###undo" + std::to_string(i), i == 0 ? "Ctrl+Z" : "")) jump = -static_cast<int>(i) - 1;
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
