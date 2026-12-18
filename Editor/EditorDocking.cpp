// Docking: the editor's windows as tabs of its panels (left, right, bottom), or floating.

#include "EditorLayer.h"
#include "EditorStyle.h"

#include <algorithm>

using namespace TNgine;
using namespace TNgine::EditorStyle;

void EditorLayer::RegisterPanels()
{
	m_Panels = {
		{ "Profiler", UI::Icon::Chart, &m_ShowProfiler, &EditorLayer::DrawProfilerWindow },
		{ "Animator", UI::Icon::Person, &m_ShowAnimator, &EditorLayer::DrawAnimatorWindow },
		{ "Input", UI::Icon::Gamepad, &m_ShowInput, &EditorLayer::DrawInputWindow },
		{ "Settings", UI::Icon::Gear, &m_ShowSettings, &EditorLayer::DrawSettingsWindow },
		{ "Engine stats", UI::Icon::Grid, &m_ShowStats, &EditorLayer::DrawStatsWindow },
		{ "Shader hot reload", UI::Icon::Refresh, &m_ShowReloads, &EditorLayer::DrawReloadWindow },
	};
}

EditorLayer::DockPanel* EditorLayer::FindPanel(std::string_view title)
{
	for (DockPanel& panel : m_Panels) if (panel.Title == title) return &panel;
	return nullptr;
}

bool EditorLayer::BeginPanel(UI::Context& ui, const char* title, bool* open, const UI::WindowOptions& options)
{
	const DockPanel* panel = FindPanel(title);
	if (panel && panel->Area != DockArea::Floating && m_Docked)
	{
		// In its panel's place, only while that panel shows it.
		if (m_DrawingPanel != panel) return false;
		UI::BoxStyle body;
		body.Dir = UI::Direction::Column;
		body.Width = UI::Size::Grow();
		body.Gap = ui.GetTheme().Spacing;
		ui.BeginBox(std::string("##docked_") + title, body);
		m_PanelInBox = true;
		return true;
	}
	m_PanelInBox = false;
	return ui.BeginWindow(title, open, options);
}

void EditorLayer::EndPanel(UI::Context& ui)
{
	if (m_PanelInBox) ui.EndBox();
	else ui.EndWindow();
	m_PanelInBox = false;
}

void EditorLayer::AddPanelTabs(DockArea area, std::vector<EditorStyle::Tab>& tabs)
{
	for (DockPanel& panel : m_Panels)
	{
		const bool shown = panel.Area == area && *panel.Shown;
		// Opened (from the toolbar, a menu, a shortcut): its panel shows it.
		if (shown && !panel.WasShown) m_AreaPanel[static_cast<size_t>(area)] = panel.Title;
		panel.WasShown = *panel.Shown;
		if (shown) tabs.push_back({ panel.Title, panel.Icon, {}, panel.Shown, panel.Title });
	}
}

int EditorLayer::DockTabs(UI::Context& ui, std::string_view id, DockArea area, std::vector<EditorStyle::Tab> tabs, int active)
{
	const size_t own = tabs.size();
	AddPanelTabs(area, tabs);
	std::string& shown = m_AreaPanel[static_cast<size_t>(area)];
	int current = active;
	for (size_t i = own; i < tabs.size(); ++i) if (tabs[i].Title == shown) current = static_cast<int>(i);
	if (current == active) shown.clear();   // (closed, or moved away)
	const int clicked = Tabs(ui, id, tabs, current);
	if (clicked < 0) return -1;
	if (static_cast<size_t>(clicked) >= own)
	{
		shown = tabs[static_cast<size_t>(clicked)].Title;
		return -1;
	}
	shown.clear();
	return clicked;
}

bool EditorLayer::DrawAreaPanel(UI::Context& ui, DockArea area)
{
	DockPanel* panel = FindPanel(m_AreaPanel[static_cast<size_t>(area)]);
	if (!panel || panel->Area != area || !*panel->Shown) return false;
	m_DrawingPanel = panel;
	(this->*panel->Draw)(ui);
	m_DrawingPanel = nullptr;
	return true;
}

void EditorLayer::DockPanelIn(DockPanel& panel, DockArea area)
{
	panel.Area = area;
	*panel.Shown = true;
	panel.WasShown = true;
	if (area != DockArea::Floating) m_AreaPanel[static_cast<size_t>(area)] = panel.Title;
	for (std::string& shown : m_AreaPanel) if (shown == panel.Title && area == DockArea::Floating) shown.clear();
}

void EditorLayer::DrawDockTargets(UI::Context& ui)
{
	if (!m_Docked || m_ViewportMaximized) return;

	// What is being moved: a window by its title bar, or a tab.
	std::string moving = ui.GetDraggedWindow();
	if (const UI::DragPayload* drag = ui.GetDragPayload(); drag && drag->Type == "panel") moving = drag->Data;
	const std::string& dropped = ui.GetDroppedWindow();
	UI::DragPayload unclaimed;
	UI::Vec2 droppedAt;
	const bool tabDropped = ui.TakeUnclaimedDrop("panel", &unclaimed, &droppedAt);

	struct Target { DockArea Area; const char* Box; const char* Name; };
	const Target targets[] = { { DockArea::Left, "##hierarchy", "Left panel" }, { DockArea::Right, "##inspector", "Right panel" }, { DockArea::Bottom, "##bottom", "Bottom panel" } };
	const UI::Vec2 mouse = tabDropped ? droppedAt : ui.GetMousePosition();
	auto under = [&](UI::Rect& rect) -> const Target*
	{
		for (const Target& target : targets) if (ui.GetBoxRect(target.Box, rect) && rect.Contains(mouse)) return &target;
		return nullptr;
	};

	// Let go of: into the panel under the mouse, or floating where it is.
	if (DockPanel* panel = FindPanel(!dropped.empty() ? dropped : tabDropped ? unclaimed.Data : std::string()))
	{
		UI::Rect rect;
		const Target* target = under(rect);
		if (target) DockPanelIn(*panel, target->Area);
		else if (tabDropped)
		{
			DockPanelIn(*panel, DockArea::Floating);
			ui.SetWindowPosition(panel->Title, { mouse.X - 60.0f, mouse.Y - 12.0f });
		}
		return;
	}

	if (!FindPanel(moving)) return;
	const UI::Theme& t = ui.GetTheme();
	for (const Target& target : targets)
	{
		UI::Rect rect;
		if (!ui.GetBoxRect(target.Box, rect)) continue;
		const bool hot = rect.Contains(mouse);
		UI::BoxStyle zone;
		zone.Offset = { rect.X + 4.0f, rect.Y + 4.0f };
		zone.Width = UI::Size::Fixed(rect.W - 8.0f);
		zone.Height = UI::Size::Fixed(rect.H - 8.0f);
		zone.Radius = 6.0f;
		zone.Background = t.Accent.WithAlpha(hot ? 0.28f : 0.08f);
		zone.BorderColor = t.Accent.WithAlpha(hot ? 1.0f : 0.45f);
		zone.BorderWidth = hot ? 2.0f : 1.0f;
		zone.MainJustify = UI::Justify::Center;
		zone.CrossAlign = UI::Align::Center;
		ui.BeginOverlay(std::string("##dock_zone") + target.Box, zone);
		ui.Text(hot ? std::string("Put ") + moving + " here" : std::string(target.Name), hot ? 15.0f : 13.0f, hot ? t.Text : t.TextDim);
		ui.EndOverlay();
	}
}

std::string EditorLayer::SaveDocking() const
{
	std::string text;
	for (const DockPanel& panel : m_Panels)
	{
		if (panel.Area == DockArea::Floating) continue;
		text += "#docked " + std::to_string(static_cast<int>(panel.Area)) + ' ' + (*panel.Shown ? '1' : '0') + ' ' + panel.Title + '\n';
	}
	return text;
}

void EditorLayer::LoadDocking(const std::string& line)
{
	int area = 0;
	char shown = '0';
	int consumed = 0;
	if (std::sscanf(line.c_str(), "#docked %d %c %n", &area, &shown, &consumed) < 2 || consumed <= 0) return;
	DockPanel* panel = FindPanel(line.substr(static_cast<size_t>(consumed)));
	if (!panel || area < 1 || area > 3) return;
	panel->Area = static_cast<DockArea>(area);
	*panel->Shown = shown == '1';
	panel->WasShown = false;   // (the first frame makes it its panel's shown tab)
}
