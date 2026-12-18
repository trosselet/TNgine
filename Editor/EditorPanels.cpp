// Editor panels: HUD, scene hierarchy, inspector, settings, engine stats, shader reloads.

#include "EditorLayer.h"
#include "EditorStyle.h"

#include <Scene/ModelAnimator.h>
#include <UI/Native/UIRenderer.h>
#include <Scene/Spline.h>
#include <Scene/Terrain.h>

#include <Scene/PrefabOverrides.h>

#include <Scene/MaterialAsset.h>

#include <Platform/OS/PlatformUtils.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

#include <Engine/TNgine.h>

using namespace TNgine;

namespace
{
	constexpr int kSummariseAbove = 6;   // hierarchy: more root entities than this with one name are summarised

	void ColorSliders(UI::Context& ui, float* rgb)
	{
		ui.SliderFloat("Red", rgb[0], 0.0f, 1.0f);
		ui.SliderFloat("Green", rgb[1], 0.0f, 1.0f);
		ui.SliderFloat("Blue", rgb[2], 0.0f, 1.0f);
	}

	// HSV <-> RGB, all in [0, 1].
	void RgbToHsv(const float* rgb, float& h, float& s, float& v)
	{
		const float maxC = std::max({ rgb[0], rgb[1], rgb[2] });
		const float minC = std::min({ rgb[0], rgb[1], rgb[2] });
		const float d = maxC - minC;
		v = maxC;
		s = maxC > 0.0f ? d / maxC : 0.0f;
		if (d <= 0.0f) { return; }   // grey: keep the previous hue
		if (maxC == rgb[0]) h = (rgb[1] - rgb[2]) / d + (rgb[1] < rgb[2] ? 6.0f : 0.0f);
		else if (maxC == rgb[1]) h = (rgb[2] - rgb[0]) / d + 2.0f;
		else h = (rgb[0] - rgb[1]) / d + 4.0f;
		h /= 6.0f;
	}

	void HsvToRgb(float h, float s, float v, float* rgb)
	{
		const float i = std::floor(h * 6.0f);
		const float f = h * 6.0f - i;
		const float p = v * (1.0f - s), q = v * (1.0f - f * s), t = v * (1.0f - (1.0f - f) * s);
		switch (static_cast<int>(i) % 6)
		{
		case 0: rgb[0] = v; rgb[1] = t; rgb[2] = p; break;
		case 1: rgb[0] = q; rgb[1] = v; rgb[2] = p; break;
		case 2: rgb[0] = p; rgb[1] = v; rgb[2] = t; break;
		case 3: rgb[0] = p; rgb[1] = q; rgb[2] = v; break;
		case 4: rgb[0] = t; rgb[1] = p; rgb[2] = v; break;
		default: rgb[0] = v; rgb[1] = p; rgb[2] = q; break;
		}
	}

	// Unity-style colour field: a label and a swatch; clicking the swatch opens a picker
	// (hue / saturation / value and RGB sliders, hex code, presets). rgb: sRGB in [0, 1].
	// A drop-down in a property's row. Returns the one chosen, or -1.
	int Combo(UI::Context& ui, const char* label, const std::string& current, const std::vector<std::string>& names, std::string_view tooltip = {})
	{
		const std::string id = std::string("combo_") + label;
		ui.BeginProperty(label);
		const bool open = ui.Button(current + "###" + id, { .Width = UI::Size::Grow(), .AlignLeft = true, .TrailIcon = UI::Icon::ChevronDown });
		if (!tooltip.empty()) ui.SetTooltip(tooltip);
		if (open)
		{
			UI::Rect rect;
			if (ui.GetBoxRect("###" + id, rect)) ui.OpenPopup("##" + id, { rect.X, rect.Y + rect.H + 2.0f });   // under it
		}
		ui.EndProperty();
		int chosen = -1;
		if (ui.BeginPopup("##" + id))
		{
			for (size_t i = 0; i < names.size(); ++i) if (ui.MenuItem(names[i], {}, true, names[i] == current ? UI::Icon::Check : UI::Icon::None)) chosen = static_cast<int>(i);
			ui.EndPopup();
		}
		return chosen;
	}

	bool ColorEdit(UI::Context& ui, std::string_view label, float* rgb, bool mixed = false)
	{
		const float before[3] = { rgb[0], rgb[1], rgb[2] };
		const UI::Theme& t = ui.GetTheme();
		const std::string popup = std::string("##colour_") + std::string(label);

		ui.BeginRow(6.0f);
		UI::BoxStyle name;
		name.Width = UI::Size::Percent(t.LabelWidth);
		name.ClipChildren = true;
		ui.BeginBox({}, name);
		ui.Text(label.substr(0, label.find("###")), t.FontSize, UI::Color::Lerp(t.TextDim, t.Text, 0.6f));   // "Tint###id": only "Tint" is shown
		ui.EndBox();
		UI::BoxStyle swatch;
		swatch.Width = UI::Size::Grow();
		swatch.Height = UI::Size::Fixed(20.0f);
		swatch.Radius = t.WidgetRadius;
		swatch.Background = UI::Color(rgb[0], rgb[1], rgb[2], 1.0f);
		swatch.BorderColor = t.FieldBorder;
		swatch.BorderWidth = 1.0f;
		if (mixed)
		{
			// The objects have different colours: a neutral swatch with a dash.
			swatch.Background = t.Widget;
			swatch.CrossAlign = UI::Align::Center;
			swatch.MainJustify = UI::Justify::Center;
		}
		const UI::Interaction in = ui.BeginButtonBox(std::string("##swatch_") + std::string(label), swatch);
		if (mixed) ui.Text(ui.MixedText(), 13.0f, t.TextDim);
		ui.EndBox();
		ui.EndRow();
		if (in.Clicked) ui.OpenPopup(popup);

		if (!ui.BeginPopup(popup))
		{
			return false;
		}
		UI::BoxStyle body;
		body.Dir = UI::Direction::Column;
		body.Width = UI::Size::Fixed(260.0f);
		body.Pad = UI::Padding::All(6.0f);
		body.Gap = t.Spacing;
		ui.BeginBox({}, body);
		ui.Label(label);

		UI::BoxStyle preview = swatch;
		preview.Width = UI::Size::Grow();
		preview.Height = UI::Size::Fixed(36.0f);
		ui.BeginBox({}, preview);
		ui.EndBox();

		// Hue / saturation / value: the way artists think about colour.
		static float hue = 0.0f;
		float h = hue, sat = 0.0f, val = 0.0f;
		RgbToHsv(rgb, h, sat, val);
		float hueDegrees = h * 360.0f, satPercent = sat * 100.0f, valPercent = val * 100.0f;
		bool hsvChanged = ui.SliderFloat("Hue", hueDegrees, 0.0f, 360.0f, "%.0f");
		hsvChanged |= ui.SliderFloat("Saturation", satPercent, 0.0f, 100.0f, "%.0f %%");
		hsvChanged |= ui.SliderFloat("Value", valPercent, 0.0f, 100.0f, "%.0f %%");
		if (hsvChanged)
		{
			hue = std::clamp(hueDegrees / 360.0f, 0.0f, 0.9999f);
			HsvToRgb(hue, satPercent / 100.0f, valPercent / 100.0f, rgb);
		}
		else
		{
			hue = h;
		}

		ColorSliders(ui, rgb);

		char hex[16];
		std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", int(std::lround(rgb[0] * 255.0f)), int(std::lround(rgb[1] * 255.0f)), int(std::lround(rgb[2] * 255.0f)));
		ui.LabelDim(std::string("Hex ") + hex);

		// Presets.
		static const float kPresets[][3] = {
			{ 1.0f, 1.0f, 1.0f }, { 0.5f, 0.5f, 0.5f }, { 0.08f, 0.08f, 0.08f }, { 0.9f, 0.2f, 0.2f },
			{ 1.0f, 0.6f, 0.2f }, { 1.0f, 0.85f, 0.3f }, { 0.3f, 0.8f, 0.4f }, { 0.25f, 0.55f, 1.0f },
		};
		ui.BeginRow(4.0f);
		for (int i = 0; i < 8; ++i)
		{
			UI::BoxStyle chip;
			chip.Width = UI::Size::Grow();
			chip.Height = UI::Size::Fixed(22.0f);
			chip.Radius = 4.0f;
			chip.Background = UI::Color(kPresets[i][0], kPresets[i][1], kPresets[i][2], 1.0f);
			chip.BorderColor = t.WidgetBorder;
			chip.BorderWidth = 1.0f;
			if (ui.BeginButtonBox("##preset" + std::to_string(i), chip).Clicked)
			{
				rgb[0] = kPresets[i][0]; rgb[1] = kPresets[i][1]; rgb[2] = kPresets[i][2];
			}
			ui.EndBox();
		}
		ui.EndRow();
		ui.EndBox();
		ui.EndPopup();
		return rgb[0] != before[0] || rgb[1] != before[1] || rgb[2] != before[2];
	}

	// One script field (Script::OnFields) on a vec4 copy: number in x, vector in xyz.
	// ping: set to the referenced entity when its slot is clicked (the caller selects it).
	bool ScriptFieldWidget(UI::Context& ui, std::string_view label, ScriptFieldType type, ScriptValue& value, float min, float max, float speed,
		Scene& scene, Entity& ping)
	{
		glm::vec4& v = value.Data;
		switch (type)
		{
		case ScriptFieldType::String:
		{
			// Text; a file dragged from the content browser writes its path.
			const UI::Theme& t = ui.GetTheme();
			const std::string slotId = "##text" + std::string(label);
			const bool hover = ui.IsDropHovered(slotId, "asset");
			UI::BoxStyle box;
			box.Dir = UI::Direction::Row;
			box.Width = UI::Size::Grow();
			box.CrossAlign = UI::Align::Center;
			box.Radius = t.WidgetRadius;
			box.BorderWidth = 1.0f;
			box.BorderColor = hover ? t.Accent : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
			ui.BeginBox(slotId, box);
			bool changed = ui.InputText(label, value.Text, { .MaxLength = 256 });
			ui.EndBox();
			UI::DragPayload dropped;
			if (ui.AcceptDrop(slotId, "asset", &dropped))
			{
				value.Text = dropped.Data.substr(0, dropped.Data.find('\n'));
				changed = true;
			}
			return changed;
		}
		case ScriptFieldType::Entity:
		{
			// A slot like Unity's object fields: drop an entity from the hierarchy, click to select
			// it, x to clear. Ids come from the label ("Name###key"), unique per field.
			const UI::Theme& t = ui.GetTheme();
			const std::string id(label);
			const std::string slotId = "##slot" + id;
			const Entity target = value.Id != 0 ? scene.FindEntityByUUID(value.Id) : Entity();
			const bool hover = ui.IsDropHovered(slotId, "entity");

			UI::BoxStyle box;
			box.Dir = UI::Direction::Row;
			box.Width = UI::Size::Grow();
			box.Gap = 4.0f;
			box.CrossAlign = UI::Align::Center;
			box.Radius = t.WidgetRadius;
			box.Background = hover ? t.Accent.WithAlpha(0.25f) : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
			box.BorderColor = hover ? t.Accent : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
			box.BorderWidth = 1.0f;
			ui.BeginBox(slotId, box);
			ui.LabelDim(label.substr(0, label.find("###")));
			ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
			const std::string text = target ? target.GetName() :value.Id != 0 ? "Missing entity" : "None (Entity)";
			if (ui.Button(text + "###target" + id, { .Width = UI::Size::Fixed(150.0f), .Height = 24.0f, .AlignLeft = true, .Dim = !target }) && target)
			{
				ping = target;
			}
			ui.SetTooltip(target ? "Click to select it. Drag another entity here to change it" :
				value.Id != 0 ? "The entity it pointed at is gone: drag another one here" : "Drag an entity from the hierarchy here");
			bool changed = false;
			if (value.Id != 0 && ui.Button("###clear" + id, { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close }))
			{
				value.Id = 0;
				changed = true;
			}
			ui.SetTooltip("None");
			ui.EndBox();

			UI::DragPayload dropped;
			if (ui.AcceptDrop(slotId, "entity", &dropped))
			{
				value.Id = std::strtoull(dropped.Data.c_str(), nullptr, 10);
				changed = true;
			}
			return changed;
		}
		case ScriptFieldType::Float:
		{
			// Enough decimals for the drag step (Sensitivity = 0.005 must not read 0.00).
			const char* format = speed < 0.001f ? "%.4f" : speed < 0.01f ? "%.3f" : "%.2f";
			if (max > min) return ui.SliderFloat(label, v.x, min, max, (max - min) <= 0.1f ? "%.3f" : "%.2f");
			return ui.DragFloat(label, v.x, speed, 0.0f, 0.0f, format);
		}
		case ScriptFieldType::Int:
		{
			float value = v.x;
			const bool changed = max > min ? ui.SliderFloat(label, value, min, max, "%.0f") : ui.DragFloat(label, value, std::max(speed, 0.05f), min, max, "%.0f");
			if (changed) v.x = std::round(value);
			return changed;
		}
		case ScriptFieldType::Bool:
		{
			bool value = v.x != 0.0f;
			if (!ui.Checkbox(label, value)) return false;
			v.x = value ? 1.0f : 0.0f;
			return true;
		}
		case ScriptFieldType::Vec3:
		{
			float values[3] = { v.x, v.y, v.z };
			if (!ui.DragFloat3(label, values, speed, speed < 0.001f ? "%.4f" : speed < 0.01f ? "%.3f" : "%.2f")) return false;
			v = glm::vec4(values[0], values[1], values[2], 0.0f);
			return true;
		}
		case ScriptFieldType::Color:
		{
			float values[3] = { v.x, v.y, v.z };
			if (!ColorEdit(ui, label, values)) return false;
			v = glm::vec4(values[0], values[1], values[2], 0.0f);
			return true;
		}
		}
		return false;
	}

	// A collider sized to the entity's mesh (unit size without one). sphere: -1 = by the mesh's shape.
	void AddFittedCollider(Entity e, int sphere = -1)
	{
		glm::vec3 lo(-0.5f), hi(0.5f);
		bool round = false;
		if (auto* renderer = e.TryGetComponent<MeshRendererComponent>(); renderer && renderer->MeshAsset)
		{
			lo = renderer->MeshAsset->GetBoundsMin();
			hi = renderer->MeshAsset->GetBoundsMax();
			const glm::vec3 size = hi - lo;
			// Round when the mesh is about as wide as it is deep and high, and is not a cube.
			const float spread = std::max({ size.x, size.y, size.z }) - std::min({ size.x, size.y, size.z });
			round = renderer->MeshAsset->GetIndexCount() > 36 && spread < 0.05f * std::max(size.x, 1e-3f);
		}
		const bool useSphere = sphere == 1 || (sphere == -1 && round);
		if (useSphere)
		{
			auto& collider = e.AddComponent<SphereColliderComponent>();
			collider.Radius = std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z }) * 0.5f;
			collider.Offset = (lo + hi) * 0.5f;
		}
		else
		{
			auto& collider = e.AddComponent<BoxColliderComponent>();
			collider.Size = glm::max(hi - lo, glm::vec3(0.01f));
			collider.Offset = (lo + hi) * 0.5f;
			if (hi.y - lo.y < 0.01f)
			{
				// A plane: a solid slab under it (a thin box lets fast things through).
				collider.Size.y = 1.0f;
				collider.Offset.y = lo.y - 0.5f;
			}
		}
	}

	// ---- Multi-object fields: show the first object's value, a dash where the others differ,
	// and write an edit to all of them. Get returns a reference to the field. ----

	template<typename C, typename Get>
	bool MultiDrag(UI::Context& ui, const std::vector<C*>& items, std::string_view label, Get get, float speed, float min = 0.0f, float max = 0.0f, const char* format = "%.2f")
	{
		float value = get(*items[0]);
		bool mixed = false;
		for (C* c : items) mixed |= get(*c) != value;
		if (mixed) ui.SetNextItemMixed();
		if (!ui.DragFloat(label, value, speed, min, max, format)) return false;
		for (C* c : items) get(*c) = value;
		return true;
	}

	template<typename C, typename Get>
	bool MultiSlider(UI::Context& ui, const std::vector<C*>& items, std::string_view label, Get get, float min, float max, const char* format = "%.2f")
	{
		float value = get(*items[0]);
		bool mixed = false;
		for (C* c : items) mixed |= get(*c) != value;
		if (mixed) ui.SetNextItemMixed();
		if (!ui.SliderFloat(label, value, min, max, format)) return false;
		for (C* c : items) get(*c) = value;
		return true;
	}

	template<typename C, typename Get>
	bool MultiCheckbox(UI::Context& ui, const std::vector<C*>& items, std::string_view label, Get get)
	{
		bool value = get(*items[0]);
		bool mixed = false;
		for (C* c : items) mixed |= get(*c) != value;
		if (mixed) ui.SetNextItemMixed();
		if (!ui.Checkbox(label, value)) return false;
		for (C* c : items) get(*c) = value;
		return true;
	}

	// Three floats (X / Y / Z): a dash per axis that differs; only the dragged axis is written.
	// scale: shown value = stored value x scale (degrees for rotations).
	template<typename C, typename Get>
	bool MultiDrag3(UI::Context& ui, const std::vector<C*>& items, std::string_view label, Get get, float speed, const char* format = "%.2f", float scale = 1.0f)
	{
		glm::vec3 value = get(*items[0]) * scale;
		uint32 mixed = 0;
		for (C* c : items)
		{
			const glm::vec3 other = get(*c) * scale;
			for (int i = 0; i < 3; ++i) if (std::abs(other[i] - value[i]) > 1e-5f) mixed |= 1u << i;
		}
		if (mixed) ui.SetNextItemMixed(mixed);
		if (!ui.DragFloat3(label, &value.x, speed, format)) return false;
		const uint32 changed = ui.GetLastChangedMask();
		for (C* c : items)
		{
			glm::vec3& field = get(*c);
			for (int i = 0; i < 3; ++i) if (changed & (1u << i)) field[i] = value[i] / scale;
		}
		return true;
	}

	template<typename C, typename Get>
	bool MultiColor(UI::Context& ui, const std::vector<C*>& items, std::string_view label, Get get)
	{
		float* first = get(*items[0]);
		float rgb[3] = { first[0], first[1], first[2] };
		bool mixed = false;
		for (C* c : items)
		{
			const float* other = get(*c);
			mixed |= other[0] != rgb[0] || other[1] != rgb[1] || other[2] != rgb[2];
		}
		if (!ColorEdit(ui, label, rgb, mixed)) return false;
		for (C* c : items)
		{
			float* field = get(*c);
			field[0] = rgb[0]; field[1] = rgb[1]; field[2] = rgb[2];
		}
		return true;
	}
}

void EditorLayer::DrawHud(UI::Context& ui, bool docked)
{
	Application& app = Application::Get();
	char text[224];

	if (docked && !m_ShowFps) return;
	UI::BoxStyle hud;
	hud.Floating = true;
	hud.Anchor = { 1.0f, 0.0f };
	hud.Pivot = { 1.0f, 0.0f };
	hud.Offset = docked ? UI::Vec2{ -10.0f, ShowsSceneView() ? 42.0f : 10.0f } : UI::Vec2{ -16.0f, 44.0f };   // docked: under the view's tools
	hud.Pad = UI::Padding::XY(8.0f, 4.0f);
	hud.Gap = 1.0f;
	hud.Radius = 4.0f;
	hud.CrossAlign = UI::Align::End;
	hud.Background = ui.GetTheme().Backdrop.WithAlpha(0.95f);

	ui.BeginBox("hud", hud);
	const float fps = app.GetFPS();
	std::snprintf(text, sizeof(text), "%.0f FPS   %.1f ms", fps, fps > 0.0f ? 1000.0f / fps : 0.0f);
	ui.Text(text, 14.0f, fps >= 55.0f ? UI::Color::Hex(0x7BD35A) : fps >= 28.0f ? UI::Color::Hex(0xF2B83B) : UI::Color::Hex(0xFF6B5E));
	if (!docked)
	{
		const SceneRenderStats& stats = m_Renderer->GetStats();
		std::snprintf(text, sizeof(text), "%u entities  |  %u draws (+%u shadow, %u instanced, %u culled)  |  %u lights", stats.Entities, stats.DrawCalls, stats.ShadowDrawCalls, stats.Instanced, stats.Culled, stats.Lights);
		ui.Text(text, 12.0f, UI::Color::Hex(0xB8B8B8));
	}
	if (IsPlaying() && m_Paused) ui.Text("PAUSED", 13.0f, UI::Color::Hex(0xF2B83B));
	else if (IsPlaying() && m_Docked && !m_GameFocus) ui.Text("The editor has the input", 12.0f, UI::Color::Hex(0xB8B8B8));
	else if (IsPlaying() && !m_Settings.PlayHint.empty()) ui.Text(m_Settings.PlayHint, 12.0f, UI::Color::Hex(0xB8B8B8));
	ui.EndBox();
}


void EditorLayer::DrawSceneWindow(UI::Context& ui)
{
	UI::WindowOptions options;
	options.Position = { 16.0f, 50.0f };
	options.Width = 270.0f;
	options.MaxHeight = 440.0f;

	if (!ui.BeginWindow("Scene", nullptr, options))
	{
		return;
	}

	DrawSceneContents(ui, false);
	ui.EndWindow();
}

// Scene-wide rendering: exposure, tone mapping, bloom, sky, fog (saved with the scene).
void EditorLayer::DrawEnvironment(UI::Context& ui)
{
	// Sections that fold, as the components'.
	auto section = [&](const char* title, UI::Icon icon, UI::Color color) { return FoldHeader(ui, title, icon, color); };
	ui.PushID("environment");
	SceneEnvironment& environment = m_Scene.GetEnvironment();
	// A file of the content browser dropped on a box, with a button to take it out.
	auto fileSlot = [&](const char* label, const char* id, const char* hint, std::string& path, bool (*accepts)(std::string_view))
	{
		auto fileOf = [](const std::string& data) { return data.substr(0, data.find('\n')); };
		const bool hover = ui.IsDropHovered(id, "asset") && accepts(fileOf(ui.GetDragPayload()->Data));
		UI::BoxStyle drop;
		drop.Dir = UI::Direction::Row;
		drop.Width = UI::Size::Grow();
		drop.CrossAlign = UI::Align::Center;
		drop.Pad = UI::Padding::XY(8.0f, 4.0f);
		drop.Radius = ui.GetTheme().WidgetRadius;
		drop.BorderWidth = 1.0f;
		drop.BorderColor = hover ? ui.GetTheme().Accent : ui.GetTheme().WidgetBorder;
		ui.BeginProperty(label);
		ui.BeginBox(id, drop);
		ui.LabelDim(path.empty() ? std::string(hint) : path.substr(path.find_last_of('/') + 1));
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		if (!path.empty() && ui.Button(std::string("###clear") + id, { .Width = UI::Size::Fixed(22.0f), .Height = 20.0f, .Icon = UI::Icon::Close })) path.clear();
		ui.EndBox();
		ui.EndProperty();
		UI::DragPayload dropped;
		if (ui.AcceptDrop(id, "asset", &dropped) && accepts(fileOf(dropped.Data))) path = fileOf(dropped.Data);
	};
	if (section("Exposure", UI::Icon::Sun, UI::Color::Hex(0xF2C64B)))
	{
		ui.DragFloat("Exposure", environment.Exposure, 0.01f, 0.0f, 16.0f);
		ui.Checkbox("Automatic exposure", environment.AutoExposure);
		ui.SetTooltip("Adapts to the picture's brightness, as an eye does; Exposure then corrects it");
		if (environment.AutoExposure)
		{
			ui.SliderFloat("Darkest", environment.AutoExposureMin, 0.05f, 1.0f);
			ui.SetTooltip("How far it may darken a bright picture (times)");
			ui.SliderFloat("Brightest", environment.AutoExposureMax, 1.0f, 16.0f);
			ui.SetTooltip("How far it may brighten a dark one (times)");
			ui.SliderFloat("Adaptation speed", environment.AutoExposureSpeed, 0.1f, 10.0f);
		}
		ui.BeginProperty("Tone mapping");
		for (ToneMapping mode : { ToneMapping::None, ToneMapping::Neutral, ToneMapping::ACES })
		{
			if (ui.Button(ToString(mode), { .Width = UI::Size::Grow(), .Primary = environment.Tonemapper == mode, .Height = 24.0f }))
			{
				environment.Tonemapper = mode;
			}
		}
		ui.EndProperty();
		const std::vector<std::string> smoothings = { ToString(AntiAliasing::None), ToString(AntiAliasing::FXAA), ToString(AntiAliasing::Temporal) };
		if (const int chosen = Combo(ui, "Anti-aliasing", ToString(environment.Smoothing), smoothings,
			"Smooth edges. Temporal: from several frames, the smoothest. FXAA: from the picture alone, sharper in movement"); chosen >= 0) environment.Smoothing = static_cast<AntiAliasing>(chosen);
	}
	if (section("Bloom, occlusion, reflections", UI::Icon::Sparkles, UI::Color::Hex(0xD98CF0)))
	{
		ui.Checkbox("Bloom", environment.Bloom);
		if (environment.Bloom)
		{
			ui.SliderFloat("Bloom intensity", environment.BloomIntensity, 0.0f, 0.5f, "%.3f");
			ui.DragFloat("Bloom threshold", environment.BloomThreshold, 0.01f, 0.0f, 20.0f);
		}
		ui.Checkbox("Ambient occlusion", environment.AmbientOcclusion);
		ui.SetTooltip("Darker creases, corners and contact shadows under objects (screen-space)");
		if (environment.AmbientOcclusion)
		{
			ui.SliderFloat("Occlusion radius", environment.OcclusionRadius, 0.05f, 3.0f, "%.2f m");
			ui.SliderFloat("Occlusion intensity", environment.OcclusionIntensity, 0.0f, 3.0f);
		}
		ui.Checkbox("Scene reflections", environment.SceneReflections);
		ui.SetTooltip("Smooth surfaces and water reflect what is in the picture (what is out of it or hidden is left to the sky)");
		if (environment.SceneReflections) ui.DragFloat("Reflected up to", environment.SceneReflectionDistance, 0.5f, 1.0f, 200.0f, "%.0f m");
	}
	if (section("Sky", UI::Icon::Globe, UI::Color::Hex(0x4FA8E0)))
	{
		ui.Checkbox("Sky", environment.Sky);
		ui.SetTooltip("A sky gradient behind everything, and the sun where the directional light comes from");
		if (environment.Sky)
		{
			fileSlot("Sky image", "##sky_image", "Drop a .hdr panorama", environment.SkyImage, &AssetManager::IsImageFile);
			const bool gradient = environment.SkyImage.empty();
			if (gradient)
			{
				ColorEdit(ui, "Sky top", &environment.SkyTop.r);
				ColorEdit(ui, "Horizon", &environment.SkyHorizon.r);
				ColorEdit(ui, "Ground", &environment.SkyGround.r);
			}
			else
			{
				ui.SliderFloat("Sky rotation", environment.SkyRotation, -180.0f, 180.0f, "%.0f deg");
			}
			ui.SliderFloat("Sky intensity", environment.SkyIntensity, 0.0f, 4.0f);
			ui.SliderFloat("Reflections", environment.ReflectionIntensity, 0.0f, 2.0f);
			ui.SetTooltip("How much of the sky every surface reflects. The directional light's Ambient sets the diffuse part (and dims the reflections under 0.2)");
			if (gradient) ui.Checkbox("Sun", environment.Sun);
			if (gradient && environment.Sun)
			{
				ui.SliderFloat("Sun size", environment.SunSize, 0.1f, 10.0f, "%.1f deg");
				ui.DragFloat("Sun intensity", environment.SunIntensity, 0.5f, 0.0f, 500.0f);
			}
		}
	}
	if (section("Fog", UI::Icon::Wave, UI::Color::Hex(0xB8C4D0)))
	{
		ui.Checkbox("Fog", environment.Fog);
		ui.SetTooltip("Far things fade into the fog colour (and the horizon with them)");
		if (environment.Fog)
		{
			ColorEdit(ui, "Fog colour", &environment.FogColor.r);
			if (environment.Sky && ui.Button("Fog = horizon###fog_match", { .Width = UI::Size::Grow(), .Height = 22.0f })) environment.FogColor = environment.SkyHorizon;
			ui.DragFloat("Fog density", environment.FogDensity, 0.001f, 0.0f, 1.0f, "%.3f");
			ui.DragFloat("Fog start", environment.FogStart, 0.1f, 0.0f, 1000.0f, "%.1f m");
		}
	}
	// The look of the picture (the defaults change nothing).
	if (section("Colour grading", UI::Icon::Chart, UI::Color::Hex(0xF07A9A)))
	{
		if (ui.Button("Reset###grade_reset", { .Height = 22.0f, .Icon = UI::Icon::Refresh }))
		{
			const SceneEnvironment defaults;
			environment.Temperature = defaults.Temperature;
			environment.Tint = defaults.Tint;
			environment.Contrast = defaults.Contrast;
			environment.Saturation = defaults.Saturation;
			environment.Vignette = defaults.Vignette;
			environment.Lut.clear();
			environment.LutStrength = defaults.LutStrength;
		}
		ui.SliderFloat("Temperature", environment.Temperature, -1.0f, 1.0f);
		ui.SetTooltip("Cold (blue) to warm (orange)");
		ui.SliderFloat("Tint", environment.Tint, -1.0f, 1.0f);
		ui.SetTooltip("Green to magenta");
		ui.SliderFloat("Contrast", environment.Contrast, 0.5f, 2.0f);
		ui.SliderFloat("Saturation", environment.Saturation, 0.0f, 2.0f);
		ui.SetTooltip("0: black and white");
		ui.SliderFloat("Vignette", environment.Vignette, 0.0f, 1.0f);
		ui.SetTooltip("Darker corners");
		fileSlot("Colour table", "##lut", "Drop a .cube file", environment.Lut,
			[](std::string_view path) { return ColorLut::IsLutFile(path) || AssetManager::IsImageFile(path); });
		if (!environment.Lut.empty()) ui.SliderFloat("Table strength", environment.LutStrength, 0.0f, 1.0f);
	}
	// The room the audio sources' reverb echoes in.
	if (section("Sound", UI::Icon::Speaker, UI::Color::Hex(0xE8A33D)))
	{
		ui.SliderFloat("Reverb room", environment.ReverbRoom, 0.0f, 1.0f);
		ui.SetTooltip("Small room .. cave (for the Audio Sources with Reverb)");
		ui.SliderFloat("Reverb damping", environment.ReverbDamping, 0.0f, 1.0f);
		ui.SetTooltip("Hard, bright walls .. soft, dull ones");
		ui.SliderFloat("Echo delay", environment.EchoDelay, 0.02f, 2.0f, "%.2f s");
		ui.SetTooltip("Seconds between the repeats (for the Audio Sources with Echo)");
		ui.SliderFloat("Echo repeats", environment.EchoFeedback, 0.0f, 0.95f);
		ui.SetTooltip("How much of it each repeat keeps");
		ui.SliderFloat("Lows", environment.EqualizerLow, -24.0f, 12.0f, "%.1f dB");
		ui.SliderFloat("Mids", environment.EqualizerMid, -24.0f, 12.0f, "%.1f dB");
		ui.SliderFloat("Highs", environment.EqualizerHigh, -24.0f, 12.0f, "%.1f dB");
		ui.SetTooltip("The whole sound of the scene (under 250 Hz, between, over 4 kHz)");
	}
	ui.PopID();
}

void EditorLayer::DrawSceneContents(UI::Context& ui, bool docked)
{
	if (!docked)
	{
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

		ui.BeginRow();
		ui.LabelDim((m_Dirty ? "* " : "") + m_Settings.ScenePath);
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		if (ui.Button(m_ShowAssets ? "Hide assets" : "Assets", { .Height = 22.0f })) m_ShowAssets = !m_ShowAssets;
		ui.EndRow();
	}

	if (!docked) ui.LabelDim("Hierarchy");   // docked: the panel title says it
	DrawHierarchy(ui);

	if (docked && m_Scripts.GetErrors().empty()) return;   // (the menus, the keys and the status bar have the rest)
	if (!docked)
	{
		ui.BeginRow();
		if (ui.Button("New", { .Width = UI::Size::Grow() })) CreateEntity();
		if (ui.Button("Duplicate", { .Width = UI::Size::Grow() })) DuplicateSelected();
		if (ui.Button("Delete", { .Width = UI::Size::Grow() })) DeleteSelected();
		ui.EndRow();
	}

	// glTF / GLB import (paths: Models://, Assets:// or a disk path). Docked: the content browser.
	if (!docked)
	{
		ui.BeginRow();
		ui.InputText("###import", m_ImportPath, { .Placeholder = "Models://file.gltf" });
		if (ui.Button("Import", { .Height = 26.0f }))
		{
			ImportModel(m_ImportPath, IsPlaying() ? glm::vec3(0.0f) : m_EditorCamera.Target);
		}
		ui.EndRow();
	}

	ui.Separator();

	if (!IsPlaying() && !docked)
	{
		ui.BeginRow();
		const std::string undo = "Undo (" + std::to_string(m_History.GetUndoCount()) + ")###undo";
		const std::string redo = "Redo (" + std::to_string(m_History.GetRedoCount()) + ")###redo";
		if (ui.Button(undo, { .Width = UI::Size::Grow() })) Undo();
		if (ui.Button(redo, { .Width = UI::Size::Grow() })) Redo();
		ui.EndRow();
	}

	if (!docked)
	{
		ui.BeginRow();
		if (ui.Button("Save", { .Width = UI::Size::Grow(), .Primary = !IsPlaying() })) SaveScene();
		if (ui.Button("Load", { .Width = UI::Size::Grow() }) && ConfirmDiscard("load")) LoadScene();
		if (ui.Button("Reset", { .Width = UI::Size::Grow() }) && ConfirmDiscard("reset")) ResetScene();
		ui.EndRow();
	}
	if (!docked && !m_SceneStatus.empty())
	{
		ui.LabelDim((m_Dirty ? "* " : "") + m_SceneStatus + "  (Ctrl+S / Ctrl+L)");
	}

	if (!docked)
	{
		ui.Separator();
		ui.Toggle("Environment", m_ShowEnvironment);
		if (m_ShowEnvironment) DrawEnvironment(ui);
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
}



// Component section header with a remove button. Returns false once removed.
namespace
{
	template<typename T> const char* SerialName()
	{
		if constexpr (std::is_same_v<T, TransformComponent>) return "Transform";
		else if constexpr (std::is_same_v<T, MeshRendererComponent>) return "MeshRenderer";
		else if constexpr (std::is_same_v<T, CameraComponent>) return "Camera";
		else if constexpr (std::is_same_v<T, DirectionalLightComponent>) return "DirectionalLight";
		else if constexpr (std::is_same_v<T, PointLightComponent>) return "PointLight";
		else if constexpr (std::is_same_v<T, SpotLightComponent>) return "SpotLight";
		else if constexpr (std::is_same_v<T, ScriptComponent>) return "Script";
		else if constexpr (std::is_same_v<T, RigidbodyComponent>) return "Rigidbody";
		else if constexpr (std::is_same_v<T, AudioSourceComponent>) return "AudioSource";
		else if constexpr (std::is_same_v<T, ParticleEmitterComponent>) return "ParticleEmitter";
		else if constexpr (std::is_same_v<T, AnimationComponent>) return "Animation";
		else if constexpr (std::is_same_v<T, AnimatorComponent>) return "Animator";
		else if constexpr (std::is_same_v<T, SkinnedMeshComponent>) return "SkinnedMesh";
		else if constexpr (std::is_same_v<T, MorphTargetsComponent>) return "MorphTargets";
		else if constexpr (std::is_same_v<T, JointComponent>) return "Joint";
		else if constexpr (std::is_same_v<T, BoxColliderComponent>) return "BoxCollider";
		else if constexpr (std::is_same_v<T, MeshColliderComponent>) return "MeshCollider";
		else if constexpr (std::is_same_v<T, SphereColliderComponent>) return "SphereCollider";
		else if constexpr (std::is_same_v<T, CapsuleColliderComponent>) return "CapsuleCollider";
		else if constexpr (std::is_same_v<T, CharacterControllerComponent>) return "CharacterController";
		else if constexpr (std::is_same_v<T, NavAgentComponent>) return "NavAgent";
		else if constexpr (std::is_same_v<T, RotatingMovementComponent>) return "RotatingMovement";
		else if constexpr (std::is_same_v<T, ProjectileMovementComponent>) return "ProjectileMovement";
		else if constexpr (std::is_same_v<T, SpringArmComponent>) return "SpringArm";
		else if constexpr (std::is_same_v<T, TrailComponent>) return "Trail";
		else if constexpr (std::is_same_v<T, SplineComponent>) return "Spline";
		else if constexpr (std::is_same_v<T, SplineFollowerComponent>) return "SplineFollower";
		else if constexpr (std::is_same_v<T, RadialForceComponent>) return "RadialForce";
		else if constexpr (std::is_same_v<T, BillboardComponent>) return "Billboard";
		else if constexpr (std::is_same_v<T, TextRenderComponent>) return "TextRender";
		else if constexpr (std::is_same_v<T, TerrainComponent>) return "Terrain";
		else if constexpr (std::is_same_v<T, FoliageComponent>) return "Foliage";
		else if constexpr (std::is_same_v<T, WaterComponent>) return "Water";
		else if constexpr (std::is_same_v<T, ReflectionProbeComponent>) return "ReflectionProbe";
		else return "";
	}

	// Back to the component's defaults; the mesh of a renderer and a script's class stay
	// (they are what the component is for).
	template<typename T> void ResetComponent(Entity entity)
	{
		T& component = entity.GetComponent<T>();
		if constexpr (std::is_same_v<T, MeshRendererComponent>)
		{
			const Ref<Mesh> mesh = component.MeshAsset;
			component = T{};
			component.MeshAsset = mesh;
		}
		else if constexpr (std::is_same_v<T, ScriptComponent>)
		{
			// nothing to reset but the class
		}
		else
		{
			component = T{};
		}
	}
}

bool EditorLayer::FoldHeader(UI::Context& ui, const char* title, UI::Icon icon, UI::Color color, bool* menu)
{
	const UI::Theme& t = ui.GetTheme();
	const bool collapsed = m_CollapsedComponents.count(title) != 0;
	const std::string id = std::string("##fold_") + title;
	UI::BoxStyle bar;
	bar.Dir = UI::Direction::Row;
	bar.Width = UI::Size::Grow();
	bar.Height = UI::Size::Fixed(26.0f);
	bar.Pad = UI::Padding{ 6.0f, 0.0f, 3.0f, 0.0f };
	bar.Gap = 6.0f;
	bar.CrossAlign = UI::Align::Center;
	bar.Radius = 3.0f;
	bar.Background = ui.PeekInteraction(id).Hovered ? UI::Color::Lerp(t.Header, t.Widget, 0.7f) : t.Header;
	const UI::Interaction in = ui.BeginButtonBox(id, bar);
	const bool context = ui.IsLastItemRightClicked();
	if (menu) ui.SetTooltip("Click to fold - right-click or the dots: copy, paste, reset, remove");
	ui.Symbol(collapsed ? UI::Icon::CaretRight : UI::Icon::CaretDown, 10.0f, t.TextDim);
	ui.Symbol(icon, 15.0f, color);
	ui.Text(title, t.FontSize, UI::Color::Lerp(t.Text, t.Knob, m_LightTheme ? 0.0f : 0.6f));
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	bool dots = false;
	if (menu) dots = ui.Button(std::string("###more_") + title, { .Width = UI::Size::Fixed(22.0f), .Height = 20.0f, .Icon = UI::Icon::More, .Flat = true });
	ui.EndBox();
	if (menu) *menu = context || dots;
	if (in.Clicked && !dots)
	{
		if (collapsed) m_CollapsedComponents.erase(title);
		else m_CollapsedComponents.insert(title);
	}
	return !collapsed;
}

template<typename T>
void EditorLayer::OnComponentHeaderRightClick(UI::Context& ui, const char* title, bool removable)
{
	m_ContextComponent = SerialName<T>();
	m_ContextComponentTitle = title;
	m_ContextComponentRemovable = removable && !std::is_same_v<T, TransformComponent>;
	m_ContextComponentReset = [](Entity e) { if (e.HasComponent<T>()) ResetComponent<T>(e); };
	m_ContextComponentRemove = [](Entity e) { if constexpr (!std::is_same_v<T, TransformComponent>) { if (e.HasComponent<T>()) e.RemoveComponent<T>(); } };
	ui.OpenPopup("##component_menu");
}

void EditorLayer::DrawComponentMenu(UI::Context& ui)
{
	if (!ui.BeginPopup("##component_menu"))
	{
		return;
	}
	const std::vector<Entity> selection = GetSelection();
	const std::string many = selection.size() > 1 ? " (" + std::to_string(selection.size()) + " entities)" : "";
	ui.Text(m_ContextComponentTitle, 13.0f, ui.GetTheme().TextDim);
	if (ui.MenuItem("Copy values", {}, !selection.empty()))
	{
		m_ComponentClipboardName = m_ContextComponent;
		SceneSerializer::SaveComponent(m_Selected, m_ContextComponent, GetSerializerContext(), m_ComponentClipboard);
		m_SceneStatus = "Copied " + m_ContextComponentTitle + " values";
	}
	const bool canPaste = m_ComponentClipboardName == m_ContextComponent && !m_ComponentClipboard.is_null();
	if (ui.MenuItem("Paste values" + many, {}, canPaste))
	{
		for (Entity e : selection) SceneSerializer::LoadComponent(e, m_ContextComponent, m_ComponentClipboard, GetSerializerContext());
		m_SceneStatus = "Pasted " + m_ContextComponentTitle + " values";
	}
	if (ui.MenuItem("Reset" + many))
	{
		for (Entity e : selection) if (m_ContextComponentReset) m_ContextComponentReset(e);
	}
	if (m_ContextComponentRemovable && ui.MenuItem("Remove" + many))
	{
		for (Entity e : selection) if (m_ContextComponentRemove) m_ContextComponentRemove(e);
	}
	ui.EndPopup();
}

template<typename T>
bool EditorLayer::ComponentHeader(UI::Context& ui, const char* title, bool removable)
{
	// Foldable section (the fold state is per component type, like in Unity).
	const EditorStyle::Kind kind = EditorStyle::KindOfComponent(title);
	bool menu = false;
	const bool open = FoldHeader(ui, title, kind.Icon, kind.Color, &menu);
	if (menu) OnComponentHeaderRightClick<T>(ui, title, removable);
	return open && m_Selected.HasComponent<T>();
}

void EditorLayer::DrawInspectorWindow(UI::Context& ui)
{
	UI::WindowOptions options;
	options.Position = { 296.0f, 50.0f };
	options.Width = 320.0f;
	options.MaxHeight = 560.0f;

	if (!ui.BeginWindow("Inspector", nullptr, options))
	{
		return;
	}

	DrawInspectorContents(ui);
	ui.EndWindow();
}

void EditorLayer::DrawInspectorContents(UI::Context& ui)
{
	if (!m_Selected)
	{
		ui.LabelDim("Select an entity in the hierarchy or in the view");
		return;
	}
	if (m_SelectionSet.size() > 1)
	{
		DrawMultiInspector(ui);
		return;
	}

	// Per-entity widget ids: switching selection never carries a text edit over.
	ui.PushID(static_cast<int32>(entt::to_integral(m_Selected.GetHandle())));

	// What it is, on one line: shown or not, its kind, its name.
	{
		const EditorStyle::Kind kind = EditorStyle::KindOf(m_Selected);
		ui.BeginRow(6.0f);
		ui.Checkbox("###Active", m_Selected.GetComponent<TagComponent>().Active);
		ui.SetTooltip("Active. Off: not drawn, not clickable in the view, scripts paused - for its children too");
		ui.Symbol(kind.Icon, 18.0f, kind.Color);
		ui.InputText("###Name", m_Selected.GetComponent<TagComponent>().Name, { .MaxLength = 48 });
		ui.EndRow();
	}
	if (m_Selected.GetComponent<TagComponent>().Active && !m_Scene.IsActive(m_Selected))
	{
		ui.LabelDim("A parent is inactive: this entity is hidden too");
	}
	DrawPrefabHeader(ui);

	// Transform (rotation edited in degrees).
	if (ComponentHeader<TransformComponent>(ui, "Transform", false))   // false: folded
	{
		TransformComponent& t = m_Selected.GetTransform();
		ui.DragFloat3("Position", &t.Position.x, 0.02f);
		glm::vec3 degrees = glm::degrees(t.Rotation);
		if (ui.DragFloat3("Rotation", &degrees.x, 0.5f, "%.1f"))
		{
			t.Rotation = glm::radians(degrees);
		}
		ui.DragFloat3("Scale", &t.Scale.x, 0.01f);
	}

	if (m_Selected.HasComponent<MeshRendererComponent>() && ComponentHeader<MeshRendererComponent>(ui, "Mesh Renderer"))
	{
		ui.PushID("mesh");
		auto& renderer = m_Selected.GetComponent<MeshRendererComponent>();
		MeshLibrary& meshes = m_Assets->GetMeshes();
		const std::string current = meshes.FindName(renderer.MeshAsset);
		std::vector<std::string> names;
		for (const std::string& name : meshes.GetNames()) if (name.find('#') == std::string::npos) names.push_back(name);   // model parts: shown when used
		const size_t slash = current.find('#') != std::string::npos ? current.find_last_of('/') : std::string::npos;
		if (const int chosen = Combo(ui, "Mesh", current.empty() ? "None" : slash != std::string::npos ? current.substr(slash + 1) : current, names, current); chosen >= 0) renderer.MeshAsset = meshes.Get(names[static_cast<size_t>(chosen)]);

		// The material: this renderer's own, or a shared .tmat (drop one here; edits change it everywhere).
		{
			const UI::Theme& theme = ui.GetTheme();
			const bool hover = ui.IsDropHovered("##material_slot", "asset");
			UI::BoxStyle slot;
			slot.Dir = UI::Direction::Row;
			slot.Width = UI::Size::Grow();
			slot.Gap = 4.0f;
			slot.CrossAlign = UI::Align::Center;
			slot.Pad = UI::Padding::XY(8.0f, 4.0f);
			slot.Radius = theme.WidgetRadius;
			slot.Background = renderer.Material.empty() ? UI::Color(0.0f, 0.0f, 0.0f, 0.0f) : UI::Color::Hex(0x5CD6A9, 0.12f);
			slot.BorderWidth = 1.0f;
			slot.BorderColor = hover ? theme.Accent : renderer.Material.empty() ? theme.WidgetBorder : UI::Color::Hex(0x5CD6A9, 0.6f);
			ui.BeginBox("##material_slot", slot);
			if (renderer.Material.empty())
			{
				ui.LabelDim("Own material (drop a .tmat here)");
				ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
				if (ui.Button("Save as material###mat_save", { .Height = 24.0f }))
				{
					SaveMaterialAs(m_Selected, "Materials://" + m_Selected.GetName() + ".tmat");
				}
				ui.SetTooltip("Write this material to Materials://" + m_Selected.GetName() + ".tmat and share it");
			}
			else
			{
				const size_t slash = renderer.Material.find_last_of("/:");
				ui.LabelColored("Material: " + renderer.Material.substr(slash == std::string::npos ? 0 : slash + 1), UI::Color::Hex(0x5CD6A9));
				ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
				if (ui.Button("Unlink###mat_unlink", { .Height = 24.0f })) renderer.Material.clear();
				ui.SetTooltip("Keep these values as this renderer's own material");
			}
			ui.EndBox();
			UI::DragPayload dropped;
			if (ui.AcceptDrop("##material_slot", "asset", &dropped))
			{
				const std::string path = dropped.Data.substr(0, dropped.Data.find('\n'));
				if (path.size() > 5 && path.compare(path.size() - 5, 5, ".tmat") == 0) AssignMaterial(m_Selected, path);
				else m_SceneStatus = "Drop a .tmat material";
			}
			if (!renderer.Material.empty()) ui.LabelDim("Edits below change the material for every object using it");
		}

		ColorEdit(ui, "Colour", &renderer.Color.r);

		ui.SliderFloat("Metallic", renderer.Metallic, 0.0f, 1.0f);
		ui.SliderFloat("Roughness", renderer.Roughness, 0.0f, 1.0f);
		ColorEdit(ui, "Emissive", &renderer.Emissive.r);
		ui.DragFloat("Emissive strength", renderer.EmissiveStrength, 0.05f, 0.0f, 100.0f);

		// Transparency: the colour's alpha times the texture's.
		const std::vector<std::string> alphaNames = { "Opaque", "Cut-out", "See-through" };
		if (const int chosen = Combo(ui, "Surface", alphaNames[static_cast<size_t>(renderer.Alpha)], alphaNames,
			"Opaque: alpha ignored. Cut-out: holes where alpha is below the cutoff (leaves, fences). See-through: blended (glass, water); casts no shadow"); chosen >= 0) renderer.Alpha = static_cast<AlphaMode>(chosen);
		if (renderer.Alpha == AlphaMode::Mask) ui.SliderFloat("Alpha cutoff", renderer.AlphaCutoff, 0.0f, 1.0f);
		if (renderer.Alpha != AlphaMode::Opaque) ui.SliderFloat("Alpha", renderer.Color.a, 0.0f, 1.0f);
		ui.Checkbox("Double-sided", renderer.DoubleSided);
		ui.SetTooltip("Both faces drawn (leaves, cloth, a single-sided plane seen from below)");

		// Textures: pick a slot, then any loaded texture of the right kind (colour or
		// linear data), or load a file by path.
		ui.LabelDim("Textures");
		ui.BeginRow();
		for (size_t i = 0; i < kMaterialTextureSlots.size(); ++i)
		{
			if (i > 0 && i % 3 == 0) { ui.EndRow(); ui.BeginRow(); }   // three per row: fits narrow panels
			const MaterialTextureSlot& slot = kMaterialTextureSlots[i];

			// Each slot takes a texture dragged from the content browser.
			const std::string dropId = std::string("##slotdrop_") + slot.Key;
			const bool dropHover = ui.IsDropHovered(dropId, "asset") && AssetManager::IsImageFile(ui.GetDragPayload()->Data.substr(0, ui.GetDragPayload()->Data.find('\n')));
			UI::BoxStyle dropBox;
			dropBox.Width = UI::Size::Grow();
			dropBox.Radius = ui.GetTheme().WidgetRadius;
			dropBox.BorderColor = ui.GetTheme().Accent;
			dropBox.BorderWidth = dropHover ? 2.0f : 0.0f;
			ui.BeginBox(dropId, dropBox);
			std::string label = std::string(slot.Label) + (renderer.*slot.Member ? " *" : "") + "###slot_" + slot.Key;
			if (ui.Button(label, { .Width = UI::Size::Grow(), .Primary = i == m_TextureSlot, .Height = 24.0f }))
			{
				m_TextureSlot = i;
			}
			ui.EndBox();

			UI::DragPayload dropped;
			if (ui.AcceptDrop(dropId, "asset", &dropped) && AssetManager::IsImageFile(dropped.Data = dropped.Data.substr(0, dropped.Data.find('\n'))))
			{
				if (Ref<RHITexture> texture = m_Assets->LoadTexture(slot.SRGB ? dropped.Data : AssetManager::LinearName(dropped.Data)))
				{
					renderer.*slot.Member = texture;
					m_TextureSlot = i;
				}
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
		int inRow = 1;   // "None" is the first
		for (const std::string& name : textures.GetNames())
		{
			if (AssetManager::IsLinearName(name) == slot.SRGB) continue;
			if (inRow++ == 3) { ui.EndRow(); ui.BeginRow(); inRow = 2; }   // this one starts the new row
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
		// A shared material takes the edits made here, for every object using it (saved shortly).
		if (!renderer.Material.empty())
		{
			if (auto it = m_Materials.find(renderer.Material); it != m_Materials.end() && !it->second.Failed && !MaterialAsset::SameParams(renderer, it->second.Params))
			{
				it->second.Params = renderer;
				it->second.DirtyFor = 0.0f;
			}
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
		ColorEdit(ui, "Colour", &light.Color.r);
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
		ColorEdit(ui, "Colour", &light.Color.r);
		ui.DragFloat("Intensity", light.Intensity, 0.05f, 0.0f, 200.0f);
		ui.DragFloat("Range", light.Range, 0.05f, 0.1f, 200.0f);
		ui.Checkbox("Cast shadows", light.CastShadows);
		ui.SetTooltip("Shadows all around (six maps): the costliest light, keep a few (the nearest get them)");
		ui.PopID();
	}

	if (m_Selected.HasComponent<SpotLightComponent>() && ComponentHeader<SpotLightComponent>(ui, "Spot Light"))
	{
		ui.PushID("spot");
		auto& light = m_Selected.GetComponent<SpotLightComponent>();
		ColorEdit(ui, "Colour", &light.Color.r);
		ui.DragFloat("Intensity", light.Intensity, 0.05f, 0.0f, 200.0f);
		ui.DragFloat("Range", light.Range, 0.05f, 0.1f, 200.0f);
		float inner = glm::degrees(light.InnerAngle);
		float outer = glm::degrees(light.OuterAngle);
		if (ui.SliderFloat("Inner angle", inner, 0.0f, 89.0f, "%.0f")) light.InnerAngle = glm::radians(std::min(inner, outer));
		if (ui.SliderFloat("Outer angle", outer, 1.0f, 89.0f, "%.0f")) light.OuterAngle = glm::radians(std::max(outer, inner));
		ui.Checkbox("Cast shadows", light.CastShadows);
		ui.SetTooltip("Shadows in the cone (one map); the nearest lights get them first");
		ui.PopID();
	}

	if (m_Selected.HasComponent<AnimatorComponent>() && ComponentHeader<AnimatorComponent>(ui, "Animator"))
	{
		ui.PushID("animator");
		auto& animator = m_Selected.GetComponent<AnimatorComponent>();
		ui.LabelDim(animator.ModelPath.empty() ? std::string("No model") : animator.ModelPath);
		const ModelAnimation* clip = ModelAnimator::FindClip(animator);
		// A menu of what can be played: the blend trees, then the model's clips.
		auto motionMenu = [&](const char* label, const std::string& id, const std::string& current, bool trees, auto&& choose)
		{
			ui.BeginProperty(label);
			const bool known = ModelAnimator::HasMotion(animator, current);
			const std::string text = current.empty() ? std::string("None") : known ? current : current + " (missing)";
			if (ui.Button(text + "###" + id, { .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true, .TrailIcon = UI::Icon::ChevronDown })) ui.OpenPopup("##menu_" + id);
			ui.EndProperty();
			if (!ui.BeginPopup("##menu_" + id)) return;
			if (trees)
			{
				for (const AnimatorBlendTree& tree : animator.BlendTrees)
				{
					if (!tree.Name.empty() && ui.MenuItem(tree.Name + "  (blend)")) { choose(std::string(tree.Name)); ui.CloseCurrentPopup(); }
				}
			}
			if (animator.Clips)
			{
				for (const ModelAnimation& option : *animator.Clips)
				{
					char line[160];
					std::snprintf(line, sizeof(line), "%s  (%.2f s)", option.Name.c_str(), option.Duration);
					if (ui.MenuItem(line)) { choose(option.Name); ui.CloseCurrentPopup(); }
				}
			}
			if (!animator.Clips || animator.Clips->empty()) ui.LabelDim("The model has no clips");
			ui.EndPopup();
		};
		// With states, they say what plays: here is the way to their graph.
		const bool machine = !animator.States.empty();
		if (ui.Button(machine ? "Open the state graph###animator_graph" : "Make a state machine...###animator_graph", { .Width = UI::Size::Grow(), .Primary = machine, .Height = 26.0f }))
		{
			m_ShowAnimator = true;
			m_AnimatorEntity = m_Selected.GetUUID();
		}
		ui.SetTooltip("States (idle, walk, jump...) and what leads from one to the next");
		if (machine) ui.LabelDim(std::to_string(animator.States.size()) + " states, " + std::to_string(animator.Transitions.size()) + " transitions" + (animator.State.empty() ? std::string() : "  -  now: " + animator.State));
		else motionMenu("Plays", "animator_clip", animator.Clip.empty() && clip ? clip->Name : animator.Clip, true, [&](const std::string& name)
		{
			if (IsPlaying()) animator.CrossFade(name);   // blended over the cross-fade time
			else animator.Clip = name;
		});
		ui.Checkbox("Play on start", animator.PlayOnStart);
		if (!machine) ui.Checkbox("Loop", animator.Loop);
		ui.DragFloat("Speed", animator.Speed, 0.01f, -10.0f, 10.0f);
		ui.SetTooltip("1: as authored; negative: backwards");
		ui.DragFloat("Cross-fade (s)", animator.CrossFadeTime, 0.01f, 0.0f, 5.0f);
		ui.SetTooltip("How long a change of clip blends from the old one (scripts: CrossFade(\"Run\"))");
		if (IsPlaying())
		{
			ui.BeginRow();
			if (ui.Button(animator.Playing ? "Stop###animator_stop" : "Play###animator_play", { .Width = UI::Size::Grow(), .Height = 24.0f }))
			{
				if (animator.Playing) animator.Stop();
				else animator.Play();
			}
			ui.EndRow();
			if (animator.Length > 0.0f)
			{
				char text[64];
				std::snprintf(text, sizeof(text), "%.2f / %.2f s", animator.Time, animator.Length);
				ui.LabelDim(text);
			}
		}
		else
		{
			ui.LabelDim("Scripts: Get<AnimatorComponent>().CrossFade(\"Run\")");
		}

		// The blend trees' parameters, to try them (scripts: SetFloat).
		std::vector<std::string> parameters;
		for (const AnimatorBlendTree& tree : animator.BlendTrees)
		{
			for (const std::string& name : { tree.ParameterX, tree.ParameterY })
			{
				if (!name.empty() && std::find(parameters.begin(), parameters.end(), name) == parameters.end()) parameters.push_back(name);
			}
		}

		// ---- Blend trees: several clips mixed by one or two parameters ----
		ui.Separator();
		ui.BeginRow();
		ui.LabelDim("Blend trees");
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		if (ui.Button("Add###add_tree", { .Height = 22.0f, .Icon = UI::Icon::Plus }))
		{
			AnimatorBlendTree tree;
			tree.Name = "Blend " + std::to_string(animator.BlendTrees.size() + 1);
			animator.BlendTrees.push_back(std::move(tree));
		}
		ui.SetTooltip("Idle, walk and run along a Speed, or walks in every direction in the plane of two parameters");
		ui.EndRow();
		for (const std::string& name : parameters)
		{
			float value = animator.GetFloat(name);
			if (ui.DragFloat(name + " now###parameter_" + name, value, 0.01f)) animator.SetFloat(name, value);
			ui.SetTooltip("Scripts: SetFloat(\"" + name + "\", value)");
		}
		int removeTree = -1;
		for (size_t t = 0; t < animator.BlendTrees.size(); ++t)
		{
			AnimatorBlendTree& tree = animator.BlendTrees[t];
			ui.PushID("tree" + std::to_string(t));
			ui.InputText("Name", tree.Name, { .MaxLength = 48 });
			ui.InputText("Parameter", tree.ParameterX, { .MaxLength = 48 });
			ui.InputText("Second", tree.ParameterY, { .Placeholder = "(none)", .MaxLength = 48 });
			ui.SetTooltip("A second parameter puts the clips in a plane: X and Z speeds, for example");
			const std::vector<float> shares = ModelAnimator::BlendWeights(tree, animator.GetFloat(tree.ParameterX), animator.GetFloat(tree.ParameterY));
			int removeClip = -1;
			for (size_t c = 0; c < tree.Clips.size(); ++c)
			{
				AnimatorBlendTree::Entry& entry = tree.Clips[c];
				ui.PushID(static_cast<int32>(c));
				char share[32];
				std::snprintf(share, sizeof(share), "%3.0f %%", (c < shares.size() ? shares[c] : 0.0f) * 100.0f);
				motionMenu(share, "entry", entry.Clip, false, [&](const std::string& name) { entry.Clip = name; });
				ui.BeginProperty("   at");
				ui.DragFloat("###x", entry.X, 0.01f);
				if (!tree.ParameterY.empty()) ui.DragFloat("###y", entry.Y, 0.01f);
				if (ui.Button("###remove_entry", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close })) removeClip = static_cast<int>(c);
				ui.EndProperty();
				ui.PopID();
			}
			if (removeClip >= 0) tree.Clips.erase(tree.Clips.begin() + removeClip);
			ui.BeginRow();
			if (ui.Button("Add clip", { .Width = UI::Size::Grow(), .Height = 22.0f })) tree.Clips.push_back({ "", tree.Clips.empty() ? 0.0f : tree.Clips.back().X + 1.0f, 0.0f });
			if (ui.Button("Remove blend", { .Width = UI::Size::Grow(), .Height = 22.0f })) removeTree = static_cast<int>(t);
			ui.EndRow();
			ui.PopID();
		}
		if (removeTree >= 0) animator.BlendTrees.erase(animator.BlendTrees.begin() + removeTree);

		// ---- Layers: other motions over it ----
		ui.Separator();
		ui.BeginRow();
		ui.LabelDim("Layers");
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		if (ui.Button("Add###add_layer", { .Height = 22.0f, .Icon = UI::Icon::Plus }))
		{
			AnimatorLayer layer;
			layer.Name = "Layer " + std::to_string(animator.Layers.size() + 1);
			animator.Layers.push_back(std::move(layer));
		}
		ui.SetTooltip("A motion over the main one, on the whole body or from one bone on: waving while walking");
		ui.EndRow();
		int removeLayer = -1;
		for (size_t l = 0; l < animator.Layers.size(); ++l)
		{
			AnimatorLayer& layer = animator.Layers[l];
			ui.PushID("layer" + std::to_string(l));
			ui.InputText("Name", layer.Name, { .MaxLength = 48 });
			motionMenu("Plays", "motion", layer.Motion, true, [&](const std::string& name) { layer.Motion = name; layer.Time = layer.Length = 0.0f; });
			ui.BeginProperty("From bone");
			if (ui.Button((layer.Mask.empty() ? std::string("Everything") : layer.Mask) + "###mask", { .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true, .TrailIcon = UI::Icon::ChevronDown })) ui.OpenPopup("##masks");
			ui.SetTooltip("The layer moves this bone and what hangs from it");
			ui.EndProperty();
			if (ui.BeginPopup("##masks"))
			{
				if (ui.MenuItem("Everything")) { layer.Mask.clear(); ui.CloseCurrentPopup(); }
				for (uint64 id : animator.Nodes)
				{
					Entity node = m_Scene.FindEntityByUUID(id);
					if (node && ui.MenuItem(node.GetName() + "###" + std::to_string(id))) { layer.Mask = node.GetName(); ui.CloseCurrentPopup(); }
				}
				ui.EndPopup();
			}
			ui.SliderFloat("Weight", layer.Weight, 0.0f, 1.0f);
			ui.DragFloat("Speed", layer.Speed, 0.01f, -10.0f, 10.0f);
			ui.Checkbox("Additive", layer.Additive);
			ui.SetTooltip("Added to what is under it (what changes since its first frame) instead of in its place");
			ui.Checkbox("Loop", layer.Loop);
			ui.Checkbox("Play on start", layer.PlayOnStart);
			ui.BeginRow();
			if (IsPlaying() && ui.Button(layer.Playing ? "Stop###layer_play" : "Play###layer_play", { .Width = UI::Size::Grow(), .Height = 22.0f }))
			{
				if (layer.Playing) animator.StopLayer(layer.Name);
				else animator.PlayLayer(layer.Name);
			}
			if (ui.Button("Remove layer", { .Width = UI::Size::Grow(), .Height = 22.0f })) removeLayer = static_cast<int>(l);
			ui.EndRow();
			ui.PopID();
		}
		if (removeLayer >= 0) animator.Layers.erase(animator.Layers.begin() + removeLayer);

		// ---- Root motion, and IK: the animation and the world ----
		ui.Separator();
		ui.Checkbox("Root motion", animator.RootMotion);
		ui.SetTooltip("The clips' own walk moves the entity (its Character Controller, if it has one): for clips that travel, not for those that walk on the spot");
		if (animator.RootMotion)
		{
			ui.Checkbox("Turns too", animator.RootMotionTurns);
			ui.SetTooltip("The clips' turns around the up axis turn the entity (a turn on the spot, a curved walk). Off: they stay on the bone (a walk's sway)");
		}
		ui.BeginRow();
		ui.LabelDim("Inverse kinematics");
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		if (ui.Button("Add###add_ik", { .Height = 22.0f, .Icon = UI::Icon::Plus })) animator.IK.push_back({});
		ui.SetTooltip("Feet on uneven ground, a hand on something, a head that follows someone");
		ui.EndRow();
		int removeIK = -1;
		for (size_t k = 0; k < animator.IK.size(); ++k)
		{
			AnimatorIK& ik = animator.IK[k];
			ui.PushID("ik" + std::to_string(k));
			const std::vector<std::string> kinds = { "Foot on the ground", "Hand to a target", "Look at a target" };
			if (const int chosen = Combo(ui, "Does", kinds[static_cast<size_t>(ik.Does)], kinds); chosen >= 0) ik.Does = static_cast<AnimatorIK::Kind>(chosen);
			std::vector<std::string> names;
			for (uint64 id : animator.Nodes) if (Entity node = m_Scene.FindEntityByUUID(id)) names.push_back(node.GetName());
			if (const int chosen = Combo(ui, "Bone", ik.Bone.empty() ? "Choose..." : ik.Bone, names, "The foot, the hand or the head itself: the two bones above a foot or a hand bend"); chosen >= 0) ik.Bone = names[static_cast<size_t>(chosen)];
			if (ik.Does != AnimatorIK::Kind::Ground)
			{
				const Entity target = ik.Target ? m_Scene.FindEntityByUUID(ik.Target) : Entity();
				UI::BoxStyle slot;
				slot.Dir = UI::Direction::Column;
				slot.Width = UI::Size::Grow();
				slot.Radius = ui.GetTheme().WidgetRadius;
				slot.BorderWidth = 1.0f;
				slot.BorderColor = ui.IsDropHovered("##ik_target", "entity") ? ui.GetTheme().Accent : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
				ui.BeginBox("##ik_target", slot);
				ui.BeginProperty("Target");
				ui.Button((target ? target.GetName() : ik.Target ? std::string("Missing entity") : std::string("None (drop an entity)")) + "###ik_target_name", { .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true, .Dim = !target });
				if (ik.Target && ui.Button("###ik_target_clear", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close })) ik.Target = 0;
				ui.EndProperty();
				ui.EndBox();
				UI::DragPayload dropped;
				if (ui.AcceptDrop("##ik_target", "entity", &dropped)) ik.Target = std::strtoull(dropped.Data.c_str(), nullptr, 10);
				ui.SetTooltip("Scripts: Get<AnimatorComponent>().FindIK(\"Head\")->Target = entity.GetUUID()");
			}
			ui.SliderFloat("Weight", ik.Weight, 0.0f, 1.0f);
			if (ik.Does == AnimatorIK::Kind::Ground)
			{
				ui.DragFloat("Reach", ik.Distance, 0.01f, 0.05f, 2.0f, "%.2f m");
				ui.SetTooltip("How far above or below the feet the ground is looked for");
			}
			if (ik.Does == AnimatorIK::Kind::Look) ui.SliderFloat("Furthest", ik.Limit, 10.0f, 120.0f, "%.0f deg");
			if (ui.Button("Remove", { .Width = UI::Size::Grow(), .Height = 22.0f })) removeIK = static_cast<int>(k);
			ui.PopID();
		}
		if (removeIK >= 0) animator.IK.erase(animator.IK.begin() + removeIK);

		// ---- Events: what the scripts hear at a point of a clip ----
		ui.Separator();
		ui.BeginRow();
		ui.LabelDim("Events");
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		if (ui.Button("Add###add_event", { .Height = 22.0f, .Icon = UI::Icon::Plus })) animator.Events.push_back({ animator.Events.empty() ? (clip ? clip->Name : std::string()) : animator.Events.back().Clip, 0.0f, "Step" });
		ui.SetTooltip("A footstep, the hit of a sword... Scripts: void OnAnimationEvent(const std::string& name) override");
		ui.EndRow();
		int removeEvent = -1;
		for (size_t e = 0; e < animator.Events.size(); ++e)
		{
			AnimatorEvent& event = animator.Events[e];
			ui.PushID("event" + std::to_string(e));
			motionMenu("In", "event_clip", event.Clip, false, [&](const std::string& name) { event.Clip = name; });
			ui.BeginProperty("Says");
			ui.InputText("###event_name", event.Name, { .Placeholder = "Name", .MaxLength = 48 });
			if (ui.Button("###remove_event", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close })) removeEvent = static_cast<int>(e);
			ui.EndProperty();
			ui.SliderFloat("At", event.Time, 0.0f, 1.0f);
			ui.SetTooltip("0: the clip's start, 1: its end");
			ui.PopID();
		}
		if (removeEvent >= 0) animator.Events.erase(animator.Events.begin() + removeEvent);
		ui.PopID();
	}

	if (m_Selected.HasComponent<MorphTargetsComponent>() && ComponentHeader<MorphTargetsComponent>(ui, "Morph Targets"))
	{
		ui.PushID("morph");
		auto& morph = m_Selected.GetComponent<MorphTargetsComponent>();
		const auto* renderer = m_Selected.TryGetComponent<MeshRendererComponent>();
		for (size_t i = 0; i < morph.Weights.size(); ++i)
		{
			const bool named = renderer && renderer->MeshAsset && i < renderer->MeshAsset->GetMorphNames().size();
			const float before = morph.Weights[i];
			if (!ui.SliderFloat((named ? renderer->MeshAsset->GetMorphNames()[i] : "Target " + std::to_string(i)) + "###target" + std::to_string(i), morph.Weights[i], 0.0f, 1.0f) || morph.Weights[i] == before) continue;
			// A mesh of several materials is several entities: the same shape for all.
			if (Entity parent = m_Selected.GetParent(); parent && !parent.HasComponent<MeshRendererComponent>())
			{
				for (entt::entity sibling : parent.GetChildren())
				{
					auto* other = m_Scene.Wrap(sibling).TryGetComponent<MorphTargetsComponent>();
					if (other && other->Weights.size() == morph.Weights.size()) other->Weights[i] = morph.Weights[i];
				}
			}
		}
		if (morph.Weights.empty()) ui.LabelDim("The mesh has no morph targets");
		ui.PopID();
	}

	if (m_Selected.HasComponent<SkinnedMeshComponent>() && ComponentHeader<SkinnedMeshComponent>(ui, "Skinned Mesh"))
	{
		const auto& skin = m_Selected.GetComponent<SkinnedMeshComponent>();
		size_t missing = 0;
		for (uint64 id : skin.Joints) missing += !m_Scene.FindEntityByUUID(id);
		ui.LabelDim(std::to_string(skin.Joints.size()) + " joints" + (missing ? ", " + std::to_string(missing) + " missing" : std::string()));
		ui.SetTooltip("Deformed on the GPU by the joint entities (bones): move or animate them to bend the mesh");
	}

	if (m_Selected.HasComponent<AnimationComponent>() && ComponentHeader<AnimationComponent>(ui, "Animation"))
	{
		ui.PushID("animation");
		auto& a = m_Selected.GetComponent<AnimationComponent>();
		const float length = Animation::Length(a);
		// Timeline: scrub to preview (edit mode); "Key" stores the current transform at that time.
		if (IsPlaying())
		{
			ui.LabelDim(std::string(a.Playing ? "Playing" : "Stopped") + std::format("  {:.2f} s / {:.2f} s", Animation::ClipTime(a, a.Time), length));
			ui.BeginRow();
			if (ui.Button(a.Playing ? "Stop###anim_play" : "Play###anim_play", { .Width = UI::Size::Grow(), .Height = 24.0f })) a.Playing ? a.Stop() : a.Play();
			ui.EndRow();
		}
		else
		{
			const float timelineEnd = std::max(length + 1.0f, 2.0f);
			if (ui.SliderFloat("Time", m_AnimationPreview, 0.0f, timelineEnd, "%.2f s"))
			{
				TransformComponent sampled;
				if (Animation::Sample(a, m_AnimationPreview, sampled))
				{
					auto& t = m_Selected.GetTransform();
					t.Position = sampled.Position;
					t.Rotation = sampled.Rotation;
					t.Scale = sampled.Scale;
				}
			}
			ui.SetTooltip("Scrub to preview; move / turn / scale the entity, then Key to record it at this time");
			ui.BeginRow();
			if (ui.Button("Key###anim_key", { .Width = UI::Size::Grow(), .Primary = true, .Height = 24.0f }))
			{
				Animation::AddKey(a, m_AnimationPreview, m_Selected.GetTransform());
				m_AnimationPreview = std::min(m_AnimationPreview + 1.0f, 600.0f);   // ready for the next key
			}
			ui.SetTooltip("Record the current transform at this time (replaces a key at the same time)");
			if (ui.Button("Clear###anim_clear", { .Width = UI::Size::Grow(), .Height = 24.0f }) && !a.Keys.empty()) a.Keys.clear();
			ui.EndRow();
		}
		// The keys: jump to one, change its time, remove it.
		for (size_t i = 0; i < a.Keys.size(); ++i)
		{
			auto& key = a.Keys[i];
			ui.PushID(static_cast<int32>(i));
			ui.BeginRow();
			if (ui.Button(std::format("Key {}###go", i + 1), { .Width = UI::Size::Fixed(70.0f), .Height = 22.0f }) && !IsPlaying())
			{
				m_AnimationPreview = key.Time;
				auto& t = m_Selected.GetTransform();
				t.Position = key.Position;
				t.Rotation = key.Rotation;
				t.Scale = key.Scale;
			}
			ui.SetTooltip("Go to this key");
			if (ui.DragFloat("###time", key.Time, 0.01f, 0.0f, 600.0f, "%.2f s"))
			{
				std::sort(a.Keys.begin(), a.Keys.end(), [](const auto& x, const auto& y) { return x.Time < y.Time; });
			}
			const bool remove = ui.Button("###remove", { .Width = UI::Size::Fixed(24.0f), .Height = 22.0f, .Icon = UI::Icon::Close });
			ui.EndRow();
			ui.PopID();
			if (remove)
			{
				a.Keys.erase(a.Keys.begin() + static_cast<std::ptrdiff_t>(i));
				break;
			}
		}
		if (a.Keys.empty()) ui.LabelDim("No keys yet: place the entity, then Key");
		ui.BeginRow();
		const char* modes[] = { "Once", "Loop", "Ping-pong" };
		for (int m = 0; m < 3; ++m)
		{
			if (ui.Button(modes[m], { .Width = UI::Size::Grow(), .Primary = static_cast<int>(a.Mode) == m, .Height = 22.0f })) a.Mode = static_cast<AnimationComponent::PlayMode>(m);
		}
		ui.EndRow();
		ui.DragFloat("Speed", a.Speed, 0.01f, 0.0f, 20.0f);
		ui.Checkbox("Smooth (ease in / out)", a.Smooth);
		ui.Checkbox("Play on start", a.PlayOnStart);
		ui.PopID();
	}

	if (m_Selected.HasComponent<ParticleEmitterComponent>() && ComponentHeader<ParticleEmitterComponent>(ui, "Particle System"))
	{
		ui.PushID("particles");
		auto& e = m_Selected.GetComponent<ParticleEmitterComponent>();
		const auto* state = m_Selected.TryGetComponent<ParticleStateComponent>();
		ui.BeginRow();
		if (ui.Button("Preset###particle_preset", { .Width = UI::Size::Grow(), .Height = 24.0f, .TrailIcon = UI::Icon::ChevronDown })) ui.OpenPopup("##particle_presets");
		ui.SetTooltip("Start from ready-made settings");
		if (ui.Button("Restart###particle_restart", { .Width = UI::Size::Grow(), .Height = 24.0f })) Particles::Restart(m_Selected);
		if (ui.Button("Burst###particle_burst", { .Width = UI::Size::Grow(), .Height = 24.0f })) e.Emit(std::max(e.Burst, 20));
		ui.SetTooltip("Emit a burst now (scripts: Emit(count))");
		ui.EndRow();
		if (ui.BeginPopup("##particle_presets"))
		{
			for (const char* name : Particles::PresetNames())
			{
				if (ui.MenuItem(name))
				{
					Particles::ApplyPreset(e, name);
					Particles::Restart(m_Selected);
					ui.CloseCurrentPopup();
				}
			}
			ui.EndPopup();
		}
		ui.LabelDim(std::to_string(state ? state->Particles.size() : 0) + " particles");

		ui.Checkbox("Playing", e.Playing);
		ui.Checkbox("Loop", e.Loop);
		ui.DragFloat("Duration", e.Duration, 0.05f, 0.0f, 600.0f);
		ui.DragFloat("Rate (/s)", e.Rate, 0.5f, 0.0f, 10000.0f);
		float burst = static_cast<float>(e.Burst);
		if (ui.DragFloat("Burst", burst, 0.5f, 0.0f, 10000.0f, "%.0f")) e.Burst = static_cast<int>(burst);
		float maximum = static_cast<float>(e.MaxParticles);
		if (ui.DragFloat("Max particles", maximum, 5.0f, 1.0f, 100000.0f, "%.0f")) e.MaxParticles = static_cast<int>(maximum);
		ui.DragFloat("Lifetime min", e.LifetimeMin, 0.02f, 0.01f, 120.0f);
		ui.DragFloat("Lifetime max", e.LifetimeMax, 0.02f, 0.01f, 120.0f);
		ui.DragFloat("Speed min", e.SpeedMin, 0.05f, 0.0f, 500.0f);
		ui.DragFloat("Speed max", e.SpeedMax, 0.05f, 0.0f, 500.0f);
		ui.SliderFloat("Cone angle", e.ConeAngle, 0.0f, 180.0f, "%.0f");
		ui.DragFloat("Spawn radius", e.SpawnRadius, 0.01f, 0.0f, 500.0f);
		ui.DragFloat("Size start", e.SizeStart, 0.005f, 0.0f, 100.0f, "%.3f");
		ui.DragFloat("Size end", e.SizeEnd, 0.005f, 0.0f, 100.0f, "%.3f");
		ui.SliderFloat("Size random", e.SizeRandom, 0.0f, 1.0f);
		ui.DragFloat("Spin", e.Spin, 0.05f, 0.0f, 50.0f);
		ColorEdit(ui, "Colour start", &e.ColorStart.r);
		ui.SliderFloat("Alpha start", e.ColorStart.a, 0.0f, 1.0f);
		ColorEdit(ui, "Colour end", &e.ColorEnd.r);
		ui.SliderFloat("Alpha end", e.ColorEnd.a, 0.0f, 1.0f);
		ui.DragFloat("Intensity", e.Intensity, 0.05f, 0.0f, 100.0f);
		ui.SetTooltip("Above 1 the particles glow through the bloom (fire, sparks)");
		ui.DragFloat("Gravity", e.Gravity, 0.01f, -10.0f, 10.0f);
		ui.SetTooltip("Share of the world's gravity; negative: they rise");
		ui.DragFloat("Drag", e.Drag, 0.01f, 0.0f, 50.0f);
		ui.Checkbox("Additive (light)", e.Additive);
		ui.SetTooltip("On: they add light (fire, sparks, magic). Off: they cover what is behind (smoke, water, snow)");
		ui.Checkbox("World space", e.WorldSpace);
		ui.SetTooltip("On: particles stay where they were emitted when the entity moves (trails). Off: they move with it");
		ui.PopID();
	}

	if (m_Selected.HasComponent<AudioSourceComponent>() && ComponentHeader<AudioSourceComponent>(ui, "Audio Source"))
	{
		ui.PushID("audio");
		auto& source = m_Selected.GetComponent<AudioSourceComponent>();
		const UI::Theme& theme = ui.GetTheme();
		// The clip: typed, or dropped from the content browser; a button to listen to it.
		const bool dropHover = ui.IsDropHovered("##audio_clip", "asset");
		UI::BoxStyle row;
		row.Dir = UI::Direction::Row;
		row.Width = UI::Size::Grow();
		row.Gap = 4.0f;
		row.CrossAlign = UI::Align::Center;
		row.Radius = theme.WidgetRadius;
		row.BorderWidth = 1.0f;
		row.BorderColor = dropHover ? theme.Accent : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
		ui.BeginBox("##audio_clip", row);
		ui.InputText("###clip", source.Clip, { .Placeholder = "Audio://sound.wav or .ogg (drop a file here)" });
		const bool previewing = IsPreviewing(source.Clip);
		if (ui.Button(previewing ? "Stop###audio_preview" : "Play###audio_preview", { .Height = 26.0f }) && !source.Clip.empty())
		{
			PreviewSound(previewing ? std::string() : source.Clip);
		}
		ui.SetTooltip("Listen to the clip (edit mode)");
		ui.EndBox();
		UI::DragPayload dropped;
		if (ui.AcceptDrop("##audio_clip", "asset", &dropped))
		{
			const std::string path = dropped.Data.substr(0, dropped.Data.find('\n'));
			if (path.size() > 4 && (path.compare(path.size() - 4, 4, ".wav") == 0 || path.compare(path.size() - 4, 4, ".ogg") == 0)) source.Clip = path;
			else m_SceneStatus = "Drop a .wav or .ogg file";
		}
		if (auto clip = source.Clip.empty() ? nullptr : Application::Get().GetAudio().LoadClip(source.Clip))
		{
			char text[96];
			std::snprintf(text, sizeof(text), "%.1f s, %u Hz, %s%s", clip->GetDuration(), clip->SampleRate, clip->Channels == 2 ? "stereo" : "mono", clip->IsStreamed() ? ", decoded as it plays" : "");
			ui.LabelDim(text);
		}
		ui.SliderFloat("Volume", source.Volume, 0.0f, 2.0f);
		ui.SliderFloat("Pitch", source.Pitch, 0.1f, 3.0f);
		ui.Checkbox("Loop", source.Loop);
		ui.Checkbox("Play on start", source.PlayOnStart);
		ui.SetTooltip("Starts when the game starts (or when the entity appears / is activated while playing)");
		ui.Checkbox("3D (spatial)", source.Spatial);
		ui.SetTooltip("Quieter with distance and panned left / right from the camera; off: heard the same everywhere (music, ambience)");
		if (source.Spatial)
		{
			ui.DragFloat("Min distance", source.MinDistance, 0.05f, 0.01f, 1000.0f);
			ui.DragFloat("Max distance", source.MaxDistance, 0.1f, 0.1f, 5000.0f);
			source.MaxDistance = std::max(source.MaxDistance, source.MinDistance + 0.1f);
		}
		// Effects (change live while playing).
		bool lowPass = source.LowPass < 20000.0f;
		if (ui.Checkbox("Low-pass", lowPass)) source.LowPass = lowPass ? 1500.0f : 22000.0f;
		ui.SetTooltip("Cuts the highs: muffled, behind a wall, under water");
		if (lowPass)
		{
			ui.DragFloat("Cutoff", source.LowPass, 10.0f, 20.0f, 19999.0f, "%.0f Hz");
			source.LowPass = std::clamp(source.LowPass, 20.0f, 19999.0f);
		}
		bool highPass = source.HighPass > 20.0f;
		if (ui.Checkbox("High-pass", highPass)) source.HighPass = highPass ? 600.0f : 10.0f;
		ui.SetTooltip("Cuts the lows: thin, a radio, a telephone");
		if (highPass)
		{
			ui.DragFloat("Cut below", source.HighPass, 10.0f, 21.0f, 15000.0f, "%.0f Hz");
			source.HighPass = std::clamp(source.HighPass, 21.0f, 15000.0f);
		}
		ui.SliderFloat("Reverb", source.Reverb, 0.0f, 1.0f);
		ui.SetTooltip("How much echoes in the scene's room (its size: World > Sound)");
		ui.SliderFloat("Echo", source.Echo, 0.0f, 1.0f);
		ui.SetTooltip("How much repeats, as in a canyon (the delay: World > Sound)");
		ui.PopID();
	}

	if (m_Selected.HasComponent<RigidbodyComponent>() && ComponentHeader<RigidbodyComponent>(ui, "Rigidbody"))
	{
		ui.PushID("rigidbody");
		auto& body = m_Selected.GetComponent<RigidbodyComponent>();
		if (IsPlaying() && body.Type == BodyType::Dynamic)
		{
			const bool asleep = GetPhysics().IsSleeping(m_Selected);
			ui.BeginRow();
			ui.LabelColored(asleep ? "Sleeping (at rest: not simulated until something wakes it)" : "Awake", asleep ? UI::Color::Hex(0x7FB8FF) : UI::Color::Hex(0x5CD6A9));
			ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
			if (asleep && ui.Button("Wake###wake_body", { .Height = 22.0f })) GetPhysics().WakeUp(m_Selected);
			ui.EndRow();
		}
		const std::vector<std::string> names = { "Static", "Dynamic", "Kinematic" };
		const BodyType types[] = { BodyType::Static, BodyType::Dynamic, BodyType::Kinematic };
		const size_t type = static_cast<size_t>(std::find(std::begin(types), std::end(types), body.Type) - std::begin(types));
		if (const int chosen = Combo(ui, "Type", names[std::min<size_t>(type, 2)], names, "Dynamic: falls and gets pushed. Kinematic: moved by its velocity (scripts), pushes others. Static: never moves"); chosen >= 0) body.Type = types[chosen];
		if (body.Type == BodyType::Dynamic)
		{
			ui.DragFloat("Mass", body.Mass, 0.05f, 0.01f, 10000.0f);
			ui.DragFloat("Gravity scale", body.GravityScale, 0.02f, -10.0f, 10.0f);
			ui.DragFloat("Damping", body.LinearDamping, 0.01f, 0.0f, 10.0f);
			ui.DragFloat("Angular damping", body.AngularDamping, 0.01f, 0.0f, 10.0f);
			ui.Checkbox("Freeze rotation", body.FreezeRotation);
			ui.Checkbox("Continuous", body.Continuous);
			ui.SliderFloat("Buoyancy", body.Buoyancy, 0.0f, 3.0f);
			ui.SetTooltip("In Water: times the water's push (0: sinks like a stone)");
			ui.SetTooltip("For fast bodies (bullets, thrown balls): swept along each step so they never pass through thin walls or floors");
			ui.SetTooltip("Never turns (characters): collisions only push and slide it");
		}
		if (body.Type != BodyType::Static)
		{
			ui.SliderFloat("Bounciness", body.Restitution, 0.0f, 1.0f);
			ui.SliderFloat("Friction", body.Friction, 0.0f, 2.0f);
			float velocity[3] = { body.Velocity.x, body.Velocity.y, body.Velocity.z };
			if (ui.DragFloat3(IsPlaying() ? "Velocity" : "Start velocity", velocity, 0.05f)) body.Velocity = { velocity[0], velocity[1], velocity[2] };
			float spin[3] = { body.AngularVelocity.x, body.AngularVelocity.y, body.AngularVelocity.z };
			if (ui.DragFloat3(IsPlaying() ? "Spin (rad/s)" : "Start spin (rad/s)", spin, 0.05f)) body.AngularVelocity = { spin[0], spin[1], spin[2] };
		}
		ui.PopID();
	}

	if (m_Selected.HasComponent<JointComponent>() && ComponentHeader<JointComponent>(ui, "Joint"))
	{
		ui.PushID("joint");
		auto& joint = m_Selected.GetComponent<JointComponent>();
		ui.BeginRow();
		const char* names[] = { "Ball", "Hinge", "Slider", "Rope", "Spring" };
		const JointComponent::Kind kinds[] = { JointComponent::Kind::Ball, JointComponent::Kind::Hinge, JointComponent::Kind::Slider, JointComponent::Kind::Rope, JointComponent::Kind::Spring };
		for (int i = 0; i < 5; ++i)
		{
			if (ui.Button(names[i], { .Width = UI::Size::Grow(), .Primary = joint.Type == kinds[i], .Height = 24.0f })) joint.Type = kinds[i];
		}
		ui.EndRow();
		ui.SetTooltip("Ball: the anchors stay together. Hinge: and it only turns around an axis (doors, wheels). Slider: it only moves along an axis (lifts, drawers). Rope: never further than Length. Spring: pulled back to Length");

		// The other end: an entity dropped from the hierarchy, or a fixed point of the world.
		const Entity other = joint.Connected ? m_Scene.FindEntityByUUID(joint.Connected) : Entity();
		const bool hover = ui.IsDropHovered("##joint_target", "entity");
		UI::BoxStyle slot;
		slot.Dir = UI::Direction::Column;
		slot.Width = UI::Size::Grow();
		slot.Gap = 4.0f;
		slot.CrossAlign = UI::Align::Start;
		slot.Radius = ui.GetTheme().WidgetRadius;
		slot.BorderWidth = 1.0f;
		slot.BorderColor = hover ? ui.GetTheme().Accent : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
		ui.BeginBox("##joint_target", slot);
		ui.BeginProperty("Connected");
		const std::string target = other ? other.GetName() : joint.Connected ? std::string("Missing entity") : std::string("World point");
		if (ui.Button(target + "###joint_target_button", { .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true, .Dim = !other }) && other)
		{
			m_Selected = m_SelectionPrimary = other;
			m_SelectionSet = { other.GetUUID() };
		}
		ui.SetTooltip("Drag an entity from the hierarchy here (none: a fixed point of the world)");
		if (joint.Connected && ui.Button("###joint_clear", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close })) joint.Connected = 0;
		ui.EndProperty();
		ui.EndBox();
		UI::DragPayload dropped;
		if (ui.AcceptDrop("##joint_target", "entity", &dropped))
		{
			const uint64 id = std::strtoull(dropped.Data.c_str(), nullptr, 10);
			if (id != m_Selected.GetUUID()) joint.Connected = id;
			else m_SceneStatus = "A joint ties an entity to another one";
		}
		if (m_Selected.GetUUID() == joint.Connected) joint.Connected = 0;
		// A joint moves a dynamic rigidbody: say so when there is none.
		if (!m_Selected.HasComponent<RigidbodyComponent>()) ui.LabelColored("Needs a Rigidbody to move", UI::Color::Hex(0xFFB35C));

		float anchor[3] = { joint.Anchor.x, joint.Anchor.y, joint.Anchor.z };
		if (ui.DragFloat3("Anchor", anchor, 0.01f)) joint.Anchor = { anchor[0], anchor[1], anchor[2] };
		ui.SetTooltip("Where the joint holds this entity (in its own space)");
		ui.Checkbox("Auto configure", joint.AutoConfigure);
		ui.SetTooltip("At the start, hold things as they are placed: the other anchor (ball) or the length (rope, spring)");
		const bool hinge = joint.Type == JointComponent::Kind::Hinge, slider = joint.Type == JointComponent::Kind::Slider;
		const bool pinned = joint.Type == JointComponent::Kind::Ball || hinge || slider;
		if (!joint.AutoConfigure || !pinned)
		{
			float connected[3] = { joint.ConnectedAnchor.x, joint.ConnectedAnchor.y, joint.ConnectedAnchor.z };
			if (ui.DragFloat3(other ? "Other anchor" : "World point", connected, 0.01f)) joint.ConnectedAnchor = { connected[0], connected[1], connected[2] };
		}
		if (!pinned && !joint.AutoConfigure) ui.DragFloat("Length", joint.Length, 0.01f, 0.0f, 1000.0f);
		if (hinge || slider)
		{
			float axis[3] = { joint.Axis.x, joint.Axis.y, joint.Axis.z };
			if (ui.DragFloat3("Axis", axis, 0.01f)) joint.Axis = { axis[0], axis[1], axis[2] };
			ui.SetTooltip(hinge ? "What it turns around, in this entity's space (Y: a door, X: a wheel rolling along Z)" : "Where it slides, in this entity's space (Y: a lift)");
			ui.BeginRow();
			if (ui.Button("X###hinge_x", { .Width = UI::Size::Grow(), .Height = 22.0f })) joint.Axis = { 1, 0, 0 };
			if (ui.Button("Y###hinge_y", { .Width = UI::Size::Grow(), .Height = 22.0f })) joint.Axis = { 0, 1, 0 };
			if (ui.Button("Z###hinge_z", { .Width = UI::Size::Grow(), .Height = 22.0f })) joint.Axis = { 0, 0, 1 };
			ui.EndRow();
			ui.Checkbox("Limits", joint.UseLimits);
			ui.SetTooltip(hinge ? "Keep the angle between Lower and Upper (0: as placed)" : "Keep it between Lower and Upper metres along the axis (0: as placed)");
			if (joint.UseLimits && hinge)
			{
				ui.DragFloat("Lower (deg)", joint.LowerAngle, 0.5f, -180.0f, 180.0f);
				ui.DragFloat("Upper (deg)", joint.UpperAngle, 0.5f, -180.0f, 180.0f);
			}
			else if (joint.UseLimits)
			{
				ui.DragFloat("Lower (m)", joint.LowerDistance, 0.01f, -10000.0f, 10000.0f);
				ui.DragFloat("Upper (m)", joint.UpperDistance, 0.01f, -10000.0f, 10000.0f);
			}
			ui.Checkbox("Motor", joint.UseMotor);
			ui.SetTooltip(hinge ? "Turn it at Speed, pushing up to Torque (a wheel, a fan, a powered door)" : "Move it at Speed, pushing up to Force (a lift, a piston)");
			if (joint.UseMotor)
			{
				ui.DragFloat(hinge ? "Speed (deg/s)" : "Speed (m/s)", joint.MotorSpeed, hinge ? 1.0f : 0.01f, -100000.0f, 100000.0f);
				ui.DragFloat(hinge ? "Torque" : "Force", joint.MotorTorque, 0.5f, 0.0f, 1000000.0f);
			}
			if (IsPlaying() && hinge) ui.LabelDim("Angle: " + std::to_string(static_cast<int>(std::round(joint.Angle))) + " deg");
			if (IsPlaying() && slider)
			{
				char text[48];
				std::snprintf(text, sizeof(text), "Position: %.2f m", joint.Position);
				ui.LabelDim(text);
			}
		}
		if (joint.Type == JointComponent::Kind::Spring)
		{
			ui.DragFloat("Stiffness", joint.Stiffness, 0.5f, 0.0f, 100000.0f);
			ui.DragFloat("Damping", joint.Damping, 0.05f, 0.0f, 1000.0f);
		}
		ui.PopID();
	}

	if (m_Selected.HasComponent<MeshColliderComponent>() && ComponentHeader<MeshColliderComponent>(ui, "Mesh Collider"))
	{
		ui.PushID("mesh_collider");
		auto& collider = m_Selected.GetComponent<MeshColliderComponent>();
		const auto* renderer = m_Selected.TryGetComponent<MeshRendererComponent>();
		const TriangleMesh* triangles = renderer && renderer->MeshAsset ? renderer->MeshAsset->GetTriangles() : nullptr;
		ui.LabelDim(triangles ? std::to_string(triangles->GetTriangles().size()) + " triangles" : std::string("No mesh: it needs a Mesh Renderer"));
		ui.Checkbox("Double sided", collider.DoubleSided);
		ui.SetTooltip("Also solid from behind: for open meshes (sheets, walls without thickness)");
		const auto* body = m_Selected.TryGetComponent<RigidbodyComponent>();
		const bool dynamic = body && body->Type == BodyType::Dynamic;
		if (dynamic) ui.LabelDim("Dynamic: its convex hull");
		else ui.Checkbox("Convex", collider.Convex);
		ui.SetTooltip("Its convex hull (the smallest solid without hollows around it) instead of its triangles: what falls and rolls uses it, and it is faster");
		if (triangles && (dynamic || collider.Convex))
		{
			if (const ConvexHull* hull = ConvexHull::Of(*triangles)) ui.LabelDim(std::to_string(hull->Points.size()) + " corners, " + std::to_string(hull->Faces.size()) + " faces");
			else ui.LabelDim("Flat: no hull (its box)");
		}
		ui.PopID();
	}

	if (m_Selected.HasComponent<BoxColliderComponent>() && ComponentHeader<BoxColliderComponent>(ui, "Box Collider"))
	{
		ui.PushID("box_collider");
		auto& collider = m_Selected.GetComponent<BoxColliderComponent>();
		float size[3] = { collider.Size.x, collider.Size.y, collider.Size.z };
		if (ui.DragFloat3("Size", size, 0.01f)) collider.Size = glm::max(glm::vec3(size[0], size[1], size[2]), glm::vec3(0.0f));
		float offset[3] = { collider.Offset.x, collider.Offset.y, collider.Offset.z };
		if (ui.DragFloat3("Offset", offset, 0.01f)) collider.Offset = { offset[0], offset[1], offset[2] };
		ui.Checkbox("Is trigger", collider.IsTrigger);
		ui.SetTooltip("A trigger reports overlaps (OnTriggerEnter / Exit) and lets things through");
		if (auto* renderer = m_Selected.TryGetComponent<MeshRendererComponent>(); renderer && renderer->MeshAsset)
		{
			if (ui.Button("Fit to mesh", { .Width = UI::Size::Grow(), .Height = 22.0f }))
			{
				collider.Size = renderer->MeshAsset->GetBoundsMax() - renderer->MeshAsset->GetBoundsMin();
				collider.Offset = (renderer->MeshAsset->GetBoundsMax() + renderer->MeshAsset->GetBoundsMin()) * 0.5f;
			}
		}
		ui.PopID();
	}

	if (m_Selected.HasComponent<SplineComponent>() && ComponentHeader<SplineComponent>(ui, "Spline"))
	{
		ui.PushID("spline");
		auto& spline = m_Selected.GetComponent<SplineComponent>();
		ui.Checkbox("Closed loop", spline.Closed);
		char text[64];
		std::snprintf(text, sizeof(text), "%zu points, %.2f m long", spline.Points.size(), Spline::Length(spline));
		ui.LabelDim(text);
		int remove = -1;
		for (size_t i = 0; i < spline.Points.size(); ++i)
		{
			ui.PushID(static_cast<int32>(i));
			ui.BeginRow();
			float p[3] = { spline.Points[i].x, spline.Points[i].y, spline.Points[i].z };
			if (ui.DragFloat3("###point", p, 0.02f)) spline.Points[i] = { p[0], p[1], p[2] };
			if (spline.Points.size() > 2 && ui.Button("###remove_point", { .Width = UI::Size::Fixed(24.0f), .Height = 22.0f, .Icon = UI::Icon::Close })) remove = static_cast<int>(i);
			ui.EndRow();
			ui.PopID();
		}
		if (remove >= 0) spline.Points.erase(spline.Points.begin() + remove);
		if (ui.Button("Add point###add_point", { .Width = UI::Size::Grow(), .Height = 22.0f }))
		{
			// Carried on past the last point, in the direction of the last segment.
			const glm::vec3 last = spline.Points.back();
			const glm::vec3 before = spline.Points.size() > 1 ? spline.Points[spline.Points.size() - 2] : last - glm::vec3(1, 0, 0);
			spline.Points.push_back(last + (last - before));
		}
		ui.SetTooltip("Points are in this entity's space (move the entity to move the whole curve)");
		ui.PopID();
	}

	if (m_Selected.HasComponent<SplineFollowerComponent>() && ComponentHeader<SplineFollowerComponent>(ui, "Spline Follower"))
	{
		ui.PushID("splinefollower");
		auto& follower = m_Selected.GetComponent<SplineFollowerComponent>();
		const Entity target = follower.Spline ? m_Scene.FindEntityByUUID(follower.Spline) : Entity();
		UI::BoxStyle slot;
		slot.Dir = UI::Direction::Column;
		slot.Width = UI::Size::Grow();
		slot.Gap = 4.0f;
		slot.CrossAlign = UI::Align::Start;
		slot.Radius = ui.GetTheme().WidgetRadius;
		slot.BorderWidth = 1.0f;
		slot.BorderColor = ui.IsDropHovered("##follower_slot", "entity") ? ui.GetTheme().Accent : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
		ui.BeginBox("##follower_slot", slot);
		ui.BeginProperty("Spline");
		ui.Button((target ? target.GetName() : follower.Spline ? std::string("Missing entity") : std::string("None (drop an entity)")) + "###follower_spline",
			{ .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true, .Dim = !target });
		ui.EndProperty();
		ui.EndBox();
		UI::DragPayload dropped;
		if (ui.AcceptDrop("##follower_slot", "entity", &dropped))
		{
			const uint64 id = std::strtoull(dropped.Data.c_str(), nullptr, 10);
			if (Entity e = m_Scene.FindEntityByUUID(id); e && e.HasComponent<SplineComponent>()) follower.Spline = id;
			else m_SceneStatus = "Drop an entity with a Spline";
		}
		if (target && !target.HasComponent<SplineComponent>()) ui.LabelColored("That entity has no Spline", UI::Color::Hex(0xFFB35C));
		ui.DragFloat("Speed (m/s)", follower.Speed, 0.05f, -100.0f, 100.0f);
		ui.BeginRow();
		const char* modes[] = { "Loop", "Ping-pong", "Once" };
		for (int i = 0; i < 3; ++i)
		{
			if (ui.Button(modes[i], { .Width = UI::Size::Grow(), .Primary = static_cast<int>(follower.Repeat) == i, .Height = 22.0f })) follower.Repeat = static_cast<SplineFollowerComponent::Mode>(i);
		}
		ui.EndRow();
		ui.Checkbox("Orient to path", follower.OrientToPath);
		ui.DragFloat("Start distance (m)", follower.StartDistance, 0.05f, 0.0f, 10000.0f);
		ui.PopID();
	}

	if (m_Selected.HasComponent<RadialForceComponent>() && ComponentHeader<RadialForceComponent>(ui, "Radial Force"))
	{
		ui.PushID("radialforce");
		auto& force = m_Selected.GetComponent<RadialForceComponent>();
		ui.DragFloat("Radius", force.Radius, 0.05f, 0.1f, 500.0f);
		ui.DragFloat("Impulse strength", force.ImpulseStrength, 0.1f, -1000.0f, 1000.0f);
		ui.SetTooltip("A blast: the speed given at the centre (negative pulls in). Scripts: FireImpulse()");
		ui.Checkbox("Velocity change", force.VelocityChange);
		ui.SetTooltip("The same speed whatever the mass; off: heavier bodies move less");
		ui.DragFloat("Upward bias", force.UpwardBias, 0.01f, 0.0f, 5.0f);
		ui.DragFloat("Force strength", force.ForceStrength, 0.5f, -100000.0f, 100000.0f);
		ui.SetTooltip("A steady push every step (newtons); negative: a pull, like a vortex");
		bool linear = force.Decay == RadialForceComponent::Falloff::Linear;
		if (ui.Checkbox("Linear falloff", linear)) force.Decay = linear ? RadialForceComponent::Falloff::Linear : RadialForceComponent::Falloff::Constant;
		ui.SetTooltip("Weaker towards the radius; off: the same everywhere inside");
		ui.Checkbox("Fire on start", force.FireOnStart);
		ui.DragFloat("Repeat every (s)", force.RepeatInterval, 0.05f, 0.0f, 600.0f);
		ui.SetTooltip("A blast every so often; 0: never");
		if (IsPlaying() && ui.Button("Fire now###fire_now", { .Width = UI::Size::Grow(), .Height = 24.0f })) force.FireImpulse();
		ui.PopID();
	}

	if (m_Selected.HasComponent<TextRenderComponent>() && ComponentHeader<TextRenderComponent>(ui, "Text Render"))
	{
		ui.PushID("textrender");
		auto& text = m_Selected.GetComponent<TextRenderComponent>();
		ui.InputText("###text", text.Text, { .Placeholder = "Text (Enter: a new line)", .MaxLength = 512, .Lines = 3 });
		ui.DragFloat("Size (m)", text.Size, 0.01f, 0.01f, 100.0f);
		ui.SetTooltip("Height of a line");
		ColorEdit(ui, "Colour", &text.Color.r);
		ui.SliderFloat("Alpha", text.Color.a, 0.0f, 1.0f);
		ui.DragFloat("Intensity", text.Intensity, 0.05f, 0.0f, 50.0f);
		ui.SetTooltip("Above 1 it glows through the bloom");
		ui.BeginRow();
		const char* aligns[] = { "Left", "Centre", "Right" };
		for (int i = 0; i < 3; ++i)
		{
			if (ui.Button(aligns[i], { .Width = UI::Size::Grow(), .Primary = static_cast<int>(text.Align) == i, .Height = 22.0f })) text.Align = static_cast<TextRenderComponent::Alignment>(i);
		}
		ui.EndRow();
		ui.Checkbox("Face camera", text.FaceCamera);
		ui.SetTooltip("Turned to the camera (upright); off: in the entity's XY plane, facing +Z");
		ui.LabelDim("Scripts: Get<TextRenderComponent>().Text = \"Score: 10\";");
		ui.PopID();
	}

	if (m_Selected.HasComponent<TerrainComponent>() && ComponentHeader<TerrainComponent>(ui, "Terrain"))
	{
		ui.PushID("terrain");
		auto& terrain = m_Selected.GetComponent<TerrainComponent>();
		Terrain::EnsureHeights(terrain);

		// Sculpting tools (left mouse in the scene view; Shift: the other way; Esc: stop).
		ui.Text("Sculpt", 13.0f, ui.GetTheme().TextDim);
		ui.BeginRow();
		const char* tools[] = { "Raise", "Lower", "Smooth", "Flatten" };
		const TerrainTool kinds[] = { TerrainTool::Raise, TerrainTool::Lower, TerrainTool::Smooth, TerrainTool::Flatten };
		for (int i = 0; i < 4; ++i)
		{
			if (ui.Button(std::string(tools[i]) + "###tool" + std::to_string(i), { .Width = UI::Size::Grow(), .Primary = m_TerrainTool == kinds[i], .Height = 24.0f }))
				m_TerrainTool = m_TerrainTool == kinds[i] ? TerrainTool::None : kinds[i];
		}
		ui.EndRow();
		if (m_TerrainTool != TerrainTool::None)
		{
			ui.SliderFloat("Brush radius", m_BrushRadius, 0.5f, std::max(4.0f, terrain.Size * 0.25f), "%.1f m");
			ui.SliderFloat("Brush strength", m_BrushStrength, 0.1f, 20.0f, "%.1f");
			ui.LabelDim(m_TerrainTool == TerrainTool::Paint ? "Paint the chosen layer below; Shift: erase to the base. Esc: stop" :
				m_TerrainTool == TerrainTool::Flatten ? "Paint: pulls towards the height where the stroke starts" :
				m_TerrainTool == TerrainTool::Smooth ? "Paint: evens out bumps" : "Paint with the left mouse; Shift: the other way. Esc: stop");
		}

		// Painted layers: click one to paint with it.
		ui.Separator();
		ui.BeginRow();
		ui.Text("Layers", 13.0f, ui.GetTheme().TextDim);
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		if (terrain.Layers.size() < TerrainComponent::MaxLayers && ui.Button("Add layer", { .Height = 22.0f, .Icon = UI::Icon::Plus }))
		{
			// A ground that is not there yet, in this order.
			const TerrainComponent::Layer grounds[] = { { "Rock", { 0.45f, 0.43f, 0.41f }, 0.85f }, { "Dirt", { 0.42f, 0.31f, 0.21f }, 0.95f }, { "Sand", { 0.80f, 0.71f, 0.50f }, 0.95f }, { "Snow", { 0.93f, 0.95f, 0.98f }, 0.6f } };
			TerrainComponent::Layer added = grounds[0];
			for (const auto& ground : grounds)
			{
				if (std::none_of(terrain.Layers.begin(), terrain.Layers.end(), [&](const auto& l) { return l.Name == ground.Name; })) { added = ground; break; }
			}
			terrain.Layers.push_back(added);
			m_PaintLayer = static_cast<int>(terrain.Layers.size()) - 1;
			m_TerrainTool = TerrainTool::Paint;
		}
		ui.EndRow();
		if (terrain.Layers.empty()) ui.LabelDim("The ground is the Mesh Renderer's material; add layers to paint over it");
		m_PaintLayer = std::clamp(m_PaintLayer, 0, std::max(static_cast<int>(terrain.Layers.size()) - 1, 0));
		int removeLayer = -1;
		for (size_t i = 0; i < terrain.Layers.size(); ++i)
		{
			TerrainComponent::Layer& layer = terrain.Layers[i];
			ui.PushID(static_cast<int32>(i));
			const bool chosen = m_TerrainTool == TerrainTool::Paint && m_PaintLayer == static_cast<int>(i);
			ui.BeginRow();
			UI::BoxStyle swatch;
			swatch.Width = swatch.Height = UI::Size::Fixed(18.0f);
			swatch.Radius = 4.0f;
			swatch.Background = UI::Color(layer.Color.r, layer.Color.g, layer.Color.b, 1.0f);
			ui.BeginBox("##swatch", swatch);
			ui.EndBox();
			if (ui.Button(layer.Name + "###layer", { .Width = UI::Size::Grow(), .Primary = chosen, .Height = 24.0f, .AlignLeft = true }))
			{
				m_PaintLayer = static_cast<int>(i);
				m_TerrainTool = TerrainTool::Paint;
			}
			if (ui.Button("###remove_layer", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close })) removeLayer = static_cast<int>(i);
			ui.SetTooltip("Remove this layer and its paint");
			ui.EndRow();
			if (m_PaintLayer == static_cast<int>(i))
			{
				ui.InputText("###layer_name", layer.Name, { .Placeholder = "Name", .MaxLength = 40 });
				ColorEdit(ui, "Colour", &layer.Color.r);
				ui.SliderFloat("Roughness", layer.Roughness, 0.0f, 1.0f);
				const bool hover = ui.IsDropHovered("##layer_texture", "asset");
				UI::BoxStyle drop;
				drop.Dir = UI::Direction::Row;
				drop.Width = UI::Size::Grow();
				drop.CrossAlign = UI::Align::Center;
				drop.Pad = UI::Padding::XY(8.0f, 4.0f);
				drop.Radius = ui.GetTheme().WidgetRadius;
				drop.BorderWidth = 1.0f;
				drop.BorderColor = hover ? ui.GetTheme().Accent : ui.GetTheme().WidgetBorder;
				ui.BeginBox("##layer_texture", drop);
				ui.LabelDim(layer.Texture ? m_Assets->GetTextures().FindName(layer.Texture) : std::string("Drop a texture here (optional)"));
				ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
				if (layer.Texture && ui.Button("###no_texture", { .Width = UI::Size::Fixed(22.0f), .Height = 20.0f, .Icon = UI::Icon::Close })) layer.Texture.reset();
				ui.EndBox();
				UI::DragPayload dropped;
				if (ui.AcceptDrop("##layer_texture", "asset", &dropped))
				{
					const std::string file = dropped.Data.substr(0, dropped.Data.find('\n'));
					if (AssetManager::IsImageFile(file)) if (Ref<RHITexture> texture = m_Assets->LoadTexture(file)) { layer.Texture = texture; layer.Color = glm::vec3(1.0f); }
				}
				if (layer.Texture) ui.DragFloat("Tiling (m)", layer.Tiling, 0.05f, 0.05f, 500.0f);
				ui.BeginRow();
				if (ui.Button("Paint slopes over", { .Width = UI::Size::Grow(), .Height = 24.0f })) Terrain::PaintSlopes(terrain, static_cast<int>(i), m_PaintSlope);
				ui.SetTooltip("This layer everywhere the ground is steeper than this");
				ui.EndRow();
				ui.SliderFloat("Steepness", m_PaintSlope, 1.0f, 80.0f, "%.0f deg");
			}
			ui.PopID();
		}
		if (removeLayer >= 0) Terrain::RemoveLayer(terrain, static_cast<size_t>(removeLayer));

		ui.Separator();
		float size = terrain.Size;
		if (ui.DragFloat("Size (m)", size, 0.25f, 1.0f, 4000.0f) && size != terrain.Size) { terrain.Size = size; ++terrain.Version; }
		float height = terrain.Height;
		if (ui.DragFloat("Height (m)", height, 0.1f, 0.1f, 2000.0f) && height != terrain.Height) { terrain.Height = height; ++terrain.Version; }
		ui.SetTooltip("Metres at the highest value: sculpted shapes scale with it");
		float tiling = terrain.TextureTiling;
		if (ui.DragFloat("Texture tiling (m)", tiling, 0.05f, 0.05f, 500.0f) && tiling != terrain.TextureTiling) { terrain.TextureTiling = tiling; ++terrain.Version; }
		ui.SetTooltip("Metres per repeat of the Mesh Renderer's textures");
		ui.BeginRow();
		ui.Text("Resolution", 13.0f, ui.GetTheme().TextDim);
		for (uint32 r : { 33u, 65u, 129u, 257u, 513u })
		{
			if (ui.Button(std::to_string(r) + "###res" + std::to_string(r), { .Primary = terrain.Resolution == r, .Height = 22.0f })) Terrain::Resize(terrain, r);
		}
		ui.EndRow();
		ui.LabelDim(std::format("{:.2f} m between points, {} triangles", Terrain::Spacing(terrain), 2u * (terrain.Resolution - 1) * (terrain.Resolution - 1)));
		ui.Checkbox("Collides", terrain.Collides);
		ui.SetTooltip("Solid for bodies, characters, raycasts and navigation");
		if (ui.Button("Flatten all###terrain_flat", { .Height = 24.0f }))
		{
			std::fill(terrain.Heights.begin(), terrain.Heights.end(), 0.0f);
			++terrain.Version;
		}
		if (!m_Selected.HasComponent<MeshRendererComponent>()) ui.LabelColored("Add a Mesh Renderer to see it (its material)", ui.GetTheme().Accent);
		ui.PopID();
	}

	if (m_Selected.HasComponent<ReflectionProbeComponent>() && ComponentHeader<ReflectionProbeComponent>(ui, "Reflection Probe"))
	{
		ui.PushID("probe");
		auto& probe = m_Selected.GetComponent<ReflectionProbeComponent>();
		float size[3] = { probe.Size.x, probe.Size.y, probe.Size.z };
		if (ui.DragFloat3("Box (m)", size, 0.05f)) probe.Size = glm::max(glm::vec3(size[0], size[1], size[2]), glm::vec3(0.1f));
		ui.SetTooltip("Where it is reflected (upright, around the entity); it also places what it reflects");
		ui.DragFloat("Blend", probe.BlendDistance, 0.05f, 0.01f, 50.0f, "%.2f m");
		ui.SetTooltip("Inside the box, how far from its sides it fades to the sky or the probe around it");
		ui.SliderFloat("Intensity", probe.Intensity, 0.0f, 4.0f);
		const std::vector<std::string> sizes = { "64", "128", "256", "512" };
		if (const int chosen = Combo(ui, "Resolution", std::to_string(probe.Resolution), sizes, "Pixels of each of its six captures"); chosen >= 0) probe.Resolution = 64u << chosen;
		const bool waiting = std::find(m_ProbeBakes.begin(), m_ProbeBakes.end(), m_Selected.GetUUID()) != m_ProbeBakes.end() || m_ProbeCaptured == m_Selected.GetUUID();
		if (ui.Button(waiting ? "Baking...###probe_bake" : "Bake###probe_bake", { .Width = UI::Size::Grow(), .Primary = probe.Baked.empty(), .Height = 26.0f }) && !waiting) BakeProbes(false);
		ui.SetTooltip("Capture what is around it now (Entity > Bake reflection probes: all of them)");
		ui.LabelDim(probe.Baked.empty() ? std::string("Not baked: the sky is reflected") : probe.Baked);
		ui.PopID();
	}

	if (m_Selected.HasComponent<WaterComponent>() && ComponentHeader<WaterComponent>(ui, "Water"))
	{
		ui.PushID("water");
		auto& water = m_Selected.GetComponent<WaterComponent>();
		ui.DragFloat("Size X (m)", water.Size.x, 0.25f, 0.1f, 10000.0f);
		ui.DragFloat("Size Z (m)", water.Size.y, 0.25f, 0.1f, 10000.0f);
		ColorEdit(ui, "Shallow", &water.ShallowColor.r);
		ColorEdit(ui, "Deep", &water.DeepColor.r);
		ui.DragFloat("Clarity (m)", water.Clarity, 0.05f, 0.05f, 200.0f);
		ui.SetTooltip("How far one sees through it");
		ui.SliderFloat("Foam", water.Foam, 0.0f, 3.0f, "%.2f m");
		ui.SetTooltip("Along the shore and around what stands in it, up to this depth");
		ui.SliderFloat("Wave height", water.WaveHeight, 0.0f, 3.0f, "%.2f m");
		ui.DragFloat("Wave length (m)", water.WaveLength, 0.1f, 0.5f, 500.0f);
		ui.SliderFloat("Wave speed", water.WaveSpeed, 0.0f, 4.0f);
		ui.SliderFloat("Ripples", water.Ripples, 0.0f, 1.5f);
		ui.SliderFloat("Buoyancy", water.Buoyancy, 0.0f, 5.0f);
		ui.SetTooltip("Push on a body wholly under, in times its weight: 1.7 floats about 60% under, below 1 sinks. Each Rigidbody has its own factor");
		ui.SliderFloat("Drag", water.Drag, 0.0f, 10.0f);
		ui.LabelDim("Scripts: Water::DepthAt(scene, point)");
		ui.PopID();
	}

	if (m_Selected.HasComponent<FoliageComponent>() && ComponentHeader<FoliageComponent>(ui, "Foliage"))
	{
		ui.PushID("foliage");
		auto& foliage = m_Selected.GetComponent<FoliageComponent>();
		const auto* terrain = m_Selected.TryGetComponent<TerrainComponent>();
		if (!terrain) ui.LabelColored("Grows on a Terrain: add one to this entity", ui.GetTheme().Accent);
		MeshLibrary& meshes = m_Assets->GetMeshes();
		ui.BeginRow();
		if (ui.Button("Grass###add_grass", { .Width = UI::Size::Grow(), .Height = 24.0f, .Icon = UI::Icon::Plus }))
		{
			FoliageComponent::Type type;
			type.MeshAsset = meshes.Get("grass");
			foliage.Types.push_back(type);
		}
		if (ui.Button("Pines###add_pines", { .Width = UI::Size::Grow(), .Height = 24.0f, .Icon = UI::Icon::Plus }))
		{
			FoliageComponent::Type type;
			type.Name = "Pines";
			type.MeshAsset = meshes.Get("pine");
			type.Color = { 0.17f, 0.33f, 0.18f };
			type.Density = 1.2f;
			type.MinScale = 0.8f;
			type.MaxScale = 1.7f;
			type.MaxSlope = 28.0f;
			type.Sway = 0.08f;
			type.ViewDistance = 250.0f;
			type.CastShadows = true;
			type.CollisionRadius = 0.22f;
			type.CollisionHeight = 3.6f;
			foliage.Types.push_back(type);
		}
		if (ui.Button("Rocks###add_rocks", { .Width = UI::Size::Grow(), .Height = 24.0f, .Icon = UI::Icon::Plus }))
		{
			FoliageComponent::Type type;
			type.Name = "Rocks";
			type.MeshAsset = meshes.Get("cube");
			type.Color = { 0.5f, 0.49f, 0.47f };
			type.Density = 2.0f;
			type.MinScale = 0.2f;
			type.MaxScale = 0.7f;
			type.MaxSlope = 60.0f;
			type.Ground = FoliageComponent::AnyGround;
			type.Sway = 0.0f;
			type.ViewDistance = 120.0f;
			type.AlignToGround = true;
			type.CastShadows = true;
			type.CollisionRadius = 0.5f;
			type.CollisionHeight = 0.5f;
			foliage.Types.push_back(type);
		}
		ui.EndRow();
		int removeType = -1;
		for (size_t i = 0; i < foliage.Types.size(); ++i)
		{
			FoliageComponent::Type& type = foliage.Types[i];
			ui.PushID(static_cast<int32>(i));
			ui.Separator();
			ui.BeginRow();
			const bool open = m_FoliageType == static_cast<int>(i);
			if (ui.Button(std::format("{}  ({})###type", type.Name, type.InstanceCount), { .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true, .Icon = open ? UI::Icon::ChevronDown : UI::Icon::ChevronRight })) m_FoliageType = open ? -1 : static_cast<int>(i);
			if (ui.Button("###remove_type", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close })) removeType = static_cast<int>(i);
			ui.EndRow();
			if (open)
			{
				ui.InputText("###type_name", type.Name, { .Placeholder = "Name", .MaxLength = 40 });
				const std::string current = meshes.FindName(type.MeshAsset);
				if (ui.Button((current.empty() ? std::string("Choose a mesh") : current) + "###type_mesh", { .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true, .TrailIcon = UI::Icon::ChevronDown })) ui.OpenPopup("##type_meshes");
				ui.SetTooltip("Any loaded mesh, standing on y = 0 (parts of imported models are listed too)");
				if (ui.BeginPopup("##type_meshes"))
				{
					for (const std::string& name : meshes.GetNames()) if (ui.MenuItem(name)) type.MeshAsset = meshes.Get(name);
					ui.EndPopup();
				}
				ColorEdit(ui, "Colour", &type.Color.r);
				ui.DragFloat("Density (/100 m2)", type.Density, 0.5f, 0.0f, 3000.0f);
				ui.DragFloat("Scale min", type.MinScale, 0.01f, 0.01f, 100.0f);
				ui.DragFloat("Scale max", type.MaxScale, 0.01f, 0.01f, 100.0f);
				ui.SliderFloat("Steepest ground", type.MaxSlope, 0.0f, 90.0f, "%.0f deg");
				std::vector<std::string> grounds = { "Anywhere", "Unpainted ground" };
				if (terrain) for (const auto& layer : terrain->Layers) grounds.push_back(layer.Name);
				const size_t chosen = static_cast<size_t>(type.Ground + 2);
				if (ui.Button("On: " + (chosen < grounds.size() ? grounds[chosen] : std::string("(no such layer)")) + "###type_ground", { .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true, .TrailIcon = UI::Icon::ChevronDown })) ui.OpenPopup("##type_grounds");
				if (ui.BeginPopup("##type_grounds"))
				{
					for (size_t g = 0; g < grounds.size(); ++g) if (ui.MenuItem(grounds[g] + "###g" + std::to_string(g))) type.Ground = static_cast<int>(g) - 2;
					ui.EndPopup();
				}
				ui.DragFloat("Sway (m)", type.Sway, 0.005f, 0.0f, 5.0f);
				ui.SetTooltip("How far the top moves in the wind (0: rigid)");
				ui.DragFloat("View distance", type.ViewDistance, 1.0f, 2.0f, 2000.0f, "%.0f");
				ui.SetTooltip("Metres. Past it they are not drawn (they shrink away before): the main cost of dense grass");
				ui.Checkbox("Cast shadows", type.CastShadows);
				ui.Checkbox("Follow the ground's tilt", type.AlignToGround);
				bool solid = type.CollisionRadius > 0.0f;
				if (ui.Checkbox("Solid", solid)) type.CollisionRadius = solid ? 0.25f : 0.0f;
				ui.SetTooltip("Bodies, characters, raycasts and navigation stop at it: an upright capsule (tree trunks, boulders)");
				if (solid)
				{
					ui.DragFloat("Solid radius", type.CollisionRadius, 0.01f, 0.01f, 50.0f);
					ui.DragFloat("Solid height", type.CollisionHeight, 0.02f, 0.01f, 200.0f);
					ui.SetTooltip("Metres at scale 1, from the foot. Settings > Show all colliders draws them");
				}
				if (ui.Button("Other spots", { .Height = 24.0f })) ++type.Seed;
			}
			ui.PopID();
		}
		if (removeType >= 0) foliage.Types.erase(foliage.Types.begin() + removeType);
		ui.PopID();
	}

	if (m_Selected.HasComponent<BillboardComponent>() && ComponentHeader<BillboardComponent>(ui, "Billboard"))
	{
		ui.PushID("billboard");
		auto& billboard = m_Selected.GetComponent<BillboardComponent>();
		ui.Checkbox("Stay upright", billboard.LockY);
		ui.SetTooltip("Turns around the vertical only; off: faces the camera fully (sprites)");
		float offset[3] = { billboard.RotationOffset.x, billboard.RotationOffset.y, billboard.RotationOffset.z };
		if (ui.DragFloat3("Rotation offset", offset, 1.0f)) billboard.RotationOffset = { offset[0], offset[1], offset[2] };
		ui.SetTooltip("After facing the camera (a flat plane: X 90); its +Z faces the camera");
		ui.PopID();
	}

	if (m_Selected.HasComponent<TrailComponent>() && ComponentHeader<TrailComponent>(ui, "Trail"))
	{
		ui.PushID("trail");
		auto& trail = m_Selected.GetComponent<TrailComponent>();
		ui.Checkbox("Emitting", trail.Emitting);
		ui.DragFloat("Lifetime (s)", trail.Lifetime, 0.01f, 0.01f, 30.0f);
		ui.DragFloat("Width start", trail.WidthStart, 0.01f, 0.0f, 20.0f);
		ui.DragFloat("Width end", trail.WidthEnd, 0.01f, 0.0f, 20.0f);
		ColorEdit(ui, "Colour start", &trail.ColorStart.r);
		ui.SliderFloat("Alpha start", trail.ColorStart.a, 0.0f, 1.0f);
		ColorEdit(ui, "Colour end", &trail.ColorEnd.r);
		ui.SliderFloat("Alpha end", trail.ColorEnd.a, 0.0f, 1.0f);
		ui.DragFloat("Intensity", trail.Intensity, 0.05f, 0.0f, 50.0f);
		ui.Checkbox("Additive", trail.Additive);
		ui.SetTooltip("Light that adds up (fire, magic); off: blended over what is behind (smoke, ink)");
		ui.DragFloat("Min distance", trail.MinDistance, 0.005f, 0.001f, 5.0f);
		ui.SetTooltip("Between two points of the ribbon (smaller: smoother curves, more points)");
		float offset[3] = { trail.Offset.x, trail.Offset.y, trail.Offset.z };
		if (ui.DragFloat3("Offset", offset, 0.01f)) trail.Offset = { offset[0], offset[1], offset[2] };
		if (IsPlaying()) ui.LabelDim(std::to_string(trail.Points.size()) + " points");
		ui.PopID();
	}

	if (m_Selected.HasComponent<RotatingMovementComponent>() && ComponentHeader<RotatingMovementComponent>(ui, "Rotating Movement"))
	{
		ui.PushID("rotating");
		auto& rotating = m_Selected.GetComponent<RotatingMovementComponent>();
		float rate[3] = { rotating.RotationRate.x, rotating.RotationRate.y, rotating.RotationRate.z };
		if (ui.DragFloat3("Rate (deg/s)", rate, 1.0f)) rotating.RotationRate = { rate[0], rate[1], rate[2] };
		ui.Checkbox("Local space", rotating.LocalSpace);
		ui.SetTooltip("Around its own axes; off: around the world's");
		ui.PopID();
	}

	if (m_Selected.HasComponent<ProjectileMovementComponent>() && ComponentHeader<ProjectileMovementComponent>(ui, "Projectile Movement"))
	{
		ui.PushID("projectile");
		auto& projectile = m_Selected.GetComponent<ProjectileMovementComponent>();
		ui.DragFloat("Initial speed", projectile.InitialSpeed, 0.1f, 0.0f, 1000.0f);
		ui.SetTooltip("Along its forward axis (-Z) when the game starts (scripts: Launch(velocity))");
		ui.DragFloat("Max speed", projectile.MaxSpeed, 0.1f, 0.0f, 1000.0f);
		ui.SetTooltip("0: no limit");
		ui.DragFloat("Gravity scale", projectile.GravityScale, 0.02f, -10.0f, 10.0f);
		ui.Checkbox("Should bounce", projectile.ShouldBounce);
		ui.SetTooltip("Bounce off what it hits; off: stick in it");
		if (projectile.ShouldBounce)
		{
			ui.SliderFloat("Bounciness", projectile.Bounciness, 0.0f, 1.0f);
			ui.SliderFloat("Friction", projectile.Friction, 0.0f, 1.0f);
		}
		ui.Checkbox("Rotation follows velocity", projectile.RotationFollowsVelocity);
		ui.DragFloat("Lifetime (s)", projectile.Lifetime, 0.05f, 0.0f, 600.0f);
		ui.SetTooltip("Destroyed after this long; 0: never");
		if (IsPlaying())
		{
			char text[96];
			std::snprintf(text, sizeof(text), "%.1f m/s, %d hits%s", glm::length(projectile.Velocity), projectile.HitCount, projectile.Stopped ? ", stopped" : "");
			ui.LabelDim(text);
		}
		ui.PopID();
	}

	if (m_Selected.HasComponent<SpringArmComponent>() && ComponentHeader<SpringArmComponent>(ui, "Spring Arm"))
	{
		ui.PushID("springarm");
		auto& arm = m_Selected.GetComponent<SpringArmComponent>();
		ui.DragFloat("Arm length", arm.TargetArmLength, 0.05f, 0.0f, 100.0f);
		float target[3] = { arm.TargetOffset.x, arm.TargetOffset.y, arm.TargetOffset.z };
		if (ui.DragFloat3("Target offset", target, 0.01f)) arm.TargetOffset = { target[0], target[1], target[2] };
		ui.SetTooltip("Where the arm starts, from the entity (world): the head of a character");
		float socket[3] = { arm.SocketOffset.x, arm.SocketOffset.y, arm.SocketOffset.z };
		if (ui.DragFloat3("Socket offset", socket, 0.01f)) arm.SocketOffset = { socket[0], socket[1], socket[2] };
		ui.SetTooltip("The end moved in the arm's space (over the shoulder)");
		ui.Checkbox("Collision test", arm.DoCollisionTest);
		ui.SetTooltip("Walls between pull the camera in");
		if (arm.DoCollisionTest) ui.DragFloat("Probe size", arm.ProbeSize, 0.01f, 0.0f, 5.0f);
		ui.Checkbox("Lag", arm.EnableLag);
		if (arm.EnableLag) ui.DragFloat("Lag speed", arm.LagSpeed, 0.1f, 0.1f, 100.0f);
		ui.LabelDim(m_Selected.GetChildren().empty() ? "Holds its children: add a camera under it" : "Holds its children behind it, looking along it");
		ui.PopID();
	}

	if (m_Selected.HasComponent<NavAgentComponent>() && ComponentHeader<NavAgentComponent>(ui, "Nav Agent"))
	{
		ui.PushID("navagent");
		auto& agent = m_Selected.GetComponent<NavAgentComponent>();
		ui.DragFloat("Speed", agent.Speed, 0.05f, 0.0f, 50.0f);
		ui.DragFloat("Stopping distance", agent.StoppingDistance, 0.01f, 0.0f, 20.0f);
		ui.DragFloat("Turn speed", agent.TurnSpeed, 0.1f, 0.0f, 50.0f);
		// Follow: an entity dropped from the hierarchy.
		const Entity target = agent.Follow ? m_Scene.FindEntityByUUID(agent.Follow) : Entity();
		UI::BoxStyle slot;
		slot.Dir = UI::Direction::Column;
		slot.Width = UI::Size::Grow();
		slot.Gap = 4.0f;
		slot.CrossAlign = UI::Align::Start;
		slot.Radius = ui.GetTheme().WidgetRadius;
		slot.BorderWidth = 1.0f;
		slot.BorderColor = ui.IsDropHovered("##nav_follow_slot", "entity") ? ui.GetTheme().Accent : UI::Color(0.0f, 0.0f, 0.0f, 0.0f);
		ui.BeginBox("##nav_follow_slot", slot);
		ui.BeginProperty("Follow");
		ui.Button((target ? target.GetName() : agent.Follow ? std::string("Missing entity") : std::string("None (drop an entity)")) + "###nav_follow",
			{ .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true, .Dim = !target });
		if (agent.Follow && ui.Button("###nav_follow_clear", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close })) agent.Follow = 0;
		ui.EndProperty();
		ui.EndBox();
		UI::DragPayload dropped;
		if (ui.AcceptDrop("##nav_follow_slot", "entity", &dropped))
		{
			const uint64 id = std::strtoull(dropped.Data.c_str(), nullptr, 10);
			if (id != m_Selected.GetUUID()) agent.SetFollow(id);
		}
		ui.SetTooltip("It goes after this entity; scripts: Get<NavAgentComponent>().SetDestination(point)");
		if (IsPlaying())
		{
			const char* state = agent.PathFailed ? "No way there" : agent.Arrived ? "Arrived" : agent.Path.empty() ? "Idle" : "Walking";
			ui.LabelDim(std::string(state) + "  (" + std::to_string(agent.Path.size()) + " path points)");
		}
		if (!m_Selected.HasComponent<CharacterControllerComponent>()) ui.LabelDim("No Character Controller: it glides along the surface");
		ui.PopID();
	}

	if (m_Selected.HasComponent<CharacterControllerComponent>() && ComponentHeader<CharacterControllerComponent>(ui, "Character Controller"))
	{
		ui.PushID("character");
		auto& cc = m_Selected.GetComponent<CharacterControllerComponent>();
		ui.DragFloat("Radius", cc.Radius, 0.01f, 0.05f, 10.0f);
		ui.DragFloat("Height", cc.Height, 0.01f, 0.1f, 20.0f);
		cc.Height = std::max(cc.Height, cc.Radius * 2.0f);
		float offset[3] = { cc.Offset.x, cc.Offset.y, cc.Offset.z };
		if (ui.DragFloat3("Centre", offset, 0.01f)) cc.Offset = { offset[0], offset[1], offset[2] };
		ui.SetTooltip("The capsule's centre from the entity (half the height: the feet at the entity's position)");
		ui.SliderFloat("Slope limit", cc.SlopeLimit, 0.0f, 89.0f, "%.0f deg");
		ui.SetTooltip("Steeper ground is a wall");
		ui.DragFloat("Step offset", cc.StepOffset, 0.01f, 0.0f, 2.0f);
		ui.SetTooltip("Edges up to this height are stepped over (stairs, kerbs)");
		ui.DragFloat("Push strength", cc.PushStrength, 0.05f, 0.0f, 10.0f);
		ui.SetTooltip("How hard it shoves dynamic bodies (0: not at all)");
		if (IsPlaying()) ui.LabelColored(cc.Grounded ? "Grounded" : "In the air", cc.Grounded ? UI::Color::Hex(0x5CD6A9) : UI::Color::Hex(0xFFB35C));
		else ui.LabelDim("Scripts: Move(velocity * dt), then Grounded");
		ui.PopID();
	}

	if (m_Selected.HasComponent<CapsuleColliderComponent>() && ComponentHeader<CapsuleColliderComponent>(ui, "Capsule Collider"))
	{
		ui.PushID("capsule_collider");
		auto& collider = m_Selected.GetComponent<CapsuleColliderComponent>();
		ui.DragFloat("Radius", collider.Radius, 0.01f, 0.0f, 1000.0f);
		ui.DragFloat("Height", collider.Height, 0.01f, 0.0f, 1000.0f);
		ui.SetTooltip("End to end, round ends included (along the entity's Y axis)");
		float offset[3] = { collider.Offset.x, collider.Offset.y, collider.Offset.z };
		if (ui.DragFloat3("Offset", offset, 0.01f)) collider.Offset = { offset[0], offset[1], offset[2] };
		ui.Checkbox("Is trigger", collider.IsTrigger);
		ui.PopID();
	}

	if (m_Selected.HasComponent<SphereColliderComponent>() && ComponentHeader<SphereColliderComponent>(ui, "Sphere Collider"))
	{
		ui.PushID("sphere_collider");
		auto& collider = m_Selected.GetComponent<SphereColliderComponent>();
		ui.DragFloat("Radius", collider.Radius, 0.01f, 0.0f, 1000.0f);
		float offset[3] = { collider.Offset.x, collider.Offset.y, collider.Offset.z };
		if (ui.DragFloat3("Offset", offset, 0.01f)) collider.Offset = { offset[0], offset[1], offset[2] };
		ui.Checkbox("Is trigger", collider.IsTrigger);
		ui.SetTooltip("A trigger reports overlaps (OnTriggerEnter / Exit) and lets things through");
		ui.PopID();
	}

	// Scripts are attached / renamed in edit mode only: running instances are tied to their class.
	if (m_Selected.HasComponent<ScriptComponent>() && ComponentHeader<ScriptComponent>(ui, "Script", !IsPlaying()))
	{
		ui.PushID("script");
		auto& script = m_Selected.GetComponent<ScriptComponent>();
		if (IsPlaying())
		{
			ui.LabelDim(script.ClassName + "  (script)");
		}
		else
		{
			DrawScriptClassPicker(ui, m_Selected, 0);
		}
		DrawScriptFields(ui, m_Selected, 0);
		ui.PopID();

		// More scripts on the same entity: a section each (class, fields, Remove).
		size_t removeSlot = 0;
		for (size_t slot = 1; slot < script.Count(); ++slot)
		{
			ui.PushID(static_cast<int32>(1000 + slot));
			ui.Separator();
			ui.BeginRow();
			ui.Label("Script " + std::to_string(slot + 1) + (script.ClassAt(slot).empty() ? std::string() : ": " + script.ClassAt(slot)));
			ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
			if (!IsPlaying() && ui.Button("Remove###remove_script", { .Height = 24.0f })) removeSlot = slot;
			ui.EndRow();
			if (!IsPlaying()) DrawScriptClassPicker(ui, m_Selected, slot);
			DrawScriptFields(ui, m_Selected, slot);
			ui.PopID();
		}
		if (removeSlot > 0) script.RemoveAt(removeSlot);
	}

	// Add Component: a searchable menu of what the entity doesn't have yet.
	ui.Separator();
	if (ui.Button("Add Component", { .Width = UI::Size::Grow(), .Primary = true, .Height = 30.0f }))
	{
		m_AddComponentSearch.clear();
		m_AddComponentFocus = true;
		ui.OpenPopup("##add_component");
	}
	DrawAddComponentMenu(ui, { m_Selected });

	DrawComponentMenu(ui);

	ui.PopID();
}

void EditorLayer::DrawSettingsWindow(UI::Context& ui)
{
	RHIDevice& device = Application::Get().GetDevice();

	UI::WindowOptions options;
	options.Position = { 934.0f, 80.0f };   // right of the assets window
	options.Width = 360.0f;
	options.MaxHeight = 640.0f;

	if (!BeginPanel(ui, "Settings", &m_ShowSettings, options))
	{
		return;
	}

	if (FoldHeader(ui, "Appearance", UI::Icon::Picture, UI::Color::Hex(0xD98CF0)))
	{
		ui.BeginProperty("Theme");
		for (const bool light : { false, true })
		{
			if (ui.Button(light ? "Light###theme_light" : "Dark###theme_dark", { .Width = UI::Size::Grow(), .Primary = m_LightTheme == light }))
			{
				m_LightTheme = light;
				ui.SetTheme(light ? UI::Theme::Light() : UI::Theme::Dark());
			}
		}
		ui.EndProperty();
		if (ui.Button("Reset the windows' places", { .Width = UI::Size::Grow() })) ui.ResetLayout();   // drag the corner grip to resize, double-click it for the default size
	}
	if (FoldHeader(ui, "Scene view", UI::Icon::Grid, UI::Color::Hex(0x7FB8FF)))
	{
		ui.DragFloat("Snap moves", m_SnapMove, 0.01f, 0.01f, 100.0f, "%.2f m");
		ui.DragFloat("Snap rotations", m_SnapRotate, 0.5f, 0.5f, 90.0f, "%.1f deg");
		ui.DragFloat("Grid spacing", m_GridStep, 0.05f, 0.05f, 100.0f, "%.2f m");
		ui.DragFloat("Grid extent", m_GridExtent, 0.5f, 1.0f, 1000.0f, "%.0f m");
		if (ui.DragFloat("Fly speed", m_DefaultFlySpeed, 0.1f, 0.5f, 200.0f, "%.1f m/s")) m_EditorCamera.FlySpeed = m_DefaultFlySpeed;
		ui.Checkbox("All colliders", m_ShowColliders);
		ui.SetTooltip("Physics shapes of every entity (otherwise only the selection's)");
		ui.Checkbox("Navigation", m_ShowNavigation);
		ui.SetTooltip("Where Nav Agents can walk (green), and their paths while playing (baked from the static colliders)");
	}
	if (FoldHeader(ui, "Rendering and sound", UI::Icon::Gear, UI::Color::Hex(0xC9CED6)))
	{
		bool vsync = device.IsVSync();
		if (ui.Checkbox("VSync", vsync)) device.SetVSync(vsync);
		ui.Checkbox("Anti-aliasing", m_AntiAliasing);
		ui.SetTooltip("Off: jagged edges in every scene. On: as each scene says (World tab)");
		if (UI::UIRenderer* uiRenderer = Application::Get().GetUIRenderer())
		{
			bool cached = uiRenderer->GetStats().Cached;
			if (ui.Checkbox("Interface cache", cached)) uiRenderer->SetCaching(cached);
			ui.SetTooltip("Draw the interface again only when it changes (else one image of it); off: every element every frame");
		}
		ui.SliderFloat("Master volume", m_MasterVolume, 0.0f, 1.0f);
		ui.LabelDim(Application::Get().GetAudio().GetDeviceName());
	}
	if (FoldHeader(ui, "Development", UI::Icon::Code, UI::Color::Hex(0x7BD389)))
	{
		ui.Checkbox("Pause simulation", m_Paused);
		ui.Checkbox("Engine stats", m_ShowStats);
		ui.Checkbox("Shader reload log", m_ShowReloads);
		ui.BeginRow();
		if (ui.Button("Rebuild scripts", { .Width = UI::Size::Grow() })) m_Scripts.RequestRebuild();
		if (ui.Button("Reload shaders", { .Width = UI::Size::Grow() })) Application::Get().GetShaderLibrary().ReloadAll();
		ui.EndRow();
	}

	if (m_Settings.DrawSettings)
	{
		ui.Separator();
		m_Settings.DrawSettings(*this, ui);
	}

	EndPanel(ui);
}


// What the engine runs on, and what the scene costs to draw (Settings > Engine stats).
void EditorLayer::DrawStatsWindow(UI::Context& ui)
{
	if (!m_ShowStats) return;
	UI::WindowOptions options;
	options.Position = { 320.0f, 90.0f };
	options.Width = 400.0f;
	if (!BeginPanel(ui, "Engine stats", &m_ShowStats, options)) return;

	Application& app = Application::Get();
	RHIDevice& device = app.GetDevice();
	const RHIAdapterInfo& adapter = device.GetAdapterInfo();
	const RHICapabilities& caps = device.GetCapabilities();
	const SceneRenderStats& stats = m_Renderer->GetStats();
	const Extent2D extent = device.GetSwapchainExtent();

	auto line = [&](const char* name, const std::string& value)
	{
		ui.BeginRow();
		ui.LabelDim(name);
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		ui.Label(value);
		ui.EndRow();
	};
	const float fps = app.GetFPS();
	line("Frame", std::format("{:.0f} FPS  ({:.2f} ms)", fps, fps > 0.0f ? 1000.0f / fps : 0.0f));
	line("Backend", ToString(device.GetBackend()));
	line("GPU", adapter.Name);
	line("Video memory", std::format("{} MB", adapter.DedicatedVideoMemory / (1024 * 1024)));
	line("Swapchain", std::format("{} x {}, {} frames in flight", extent.Width, extent.Height, device.GetFramesInFlight()));
	line("Bindless", std::format("{} textures, {} samplers, {} buffers", caps.MaxBindlessTextures, caps.MaxBindlessSamplers, caps.MaxBindlessBuffers));
	ui.Separator();
	line("Entities", std::to_string(stats.Entities));
	line("Draw calls", std::format("{}  (+{} shadow)", stats.DrawCalls, stats.ShadowDrawCalls));
	line("Instanced / culled", std::format("{} / {}", stats.Instanced, stats.Culled));
	line("Plants drawn", std::to_string(stats.Foliage));
	line("Post passes", std::to_string(stats.PostPasses));
	line("Scripts running", std::to_string(m_Scripts.GetRunningScriptCount()));
	ui.Separator();
	ColorEdit(ui, "Clear colour", m_ClearColor);
	EndPanel(ui);
}

// The last shader reloads, with the compiler's errors (Settings > Shader reload log).
void EditorLayer::DrawReloadWindow(UI::Context& ui)
{
	if (!m_ShowReloads) return;
	UI::WindowOptions options;
	options.Position = { 740.0f, 90.0f };
	options.Width = 560.0f;
	options.MaxHeight = 460.0f;
	if (!BeginPanel(ui, "Shader hot reload", &m_ShowReloads, options)) return;

	ui.BeginRow();
	ui.LabelDim("Edit any file in Content/Assets/Shaders and save.");
	ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
	if (ui.Button("Reload all (F5)", { .Height = 24.0f })) Application::Get().GetShaderLibrary().ReloadAll();
	ui.EndRow();
	ui.Separator();
	if (m_ReloadLog.empty()) ui.LabelDim("No reload yet");
	for (const ShaderReloadEvent& e : m_ReloadLog)
	{
		const UI::Color color = UI::Color::Hex(e.Success ? 0x66E08A : 0xFF6B6B);
		ui.BeginRow();
		ui.Symbol(e.Success ? UI::Icon::Check : UI::Icon::Close, 11.0f, color);
		ui.LabelColored(e.Path, color);
		ui.EndRow();
		if (!e.Success && !e.Log.empty()) ui.TextWrapped(e.Log);
	}
	EndPanel(ui);
}

// ------------------------------------------------------------------------------------------------
// Several entities: the components they all have, a dash where their values differ,
// an edit goes to all of them (Unity / Unreal multi-object editing)
// ------------------------------------------------------------------------------------------------

namespace
{
	template<typename C>
	std::vector<C*> CommonComponents(const std::vector<Entity>& selection)
	{
		std::vector<C*> items;
		for (const Entity& e : selection)
		{
			C* c = e.TryGetComponent<C>();
			if (!c) return {};   // not on all of them: not shown
			items.push_back(c);
		}
		return items;
	}
}

template<typename C>
bool EditorLayer::MultiComponentHeader(UI::Context& ui, const char* title, const std::vector<Entity>& selection, bool removable)
{
	const EditorStyle::Kind kind = EditorStyle::KindOfComponent(title);
	bool menu = false;
	const bool open = FoldHeader(ui, title, kind.Icon, kind.Color, &menu);
	if (menu) OnComponentHeaderRightClick<C>(ui, title, removable);
	return open && !selection.empty();
}

void EditorLayer::DrawMultiInspector(UI::Context& ui)
{
	const UI::Theme& t = ui.GetTheme();
	const std::vector<Entity> selection = GetSelection();
	ui.PushID("multi");

	ui.LabelColored(std::to_string(selection.size()) + " entities selected", t.Accent);
	ui.TextWrapped("Shared components; a dash means the values differ. An edit applies to all.");

	// Name: a dash (placeholder) when they differ; typing renames them all.
	{
		const std::string& first = selection[0].GetName();
		bool same = true;
		for (const Entity& e : selection) same &= e.GetName() == first;
		if (!same && m_MultiNameBuffer.empty() && !ui.WantsKeyboard()) m_MultiNameBuffer.clear();
		std::string& buffer = same ? selection[0].GetComponent<TagComponent>().Name : m_MultiNameBuffer;
		if (ui.InputText("Name", buffer, { .Placeholder = same ? std::string_view() : std::string_view(ui.MixedText()), .MaxLength = 48 }))
		{
			for (const Entity& e : selection) e.GetComponent<TagComponent>().Name = buffer;
		}
	}

	MultiCheckbox(ui, CommonComponents<TagComponent>(selection), "Active", [](TagComponent& c) -> bool& { return c.Active; });

	// Transform (every entity has one).
	if (MultiComponentHeader<TransformComponent>(ui, "Transform", selection, false))
	{
		const auto items = CommonComponents<TransformComponent>(selection);
		MultiDrag3(ui, items, "Position", [](TransformComponent& c) -> glm::vec3& { return c.Position; }, 0.02f);
		MultiDrag3(ui, items, "Rotation", [](TransformComponent& c) -> glm::vec3& { return c.Rotation; }, 0.5f, "%.1f", glm::degrees(1.0f));
		MultiDrag3(ui, items, "Scale", [](TransformComponent& c) -> glm::vec3& { return c.Scale; }, 0.01f);
	}

	if (auto items = CommonComponents<MeshRendererComponent>(selection); !items.empty() && MultiComponentHeader<MeshRendererComponent>(ui, "Mesh Renderer", selection))
	{
		ui.PushID("mesh");
		// Mesh: lit when they all use it; a click gives it to all.
		MeshLibrary& meshes = m_Assets->GetMeshes();
		ui.BeginRow();
		for (const std::string& name : meshes.GetNames())
		{
			if (name.find('#') != std::string::npos) continue;
			const Ref<Mesh> mesh = meshes.Get(name);
			bool all = true;
			for (auto* c : items) all &= c->MeshAsset == mesh;
			if (ui.Button(name, { .Width = UI::Size::Grow(), .Primary = all, .Height = 24.0f }))
			{
				for (auto* c : items) c->MeshAsset = mesh;
			}
		}
		ui.EndRow();
		MultiColor(ui, items, "Colour", [](MeshRendererComponent& c) { return &c.Color.r; });
		MultiSlider(ui, items, "Metallic", [](MeshRendererComponent& c) -> float& { return c.Metallic; }, 0.0f, 1.0f);
		MultiSlider(ui, items, "Roughness", [](MeshRendererComponent& c) -> float& { return c.Roughness; }, 0.0f, 1.0f);
		MultiColor(ui, items, "Emissive", [](MeshRendererComponent& c) { return &c.Emissive.r; });
		MultiDrag(ui, items, "Emissive strength", [](MeshRendererComponent& c) -> float& { return c.EmissiveStrength; }, 0.05f, 0.0f, 100.0f);

		// Base colour texture for all (the other maps: one entity at a time).
		TextureLibrary& textures = m_Assets->GetTextures();
		ui.LabelDim("Base colour texture");
		ui.BeginRow();
		bool none = true;
		for (auto* c : items) none &= !c->Texture;
		if (ui.Button("None###multi_tex_none", { .Width = UI::Size::Grow(), .Primary = none, .Height = 24.0f }))
		{
			for (auto* c : items) c->Texture = nullptr;
		}
		int inRow = 1;
		for (const std::string& name : textures.GetNames())
		{
			if (AssetManager::IsLinearName(name)) continue;
			if (inRow++ == 3) { ui.EndRow(); ui.BeginRow(); inRow = 2; }
			const Ref<RHITexture> texture = textures.Get(name);
			bool all = true;
			for (auto* c : items) all &= c->Texture == texture;
			const size_t slash = name.find_last_of("/#");
			if (ui.Button((slash == std::string::npos ? name : name.substr(slash + 1)) + "###multi_tex_" + name, { .Width = UI::Size::Grow(), .Primary = all, .Height = 24.0f }))
			{
				for (auto* c : items) c->Texture = texture;
			}
		}
		ui.EndRow();
		ui.PopID();
	}

	if (auto items = CommonComponents<CameraComponent>(selection); !items.empty() && MultiComponentHeader<CameraComponent>(ui, "Camera", selection))
	{
		ui.PushID("camera");
		MultiDrag(ui, items, "Near", [](CameraComponent& c) -> float& { return c.Near; }, 0.002f, 0.01f, 10.0f, "%.3f");
		MultiDrag(ui, items, "Far", [](CameraComponent& c) -> float& { return c.Far; }, 1.0f, 1.0f, 5000.0f, "%.0f");
		MultiCheckbox(ui, items, "Primary", [](CameraComponent& c) -> bool& { return c.Primary; });
		ui.PopID();
	}

	if (auto items = CommonComponents<DirectionalLightComponent>(selection); !items.empty() && MultiComponentHeader<DirectionalLightComponent>(ui, "Directional Light", selection))
	{
		ui.PushID("light");
		MultiColor(ui, items, "Colour", [](DirectionalLightComponent& c) { return &c.Color.r; });
		MultiDrag(ui, items, "Intensity", [](DirectionalLightComponent& c) -> float& { return c.Intensity; }, 0.01f, 0.0f, 20.0f);
		MultiSlider(ui, items, "Ambient", [](DirectionalLightComponent& c) -> float& { return c.Ambient; }, 0.0f, 1.0f);
		MultiCheckbox(ui, items, "Cast shadows", [](DirectionalLightComponent& c) -> bool& { return c.CastShadows; });
		MultiDrag(ui, items, "Shadow distance", [](DirectionalLightComponent& c) -> float& { return c.ShadowDistance; }, 0.5f, 1.0f, 500.0f, "%.0f");
		ui.PopID();
	}

	if (auto items = CommonComponents<PointLightComponent>(selection); !items.empty() && MultiComponentHeader<PointLightComponent>(ui, "Point Light", selection))
	{
		ui.PushID("point");
		MultiColor(ui, items, "Colour", [](PointLightComponent& c) { return &c.Color.r; });
		MultiDrag(ui, items, "Intensity", [](PointLightComponent& c) -> float& { return c.Intensity; }, 0.05f, 0.0f, 200.0f);
		MultiDrag(ui, items, "Range", [](PointLightComponent& c) -> float& { return c.Range; }, 0.05f, 0.1f, 200.0f);
		ui.PopID();
	}

	if (auto items = CommonComponents<SpotLightComponent>(selection); !items.empty() && MultiComponentHeader<SpotLightComponent>(ui, "Spot Light", selection))
	{
		ui.PushID("spot");
		MultiColor(ui, items, "Colour", [](SpotLightComponent& c) { return &c.Color.r; });
		MultiDrag(ui, items, "Intensity", [](SpotLightComponent& c) -> float& { return c.Intensity; }, 0.05f, 0.0f, 200.0f);
		MultiDrag(ui, items, "Range", [](SpotLightComponent& c) -> float& { return c.Range; }, 0.05f, 0.1f, 200.0f);
		ui.PopID();
	}
	if (auto items = CommonComponents<AudioSourceComponent>(selection); !items.empty() && MultiComponentHeader<AudioSourceComponent>(ui, "Audio Source", selection))
	{
		ui.PushID("audio");
		MultiSlider(ui, items, "Volume", [](AudioSourceComponent& c) -> float& { return c.Volume; }, 0.0f, 2.0f);
		MultiSlider(ui, items, "Pitch", [](AudioSourceComponent& c) -> float& { return c.Pitch; }, 0.1f, 3.0f);
		MultiCheckbox(ui, items, "Loop", [](AudioSourceComponent& c) -> bool& { return c.Loop; });
		MultiCheckbox(ui, items, "3D (spatial)", [](AudioSourceComponent& c) -> bool& { return c.Spatial; });
		MultiSlider(ui, items, "Reverb", [](AudioSourceComponent& c) -> float& { return c.Reverb; }, 0.0f, 1.0f);
		ui.PopID();
	}
	if (auto items = CommonComponents<RigidbodyComponent>(selection); !items.empty() && MultiComponentHeader<RigidbodyComponent>(ui, "Rigidbody", selection))
	{
		ui.PushID("rigidbody");
		MultiDrag(ui, items, "Mass", [](RigidbodyComponent& c) -> float& { return c.Mass; }, 0.05f, 0.01f, 10000.0f);
		MultiDrag(ui, items, "Gravity scale", [](RigidbodyComponent& c) -> float& { return c.GravityScale; }, 0.02f, -10.0f, 10.0f);
		MultiSlider(ui, items, "Bounciness", [](RigidbodyComponent& c) -> float& { return c.Restitution; }, 0.0f, 1.0f);
		MultiSlider(ui, items, "Friction", [](RigidbodyComponent& c) -> float& { return c.Friction; }, 0.0f, 2.0f);
		MultiCheckbox(ui, items, "Freeze rotation", [](RigidbodyComponent& c) -> bool& { return c.FreezeRotation; });
		MultiCheckbox(ui, items, "Continuous", [](RigidbodyComponent& c) -> bool& { return c.Continuous; });
		ui.PopID();
	}
	if (auto items = CommonComponents<BoxColliderComponent>(selection); !items.empty() && MultiComponentHeader<BoxColliderComponent>(ui, "Box Collider", selection))
	{
		ui.PushID("box_collider");
		MultiDrag3(ui, items, "Size", [](BoxColliderComponent& c) -> glm::vec3& { return c.Size; }, 0.01f);
		MultiCheckbox(ui, items, "Is trigger", [](BoxColliderComponent& c) -> bool& { return c.IsTrigger; });
		ui.PopID();
	}
	if (auto items = CommonComponents<CapsuleColliderComponent>(selection); !items.empty() && MultiComponentHeader<CapsuleColliderComponent>(ui, "Capsule Collider", selection))
	{
		ui.PushID("capsule_collider");
		MultiDrag(ui, items, "Radius", [](CapsuleColliderComponent& c) -> float& { return c.Radius; }, 0.01f, 0.0f, 1000.0f);
		MultiDrag(ui, items, "Height", [](CapsuleColliderComponent& c) -> float& { return c.Height; }, 0.01f, 0.0f, 1000.0f);
		MultiCheckbox(ui, items, "Is trigger", [](CapsuleColliderComponent& c) -> bool& { return c.IsTrigger; });
		ui.PopID();
	}
	if (auto items = CommonComponents<SphereColliderComponent>(selection); !items.empty() && MultiComponentHeader<SphereColliderComponent>(ui, "Sphere Collider", selection))
	{
		ui.PushID("sphere_collider");
		MultiDrag(ui, items, "Radius", [](SphereColliderComponent& c) -> float& { return c.Radius; }, 0.01f, 0.0f, 1000.0f);
		MultiCheckbox(ui, items, "Is trigger", [](SphereColliderComponent& c) -> bool& { return c.IsTrigger; });
		ui.PopID();
	}

	if (auto items = CommonComponents<ScriptComponent>(selection); !items.empty() && MultiComponentHeader<ScriptComponent>(ui, "Script", selection, !IsPlaying()))
	{
		ui.PushID("script");
		const std::string& first = items[0]->ClassName;
		bool same = true;
		for (auto* c : items) same &= c->ClassName == first;
		ui.LabelDim(same ? first + "  (script)" : std::string(ui.MixedText()) + "  (different scripts)");
		ui.PopID();
	}

	// Components on only some of them are not shown: say so.
	size_t partial = 0;
	auto countPartial = [&](auto* tag)
	{
		using C = std::remove_pointer_t<decltype(tag)>;
		size_t with = 0;
		for (const Entity& e : selection) with += e.HasComponent<C>() ? 1 : 0;
		if (with > 0 && with < selection.size()) ++partial;
	};
	countPartial(static_cast<MeshRendererComponent*>(nullptr));
	countPartial(static_cast<CameraComponent*>(nullptr));
	countPartial(static_cast<DirectionalLightComponent*>(nullptr));
	countPartial(static_cast<PointLightComponent*>(nullptr));
	countPartial(static_cast<SpotLightComponent*>(nullptr));
	countPartial(static_cast<ScriptComponent*>(nullptr));
	if (partial > 0)
	{
		ui.Separator();
		ui.TextWrapped(std::to_string(partial) + " component type(s) only on some of them: select fewer to edit those.");
	}
	ui.Separator();
	if (ui.Button("Add Component to all", { .Width = UI::Size::Grow(), .Primary = true, .Height = 30.0f }))
	{
		m_AddComponentSearch.clear();
		m_AddComponentFocus = true;
		ui.OpenPopup("##add_component");
	}
	DrawAddComponentMenu(ui, selection);
	DrawComponentMenu(ui);
	ui.PopID();
}

// ------------------------------------------------------------------------------------------------
// Add Component: searchable list (Unity's Add Component button)
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawAddComponentMenu(UI::Context& ui, const std::vector<Entity>& targets)
{
	DrawNewScriptPopup(ui);
	if (!ui.BeginPopup("##add_component"))
	{
		return;
	}
	if (m_AddComponentFocus)
	{
		ui.SetKeyboardFocus("###add_component_search");
		m_AddComponentFocus = false;
	}
	UI::BoxStyle body;
	body.Dir = UI::Direction::Column;
	body.Width = UI::Size::Fixed(260.0f);
	body.Gap = 2.0f;
	ui.BeginBox({}, body);
	ui.InputText("###add_component_search", m_AddComponentSearch, { .Placeholder = "Search components" });

	struct Choice
	{
		const char* Name;
		const char* Keywords;
		std::function<bool(Entity)> Has;
		std::function<void(Entity)> Add;
	};
	const Ref<Mesh> cube = m_Assets->GetMeshes().Get("cube");
	const std::vector<Choice> choices = {
		{ "Mesh Renderer", "mesh model render material pbr", [](Entity e) { return e.HasComponent<MeshRendererComponent>(); }, [cube](Entity e) { e.AddComponent<MeshRendererComponent>().MeshAsset = cube; } },
		{ "Camera", "camera view", [](Entity e) { return e.HasComponent<CameraComponent>(); }, [](Entity e) { e.AddComponent<CameraComponent>().Primary = false; } },
		{ "Directional Light", "sun light shadow", [](Entity e) { return e.HasComponent<DirectionalLightComponent>(); }, [](Entity e) { e.AddComponent<DirectionalLightComponent>(); } },
		{ "Point Light", "lamp bulb light", [](Entity e) { return e.HasComponent<PointLightComponent>(); }, [](Entity e) { e.AddComponent<PointLightComponent>(); } },
		{ "Spot Light", "spot cone light torch", [](Entity e) { return e.HasComponent<SpotLightComponent>(); }, [](Entity e) { e.AddComponent<SpotLightComponent>(); } },
		{ "Animation", "animation keyframe tween move timeline", [](Entity e) { return e.HasComponent<AnimationComponent>(); },
			[](Entity e) { Animation::AddKey(e.AddComponent<AnimationComponent>(), 0.0f, e.GetTransform()); } },
		{ "Particle System", "particles effect fx fire smoke sparks emitter", [](Entity e) { return e.HasComponent<ParticleEmitterComponent>(); },
			[](Entity e) { Particles::ApplyPreset(e.AddComponent<ParticleEmitterComponent>(), "Sparks"); } },
		{ "Audio Source", "sound audio music wav speaker", [](Entity e) { return e.HasComponent<AudioSourceComponent>(); }, [](Entity e) { e.AddComponent<AudioSourceComponent>(); } },
		{ "Rigidbody", "physics body gravity mass dynamic kinematic", [](Entity e) { return e.HasComponent<RigidbodyComponent>(); },
			[](Entity e)
			{
				e.AddComponent<RigidbodyComponent>();
				if (!e.HasComponent<BoxColliderComponent>() && !e.HasComponent<SphereColliderComponent>() && !e.HasComponent<CapsuleColliderComponent>() && !e.HasComponent<MeshColliderComponent>()) AddFittedCollider(e);   // a body needs a shape
			} },
		{ "Joint", "physics joint hinge rope chain spring pendulum constraint", [](Entity e) { return e.HasComponent<JointComponent>(); },
			[](Entity e)
			{
				e.AddComponent<JointComponent>();
				if (!e.HasComponent<RigidbodyComponent>()) e.AddComponent<RigidbodyComponent>();   // a joint moves a body
			} },
		{ "Box Collider", "physics collision box cube trigger", [](Entity e) { return e.HasComponent<BoxColliderComponent>(); }, [](Entity e) { AddFittedCollider(e, false); } },
		{ "Mesh Collider", "physics collision mesh triangles concave convex hull level model exact", [](Entity e) { return e.HasComponent<MeshColliderComponent>(); },
			[](Entity e)
			{
				// A model's root has no mesh of its own: its parts get one each.
				auto add = [](auto&& self, Entity entity) -> int
				{
					int added = 0;
					if (entity.HasComponent<MeshRendererComponent>() && !entity.HasComponent<MeshColliderComponent>()) { entity.AddComponent<MeshColliderComponent>(); ++added; }
					for (entt::entity child : entity.GetChildren()) added += self(self, entity.GetScene()->Wrap(child));
					return added;
				};
				if (e.HasComponent<MeshRendererComponent>()) e.AddComponent<MeshColliderComponent>();
				else if (add(add, e) == 0) e.AddComponent<MeshColliderComponent>();
			} },
		{ "Sphere Collider", "physics collision sphere ball trigger", [](Entity e) { return e.HasComponent<SphereColliderComponent>(); }, [](Entity e) { AddFittedCollider(e, true); } },
		{ "Spline", "spline curve path rail route bezier", [](Entity e) { return e.HasComponent<SplineComponent>(); },
			[](Entity e) { e.AddComponent<SplineComponent>(); } },
		{ "Spline Follower", "spline follower path rail move along platform patrol", [](Entity e) { return e.HasComponent<SplineFollowerComponent>(); },
			[](Entity e) { e.AddComponent<SplineFollowerComponent>(); } },
		{ "Radial Force", "radial force explosion blast vortex push pull impulse", [](Entity e) { return e.HasComponent<RadialForceComponent>(); },
			[](Entity e) { e.AddComponent<RadialForceComponent>(); } },
		{ "Terrain", "terrain landscape ground heightmap height map sculpt hills mountains", [](Entity e) { return e.HasComponent<TerrainComponent>(); },
			[](Entity e)
			{
				auto& terrain = e.AddComponent<TerrainComponent>();
				Terrain::EnsureHeights(terrain);
				if (!e.HasComponent<MeshRendererComponent>())
				{
					auto& renderer = e.AddComponent<MeshRendererComponent>();
					renderer.Color = { 0.36f, 0.52f, 0.28f, 1.0f };   // grass
					renderer.Roughness = 0.9f;
				}
			} },
		{ "Reflection Probe", "reflection probe cubemap environment mirror shiny room", [](Entity e) { return e.HasComponent<ReflectionProbeComponent>(); },
			[](Entity e) { e.AddComponent<ReflectionProbeComponent>(); } },
		{ "Water", "water lake sea ocean river pool swim float buoyancy waves", [](Entity e) { return e.HasComponent<WaterComponent>(); },
			[](Entity e) { e.AddComponent<WaterComponent>(); } },
		{ "Foliage", "foliage grass trees plants vegetation scatter rocks terrain forest", [](Entity e) { return e.HasComponent<FoliageComponent>(); },
			[](Entity e) { e.AddComponent<FoliageComponent>(); } },
		{ "Text Render", "text render label sign 3d world font score name", [](Entity e) { return e.HasComponent<TextRenderComponent>(); },
			[](Entity e) { e.AddComponent<TextRenderComponent>(); } },
		{ "Billboard", "billboard sprite face camera always facing", [](Entity e) { return e.HasComponent<BillboardComponent>(); },
			[](Entity e) { e.AddComponent<BillboardComponent>(); } },
		{ "Trail", "trail ribbon streak sword rocket magic renderer", [](Entity e) { return e.HasComponent<TrailComponent>(); },
			[](Entity e) { e.AddComponent<TrailComponent>(); } },
		{ "Rotating Movement", "rotating movement spin turn rotate coin fan", [](Entity e) { return e.HasComponent<RotatingMovementComponent>(); },
			[](Entity e) { e.AddComponent<RotatingMovementComponent>(); } },
		{ "Projectile Movement", "projectile movement bullet arrow grenade throw bounce", [](Entity e) { return e.HasComponent<ProjectileMovementComponent>(); },
			[](Entity e) { e.AddComponent<ProjectileMovementComponent>(); } },
		{ "Spring Arm", "spring arm camera boom third person follow", [](Entity e) { return e.HasComponent<SpringArmComponent>(); },
			[](Entity e) { e.AddComponent<SpringArmComponent>(); } },
		{ "Nav Agent", "navigation navmesh agent ai pathfinding follow chase", [](Entity e) { return e.HasComponent<NavAgentComponent>(); },
			[](Entity e) { e.AddComponent<NavAgentComponent>(); } },
		{ "Character Controller", "character controller player walk move fps third person", [](Entity e) { return e.HasComponent<CharacterControllerComponent>(); },
			[](Entity e) { e.AddComponent<CharacterControllerComponent>(); } },
		{ "Capsule Collider", "physics collision capsule character pill trigger", [](Entity e) { return e.HasComponent<CapsuleColliderComponent>(); },
			[](Entity e)
			{
				// Fitted to the mesh: its height, the larger of its width and depth.
				auto& collider = e.AddComponent<CapsuleColliderComponent>();
				if (auto* renderer = e.TryGetComponent<MeshRendererComponent>(); renderer && renderer->MeshAsset)
				{
					const glm::vec3 lo = renderer->MeshAsset->GetBoundsMin(), hi = renderer->MeshAsset->GetBoundsMax();
					collider.Radius = std::max(hi.x - lo.x, hi.z - lo.z) * 0.5f;
					collider.Height = std::max(hi.y - lo.y, collider.Radius * 2.0f);
					collider.Offset = (lo + hi) * 0.5f;
				}
			} },
	};
	std::vector<Choice> scriptChoices;   // one entry per script class of the module (Unity lists them too)
	std::vector<std::string> scriptNames;
	for (const std::string& name : m_Scripts.GetScriptNames()) scriptNames.push_back("Script: " + name);
	for (const std::string& label : scriptNames)
	{
		const std::string className = label.substr(8);
		// An entity takes several scripts: offered unless it already runs this one.
		scriptChoices.push_back({ label.c_str(), "script code behaviour c++",
			[className](Entity e) { const auto* scripts = e.TryGetComponent<ScriptComponent>(); return scripts && scripts->HasClass(className); },
			[className](Entity e)
			{
				if (auto* scripts = e.TryGetComponent<ScriptComponent>()) scripts->Add(className);
				else e.AddComponent<ScriptComponent>(className);
			} });
	}

	std::string search = m_AddComponentSearch;
	std::transform(search.begin(), search.end(), search.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	int shown = 0;
	std::vector<const Choice*> all;
	for (const Choice& choice : choices) all.push_back(&choice);
	if (!IsPlaying()) for (const Choice& choice : scriptChoices) all.push_back(&choice);   // scripts attach in edit mode
	for (const Choice* entry : all)
	{
		const Choice& choice = *entry;
		std::string haystack = std::string(choice.Name) + " " + choice.Keywords;
		std::transform(haystack.begin(), haystack.end(), haystack.begin(), [](unsigned char c) { return char(std::tolower(c)); });
		if (!search.empty() && haystack.find(search) == std::string::npos) continue;

		// Offered when at least one target lacks it; added to those.
		size_t missing = 0;
		for (const Entity& e : targets) missing += choice.Has(e) ? 0 : 1;
		const std::string label = std::string(choice.Name) + (missing == 0 ? "  (already there)" : "");
		if (ui.MenuItem(label + "###add_" + choice.Name, {}, missing > 0))
		{
			for (const Entity& e : targets) if (!choice.Has(e)) choice.Add(e);
			m_CollapsedComponents.erase(choice.Name);
		}
		++shown;
	}
	if (shown == 0) ui.LabelDim("No component matches");
	if (!IsPlaying() && !m_Scripts.GetSourceDirectory().empty())
	{
		ui.MenuSeparator();
		if (ui.MenuItem("New C++ script...###add_new_script"))
		{
			OpenNewScript(targets);
			ui.CloseCurrentPopup();
		}
	}
	ui.EndBox();
	ui.EndPopup();
}

// ------------------------------------------------------------------------------------------------
// Script classes: picker, new script from a template, open the source
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawScriptClassPicker(UI::Context& ui, Entity entity, size_t slot)
{
	auto& script = entity.GetComponent<ScriptComponent>();
	ui.BeginRow();
	const std::string current = script.ClassAt(slot).empty() ? std::string("Choose a script...") : script.ClassAt(slot);
	if (ui.Button(current + "###script_class_button", { .Width = UI::Size::Grow(), .Height = 26.0f, .AlignLeft = true, .TrailIcon = UI::Icon::ChevronDown }))
	{
		m_ScriptSearch.clear();
		m_ScriptSearchFocus = true;
		ui.OpenPopup("##script_class");
	}
	ui.SetTooltip("The script class this entity runs");
	if (ui.Button("Open###script_open", { .Height = 26.0f }) && !script.ClassAt(slot).empty()) OpenScriptSource(script.ClassAt(slot));
	ui.SetTooltip("Open the script's .cpp in your code editor (live coding rebuilds it when you save)");
	ui.EndRow();

	if (!ui.BeginPopup("##script_class")) return;
	if (m_ScriptSearchFocus)
	{
		ui.SetKeyboardFocus("###script_class_search");
		m_ScriptSearchFocus = false;
	}
	UI::BoxStyle body;
	body.Dir = UI::Direction::Column;
	body.Width = UI::Size::Fixed(240.0f);
	body.Gap = 2.0f;
	ui.BeginBox({}, body);
	ui.InputText("###script_class_search", m_ScriptSearch, { .Placeholder = "Search scripts" });
	std::string search = m_ScriptSearch;
	std::transform(search.begin(), search.end(), search.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	int shown = 0;
	for (const std::string& name : m_Scripts.GetScriptNames())
	{
		std::string lower = name;
		std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return char(std::tolower(c)); });
		if (!search.empty() && lower.find(search) == std::string::npos) continue;
		if (ui.MenuItem(name + (name == script.ClassAt(slot) ? "  (current)" : "") + "###class_" + name))
		{
			if (name != script.ClassAt(slot))
			{
				script.ClassAt(slot) = name;
				script.ValuesAt(slot).clear();   // another class: its own defaults
			}
			ui.CloseCurrentPopup();
		}
		++shown;
	}
	if (shown == 0) ui.LabelDim(m_Scripts.IsModuleLoaded() ? "No script matches" : "No script module loaded");
	if (!m_Scripts.GetSourceDirectory().empty())
	{
		ui.MenuSeparator();
		if (ui.MenuItem("New C++ script...###class_new"))
		{
			OpenNewScript({ entity });
			m_NewScriptReplaces = true;
			m_NewScriptSlot = slot;
			ui.CloseCurrentPopup();
		}
	}
	ui.EndBox();
	ui.EndPopup();
}

void EditorLayer::OpenNewScript(const std::vector<Entity>& targets)
{
	m_NewScriptReplaces = false;
	m_NewScriptSlot = 0;
	m_NewScriptTargets.clear();
	for (const Entity& e : targets) if (e) m_NewScriptTargets.push_back(e.GetUUID());
	m_NewScriptName = "NewScript";
	m_NewScriptError.clear();
	m_OpenNewScript = true;
	m_NewScriptFocus = true;
}

void EditorLayer::DrawNewScriptPopup(UI::Context& ui)
{
	if (m_OpenNewScript)
	{
		ui.OpenPopup("##new_script");
		m_OpenNewScript = false;
	}
	if (!ui.BeginPopup("##new_script")) return;
	if (m_NewScriptFocus)
	{
		ui.SetKeyboardFocus("###new_script_name");
		m_NewScriptFocus = false;
	}

	UI::BoxStyle body;
	body.Dir = UI::Direction::Column;
	body.Width = UI::Size::Fixed(300.0f);
	body.Pad = UI::Padding::All(4.0f);
	body.Gap = 6.0f;
	ui.BeginBox({}, body);
	ui.Label("New C++ script");
	ui.InputText("###new_script_name", m_NewScriptName, { .Placeholder = "Class name, e.g. Door", .MaxLength = 64 });
	const bool submitted = ui.IsLastItemSubmitted();
	const bool valid = ScriptEngine::IsValidClassName(m_NewScriptName);
	ui.LabelDim(valid ? "Creates " + m_NewScriptName + ".cpp in the script folder" : "Letters, digits and _ (not first)");
	if (!m_NewScriptError.empty()) ui.LabelColored(m_NewScriptError, UI::Color::Hex(0xFF6B6B));
	ui.BeginRow();
	const bool create = ui.Button("Create###new_script_create", { .Width = UI::Size::Grow(), .Primary = true, .Height = 26.0f }) || submitted;
	if (ui.Button("Cancel###new_script_cancel", { .Width = UI::Size::Grow(), .Height = 26.0f })) ui.CloseCurrentPopup();
	ui.EndRow();
	if (create && valid)
	{
		std::string path, error;
		if (m_Scripts.CreateScript(m_NewScriptName, &path, &error))
		{
			for (uint64 id : m_NewScriptTargets)
			{
				if (Entity e = m_Scene.FindEntityByUUID(id))
				{
					// Next to the scripts it already has (an empty first slot takes it).
					if (auto* scripts = e.TryGetComponent<ScriptComponent>(); scripts && !m_NewScriptReplaces) scripts->Add(m_NewScriptName);
					else if (scripts) scripts->ClassAt(std::min(m_NewScriptSlot, scripts->Count() - 1)) = m_NewScriptName;
					else e.AddComponent<ScriptComponent>(m_NewScriptName);
				}
			}
			m_PendingScriptClass = m_NewScriptName;
			m_CollapsedComponents.erase("Script");
			m_SceneStatus = "Created " + m_NewScriptName + ".cpp: compiling...";
			OpenScriptSource(m_NewScriptName);
			ui.CloseCurrentPopup();
		}
		else
		{
			m_NewScriptError = error;
		}
	}
	ui.EndBox();
	ui.EndPopup();
}

void EditorLayer::OpenScriptSource(const std::string& className)
{
	const std::string path = m_Scripts.FindScriptSource(className);
	if (path.empty())
	{
		m_SceneStatus = "No source found for " + className + (m_Scripts.GetSourceDirectory().empty() ? " (live coding is off)" : "");
		return;
	}
	if (!Platform::OpenWithDefaultApp(path)) m_SceneStatus = "Cannot open " + path;
}

// ------------------------------------------------------------------------------------------------
// Prefab copy: where it comes from, Apply / Revert / Select / Unpack
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawPrefabHeader(UI::Context& ui)
{
	Entity root = PrefabRootOf(m_Selected);
	if (!root)
	{
		return;
	}
	const UI::Theme& t = ui.GetTheme();
	const std::string path = root.GetComponent<PrefabInstanceComponent>().Path;
	const size_t slash = path.find_last_of("/:");
	const std::string file = slash == std::string::npos ? path : path.substr(slash + 1);

	UI::BoxStyle box;
	box.Dir = UI::Direction::Column;
	box.Width = UI::Size::Grow();
	box.Pad = UI::Padding::All(8.0f);
	box.Gap = 6.0f;
	box.Radius = t.WidgetRadius;
	box.Background = UI::Color::Hex(0x5CD6A9, 0.12f);
	box.BorderColor = UI::Color::Hex(0x5CD6A9, 0.6f);
	box.BorderWidth = 1.0f;
	ui.BeginBox("##prefab_header", box);
	ui.LabelColored(root == m_Selected ? "Prefab copy: " + file : "Part of the prefab copy " + root.GetName() + " (" + file + ")", UI::Color::Hex(0x5CD6A9));
	// Its own changes (kept when the prefab is applied from another copy).
	if (const SceneSerializer::Json* prefab = GetPrefabData(path))
	{
		const std::vector<PrefabOverride> overrides = PrefabOverrides::Diff(*prefab, m_Scene, root, GetSerializerContext());
		if (overrides.empty())
		{
			ui.LabelDim("Same as the prefab");
		}
		else
		{
			ui.LabelDim(std::to_string(overrides.size()) + " override" + (overrides.size() > 1 ? "s" : "") + " (kept when the prefab changes)");
			std::string list;
			for (size_t i = 0; i < overrides.size() && i < 12; ++i) list += (i ? "\n" : "") + overrides[i].Describe();
			if (overrides.size() > 12) list += "\n...";
			ui.SetTooltip(list);
		}
	}
	ui.BeginRow();
	if (ui.Button("Select", { .Width = UI::Size::Grow(), .Height = 24.0f }))
	{
		// Show the prefab file in the content browser.
		const size_t root_ = path.find("://");
		const size_t lastSlash = path.find_last_of('/');
		m_BrowserFolder = lastSlash != std::string::npos && lastSlash > root_ + 2 ? path.substr(0, lastSlash) : path.substr(0, root_ + 3);
		m_BrowserSearch.clear();
		m_BrowserSelected = path;
		m_BrowserSelection = { path };
		m_BottomTab = 0;
		m_ViewportMaximized = false;
	}
	ui.SetTooltip("Show the prefab file in the content browser");
	if (ui.Button("Apply", { .Width = UI::Size::Grow(), .Primary = true, .Height = 24.0f })) ApplyPrefab(root);
	ui.SetTooltip("Save this copy as the prefab, and update every other copy in the scene (they keep their own overrides)");
	if (ui.Button("Revert", { .Width = UI::Size::Grow(), .Height = 24.0f })) RevertPrefab(root);
	ui.SetTooltip("Throw this copy's changes away: back to the prefab (same place)");
	if (ui.Button("Unpack", { .Width = UI::Size::Grow(), .Height = 24.0f })) root.RemoveComponent<PrefabInstanceComponent>();
	ui.SetTooltip("Keep the entities, forget the link to the prefab");
	ui.EndRow();
	ui.EndBox();
}

// ------------------------------------------------------------------------------------------------
// Script fields: edit mode edits the values saved with the scene, play mode the running instance
// ------------------------------------------------------------------------------------------------

void EditorLayer::DrawScriptFields(UI::Context& ui, Entity entity, size_t slot)
{
	auto& script = entity.GetComponent<ScriptComponent>();

	if (IsPlaying())
	{
		ScriptFields live;
		if (!m_Scripts.GetLiveFields(m_Scene, entity, live, slot))
		{
			ui.LabelDim("Not running");
			return;
		}
		Entity ping;
		for (const ScriptField& field : live.Items())
		{
			ScriptValue value = ScriptEngine::ReadValue(field);
			if (ScriptFieldWidget(ui, ScriptFieldLabel(field.Name) + "###" + field.Name, field.Type, value, field.Min, field.Max, field.Speed, m_Scene, ping))
			{
				ScriptEngine::ApplyValues(live, { { field.Name, value } }, &m_Scene);
			}
		}
		if (!live.Items().empty()) ui.LabelDim("Live values: lost when the game stops");
		if (ping)
		{
			// Select the referenced entity and open its parents in the hierarchy.
			m_Selected = m_SelectionPrimary = ping;
			m_SelectionSet = { ping.GetUUID() };
			for (Entity p = ping.GetParent(); p; p = p.GetParent()) m_CollapsedEntities.erase(p.GetUUID());
		}
		return;
	}

	std::vector<ScriptEngine::FieldInfo> fields;
	if (!m_Scripts.DescribeFields(script.ClassAt(slot), fields))
	{
		if (script.ClassAt(slot).empty()) ui.LabelDim("Pick a script class above, or create one");
		else if (m_Scripts.IsBuilding() || script.ClassAt(slot) == m_PendingScriptClass) ui.LabelDim("Compiling " + script.ClassAt(slot) + "...");
		else ui.LabelDim("Unknown script class (not in the module)");
		return;
	}
	if (script.ClassAt(slot) == m_PendingScriptClass)
	{
		m_PendingScriptClass.clear();   // the new script is in the module
		m_SceneStatus = script.ClassAt(slot) + " is ready";
	}

	bool anyOverride = false;
	Entity ping;
	for (const ScriptEngine::FieldInfo& field : fields)
	{
		auto it = script.ValuesAt(slot).find(field.Name);
		const bool overridden = it != script.ValuesAt(slot).end() && it->second.Type == ScriptEngine::KindOf(field.Type);
		ScriptValue value = overridden ? it->second : ScriptValue{ ScriptEngine::KindOf(field.Type), field.Default, 0, field.DefaultText };
		anyOverride |= overridden;

		// Overridden values are marked like Unity's prefab overrides: a bullet before the name.
		const std::string label = (overridden ? "\xE2\x80\xA2 " : "") + ScriptFieldLabel(field.Name) + "###" + field.Name;
		if (ScriptFieldWidget(ui, label, field.Type, value, field.Min, field.Max, field.Speed, m_Scene, ping))
		{
			value.Type = ScriptEngine::KindOf(field.Type);
			script.ValuesAt(slot)[field.Name] = value;
		}
		if (overridden && field.Type != ScriptFieldType::Entity) ui.SetTooltip("Set for this entity (the script's default is used otherwise)");
	}
	if (ping)
	{
		// Select the referenced entity and open its parents in the hierarchy.
		m_Selected = m_SelectionPrimary = ping;
		m_SelectionSet = { ping.GetUUID() };
		for (Entity p = ping.GetParent(); p; p = p.GetParent()) m_CollapsedEntities.erase(p.GetUUID());
	}
	if (fields.empty()) ui.LabelDim("No fields: public variables (or TNGINE_FIELD ones) show here");

	// Values of fields the script does not declare any more.
	size_t stale = 0;
	for (const auto& [name, value] : script.ValuesAt(slot))
	{
		const bool known = std::any_of(fields.begin(), fields.end(), [&](const ScriptEngine::FieldInfo& f) { return f.Name == name; });
		if (!known) ++stale;
	}
	if (anyOverride || stale > 0)
	{
		const std::string reset = stale > 0 ? "Reset to defaults (" + std::to_string(stale) + " unused)" : std::string("Reset to defaults");
		if (ui.Button(reset, { .Width = UI::Size::Grow(), .Height = 22.0f })) script.ValuesAt(slot).clear();
		ui.SetTooltip("Forget the values set here: the script's defaults are used");
	}
}
