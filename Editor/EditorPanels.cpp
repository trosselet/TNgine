// Editor panels: engine UI (HUD, scene hierarchy, inspector, settings) and ImGui debug tools.

#include "EditorLayer.h"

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
	void ColorEdit(UI::Context& ui, std::string_view label, float* rgb)
	{
		const UI::Theme& t = ui.GetTheme();
		const std::string popup = std::string("##colour_") + std::string(label);

		ui.BeginRow();
		ui.LabelDim(label);
		ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
		UI::BoxStyle swatch;
		swatch.Width = UI::Size::Fixed(110.0f);
		swatch.Height = UI::Size::Fixed(24.0f);
		swatch.Radius = t.WidgetRadius;
		swatch.Background = UI::Color(rgb[0], rgb[1], rgb[2], 1.0f);
		swatch.BorderColor = t.WidgetBorder;
		swatch.BorderWidth = 1.0f;
		const UI::Interaction in = ui.BeginButtonBox(std::string("##swatch_") + std::string(label), swatch);
		ui.EndBox();
		ui.EndRow();
		if (in.Clicked) ui.OpenPopup(popup);

		if (!ui.BeginPopup(popup))
		{
			return;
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
	}
}

void EditorLayer::DrawHud(UI::Context& ui, bool docked)
{
	Application& app = Application::Get();
	char text[160];

	UI::BoxStyle hud;
	hud.Floating = true;
	hud.Anchor = { 1.0f, 0.0f };
	hud.Pivot = { 1.0f, 0.0f };
	hud.Offset = docked ? UI::Vec2{ -12.0f, 12.0f } : UI::Vec2{ -16.0f, 44.0f };   // docked: inside the viewport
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
		ui.Text("RMB look + WASD / QE fly  -  MMB pan  -  wheel zoom  -  F focus", 13.0f, UI::Color::Hex(0xD0D6E2));
		ui.Text("W move  -  E rotate  -  R scale  -  Ctrl snap", 13.0f, UI::Color::Hex(0xD0D6E2));
	}
	else if (m_Paused)
	{
		ui.Text("PAUSED", 14.0f, UI::Color::Hex(0xFFD166));
	}
	else if (m_Docked && !m_GameFocus)
	{
		ui.Text("PLAYING  -  input goes to the editor", 14.0f, UI::Color::Hex(0x7FB8FF));
		ui.Text("Click in the game view to play it", 13.0f, UI::Color::Hex(0xD0D6E2));
	}
	else if (!m_Settings.PlayHint.empty())
	{
		ui.Text(m_Settings.PlayHint, 13.0f, UI::Color::Hex(0xD0D6E2));
		if (m_Docked) ui.Text("Esc: back to the editor", 13.0f, UI::Color::Hex(0xD0D6E2));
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

	ui.BeginRow();
	if (ui.Button("New", { .Width = UI::Size::Grow() })) CreateEntity();
	if (ui.Button("Duplicate", { .Width = UI::Size::Grow() })) DuplicateSelected();
	if (ui.Button("Delete", { .Width = UI::Size::Grow() })) DeleteSelected();
	ui.EndRow();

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
}



// Component section header with a remove button. Returns false once removed.
template<typename T>
bool EditorLayer::ComponentHeader(UI::Context& ui, const char* title, bool removable)
{
	// Foldable section (the fold state is per component type, like in Unity).
	const bool collapsed = m_CollapsedComponents.count(title) != 0;
	ui.Separator();
	ui.BeginRow();
	const UI::Font* font = ui.GetFont();
	const bool triangles = font && font->HasGlyph(0x25B8) && font->HasGlyph(0x25BE);
	const char* arrow = triangles ? (collapsed ? "\xE2\x96\xB8" : "\xE2\x96\xBE") : (collapsed ? ">" : "v");
	if (ui.Button(std::string(arrow) + "  " + title + "###fold_" + title, { .Width = UI::Size::Grow(), .Height = 24.0f, .AlignLeft = true }))
	{
		if (collapsed) m_CollapsedComponents.erase(title);
		else m_CollapsedComponents.insert(title);
	}
	const bool remove = removable && ui.Button("Remove", { .Height = 22.0f });
	ui.EndRow();
	if (remove)
	{
		m_Selected.RemoveComponent<T>();
		return false;
	}
	return !collapsed;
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
		ui.LabelColored(std::to_string(m_SelectionSet.size()) + " entities selected  -  editing " + m_Selected.GetName()
			+ " (the gizmo, Delete, Duplicate and Copy act on all)", ui.GetTheme().Accent);
	}

	// Per-entity widget ids: switching selection never carries a text edit over.
	ui.PushID(static_cast<int32>(entt::to_integral(m_Selected.GetHandle())));

	ui.InputText("Name", m_Selected.GetComponent<TagComponent>().Name, { .MaxLength = 48 });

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
		ColorEdit(ui, "Colour", &renderer.Color.r);

		ui.SliderFloat("Metallic", renderer.Metallic, 0.0f, 1.0f);
		ui.SliderFloat("Roughness", renderer.Roughness, 0.0f, 1.0f);
		ColorEdit(ui, "Emissive", &renderer.Emissive.r);
		ui.DragFloat("Emissive strength", renderer.EmissiveStrength, 0.05f, 0.0f, 100.0f);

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
			const bool dropHover = ui.IsDropHovered(dropId, "asset") && AssetManager::IsImageFile(ui.GetDragPayload()->Data);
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
			if (ui.AcceptDrop(dropId, "asset", &dropped) && AssetManager::IsImageFile(dropped.Data))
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
}

void EditorLayer::DrawSettingsWindow(UI::Context& ui)
{
	RHIDevice& device = Application::Get().GetDevice();

	UI::WindowOptions options;
	options.Position = { 934.0f, 50.0f };   // right of the assets window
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

	if (m_Docked)
	{
		ui.Checkbox("Engine stats (ImGui)", m_ShowStats);
		ui.Checkbox("Shader reload log (ImGui)", m_ShowReloads);
	}
	else
	{
		ui.Checkbox("Render in viewport panel (ImGui)", m_RenderInViewport);
	}
	ui.Checkbox("Anti-aliasing (FXAA)", m_AntiAliasing);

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
	if (ui.Button("Reset window layout", { .Width = UI::Size::Grow() }))
	{
		ui.ResetLayout();   // drag the corner grip to resize, double-click it for the default size
	}

	if (m_Settings.DrawSettings)
	{
		ui.Separator();
		m_Settings.DrawSettings(*this, ui);
	}

	ui.EndWindow();
}


void EditorLayer::DrawMenuBar()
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

void EditorLayer::DrawStatsPanel()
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

void EditorLayer::DrawReloadPanel()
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

void EditorLayer::DrawViewportPanel()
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

