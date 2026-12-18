#ifndef EDITOR_STYLE_H__INCLUDED
#define EDITOR_STYLE_H__INCLUDED

#include <initializer_list>
#include <string>
#include <vector>
#include <string_view>

#include <Scene/Scene.h>
#include <UI/Native/UIContext.h>

namespace TNgine::EditorStyle
{
	// Heights of the bars around the panels (UI units).
	constexpr float kMenuBarHeight = 26.0f;
	constexpr float kToolbarHeight = 38.0f;
	constexpr float kTopHeight = kMenuBarHeight + kToolbarHeight;
	constexpr float kTabsHeight = 28.0f;
	constexpr float kStatusHeight = 24.0f;
	constexpr float kRowHeight = 22.0f;   // lists: hierarchy, folders

	// What something is, at a glance.
	struct Kind
	{
		UI::Icon Icon = UI::Icon::None;
		UI::Color Color;
		const char* Name = "";
	};
	Kind KindOf(Entity entity);                         // an entity, by the component that says the most about it
	Kind KindOfComponent(std::string_view title);       // "Mesh Renderer", "Rigidbody"...
	Kind KindOfAsset(const std::string& path);

	struct Tab
	{
		std::string Title;
		UI::Icon Icon = UI::Icon::None;
		std::string Badge;
		bool* Open = nullptr;            // a close button sets it to false
		std::string Drag;                // a "panel" drag of this (docking); empty: it stays
	};
	// A strip of tabs over a panel. Returns the one clicked, or -1.
	int Tabs(UI::Context& ui, std::string_view id, const std::vector<Tab>& tabs, int active);

	// An icon alone on a bar; lit when it is on.
	bool ToolButton(UI::Context& ui, const std::string& id, UI::Icon icon, std::string_view tooltip, bool on = false, UI::Color color = { 0.0f, 0.0f, 0.0f, 0.0f });
	void BarSeparator(UI::Context& ui, float height = 18.0f);
}

#endif // !EDITOR_STYLE_H__INCLUDED
