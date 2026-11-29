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
	view.BorderColor = dropHover ? t.Accent : IsPlaying() ? t.Accent.WithAlpha(0.8f) : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
	view.BorderWidth = dropHover ? 2.0f : IsPlaying() ? 2.0f : 0.0f;
	ui.BeginBox("##viewport", view);
	if (m_Viewport && m_ViewportRect.W > 0.0f)
	{
		UI::BoxStyle image;
		image.Floating = true;   // does not push the viewport's size
		image.Width = UI::Size::Fixed(m_ViewportRect.W);
		image.Height = UI::Size::Fixed(m_ViewportRect.H);
		ui.BeginBox({}, image);
		ui.Image(m_Viewport->GetBindlessIndex(), { m_ViewportRect.W, m_ViewportRect.H });
		ui.EndBox();
	}
	DrawViewportOverlay(ui);
	DrawHud(ui, true);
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
		DrawInspectorContents(ui);
		ui.EndBox();
		ui.EndBox();
	}
	ui.EndBox();   // middle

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
	if (IsPlaying() && ui.Button(m_Paused ? "Resume###pause" : "Pause###pause", { .Width = UI::Size::Fixed(80.0f), .Height = h }))
	{
		m_Paused = !m_Paused;
	}
	ui.Spacer(UI::Size::Fixed(8.0f), UI::Size::Fixed(1.0f));

	if (ui.Button("Save", { .Height = h }) ) SaveScene();
	if (!IsPlaying())
	{
		const std::string undo = "Undo (" + std::to_string(m_History.GetUndoCount()) + ")###undo";
		const std::string redo = "Redo (" + std::to_string(m_History.GetRedoCount()) + ")###redo";
		if (ui.Button(undo, { .Height = h })) Undo();
		if (ui.Button(redo, { .Height = h })) Redo();
	}
	ui.Spacer(UI::Size::Fixed(8.0f), UI::Size::Fixed(1.0f));

	if (!IsPlaying())
	{
		if (ui.Button("Move (W)", { .Primary = m_Gizmo.Mode == GizmoMode::Translate, .Height = h })) m_Gizmo.Mode = GizmoMode::Translate;
		if (ui.Button("Rotate (E)", { .Primary = m_Gizmo.Mode == GizmoMode::Rotate, .Height = h })) m_Gizmo.Mode = GizmoMode::Rotate;
		if (ui.Button("Scale (R)", { .Primary = m_Gizmo.Mode == GizmoMode::Scale, .Height = h })) m_Gizmo.Mode = GizmoMode::Scale;
	}

	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	ui.LabelDim((m_Dirty ? "* " : "") + m_Settings.ScenePath + (m_SceneStatus.empty() ? std::string() : "   -   " + m_SceneStatus));
	ui.Spacer(UI::Size::Fixed(8.0f), UI::Size::Fixed(1.0f));
	if (ui.Button(m_ViewportMaximized ? "Panels" : "Maximize", { .Height = h })) m_ViewportMaximized = !m_ViewportMaximized;
	if (ui.Button("Settings", { .Height = h })) m_ShowSettings = !m_ShowSettings;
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
	static const char* kFilters[] = { "All", "Scenes", "Prefabs", "Models", "Textures" };
	for (int i = 0; i < 5; ++i)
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

	// ---- Tiles ----
	BeginPanelContent(ui, "##browser_content", height - 41.0f - 34.0f);
	static const char* kFilterTypes[] = { nullptr, "Scene", "Prefab", "Model", "Texture" };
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
		for (const char* root : { "Scenes://", "Prefabs://", "Models://", "Textures://" })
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
			ui.Text(">", 13.0f, ui.GetTheme().TextDim);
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

	UI::BoxStyle tile;
	tile.Dir = UI::Direction::Column;
	tile.Width = UI::Size::Fixed(kTileWidth);
	tile.Pad = UI::Padding::All(7.0f);
	tile.Gap = 3.0f;
	tile.Radius = 6.0f;
	tile.ClipChildren = true;
	tile.Background = dropHover ? t.Accent.WithAlpha(0.35f) : t.Widget.WithAlpha(0.55f);
	tile.BorderColor = dropHover ? t.Accent : t.WidgetBorder.WithAlpha(0.6f);
	tile.BorderWidth = 1.0f;
	ui.BeginButtonBox(id, tile);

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
		MoveAsset(drop.Data, path);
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
	const bool selected = path == m_BrowserSelected;

	UI::BoxStyle tile;
	tile.Dir = UI::Direction::Column;
	tile.Width = UI::Size::Fixed(kTileWidth);
	tile.Pad = UI::Padding::All(7.0f);
	tile.Gap = 3.0f;
	tile.Radius = 6.0f;
	tile.ClipChildren = true;
	tile.CrossAlign = UI::Align::Start;
	tile.Background = selected ? t.Accent.WithAlpha(0.28f) : t.Widget.WithAlpha(0.55f);
	tile.BorderColor = selected ? t.Accent : t.WidgetBorder.WithAlpha(0.6f);
	tile.BorderWidth = 1.0f;

	const UI::Interaction in = ui.BeginButtonBox("##tile_" + path, tile);
	if (in.Hovered && !selected)
	{
		// (hover tint is applied next frame through the selection colours; keep it simple)
	}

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

	if (ui.IsLastItemRightClicked())
	{
		m_ContextAsset = path;
		m_ContextIsFolder = false;
		m_BrowserSelected = path;
		ui.OpenPopup("##asset_menu");
	}
	ui.BeginDragSource("asset", path, Stem(path));

	if (in.Clicked)
	{
		// Double-click: open / place / apply.
		const float now = m_EditorTime;
		if (m_BrowserSelected == path && now - m_LastTileClick < 0.4f)
		{
			ActivateAsset(path, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target, {});
		}
		m_BrowserSelected = path;
		m_LastTileClick = now;
	}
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

void EditorLayer::DropAssetInViewport(const std::string& path)
{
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
	ActivateAsset(path, position, target);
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
	if (IsPlaying())
	{
		return;
	}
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
	if (ui.Button("Snap", { .Primary = m_SnapAlways, .Height = 26.0f })) m_SnapAlways = !m_SnapAlways;
	if (ui.Button("Grid", { .Primary = m_ShowGrid, .Height = 26.0f })) m_ShowGrid = !m_ShowGrid;
	if (ui.Button("Focus (F)", { .Height = 26.0f })) FocusSelected();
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
	if (!m_ContextIsFolder && ui.MenuItem("Duplicate")) DuplicateAsset(path);
	const bool confirming = m_PendingAssetDelete == path;
	if (ui.MenuItem(confirming ? "Click again to delete###delete" : "Delete (to the recycle bin)###delete"))
	{
		if (confirming) DeleteAsset(path);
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
