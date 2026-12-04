#include "EditorLayer.h"

#include <format>

#include <Engine/InputActions.h>
#include <Engine/TNgine.h>

using namespace TNgine;

// ------------------------------------------------------------------------------------------------
// Input window: the game's controls by name (Unity's Input Manager), saved to Assets://Input.json
// ------------------------------------------------------------------------------------------------

namespace
{
	const char* TypeLabel(GamepadType type)
	{
		switch (type)
		{
		case GamepadType::Xbox: return "Xbox";
		case GamepadType::PlayStation: return "PlayStation";
		case GamepadType::Nintendo: return "Nintendo";
		case GamepadType::Generic: return "gamepad";
		default: return "";
		}
	}
}

void EditorLayer::CaptureInputBinding()
{
	if (m_InputCapture < 0) return;
	auto& mappings = InputActions::Get().GetMappings();
	if (m_InputCapture >= static_cast<int>(mappings.size()))
	{
		m_InputCapture = -1;
		return;
	}
	m_InputCaptureTime += 1.0f / 60.0f;
	if (Input::IsKeyDown(Key::Escape))
	{
		m_InputCapture = -1;   // cancelled
		return;
	}
	InputMapping& mapping = mappings[static_cast<size_t>(m_InputCapture)];
	auto add = [&](InputBinding binding)
	{
		if (std::find(mapping.Bindings.begin(), mapping.Bindings.end(), binding) == mapping.Bindings.end()) mapping.Bindings.push_back(binding);
		m_InputCapture = -1;
		InputActions::Get().SaveFile();
		m_SceneStatus = mapping.Name + ": " + InputActions::BindingName(binding) + " added";
	};

	// A key (any but Escape).
	for (int code = static_cast<int>(Key::Space); code <= static_cast<int>(Key::Menu); ++code)
	{
		if (code != static_cast<int>(Key::Escape) && Input::IsKeyDown(static_cast<Key>(code)))
		{
			add({ InputBinding::Kind::Key, code, m_InputCaptureNegative ? -1.0f : 1.0f });
			return;
		}
	}
	// A mouse button (not the click that started the capture).
	if (m_InputCaptureTime > 0.25f)
	{
		for (int button = 0; button < 3; ++button)
		{
			if (Input::IsMouseButtonDown(static_cast<MouseButton>(button)) && !Application::Get().IsUIUsingMouse())
			{
				add({ InputBinding::Kind::Mouse, button, m_InputCaptureNegative ? -1.0f : 1.0f });
				return;
			}
		}
	}
	// A gamepad button, or a stick / trigger pushed far.
	const int pad = Input::FirstGamepad();
	if (pad < 0) return;
	for (int button = 0; button < static_cast<int>(GamepadButton::Count); ++button)
	{
		if (Input::IsGamepadButtonDown(static_cast<GamepadButton>(button), pad))
		{
			add({ InputBinding::Kind::PadButton, button, m_InputCaptureNegative ? -1.0f : 1.0f });
			return;
		}
	}
	for (int axis = 0; axis < static_cast<int>(GamepadAxis::Count); ++axis)
	{
		const float value = Input::GetGamepadAxis(static_cast<GamepadAxis>(axis), pad);
		if (std::abs(value) > 0.7f)
		{
			// The direction pushed is the positive one (pushing a stick up for "Vertical" gives -1 * Y).
			add({ InputBinding::Kind::PadAxis, axis, value > 0.0f ? 1.0f : -1.0f });
			return;
		}
	}
}

void EditorLayer::DrawInputWindow(UI::Context& ui)
{
	if (!m_ShowInput) return;
	CaptureInputBinding();

	UI::WindowOptions options;
	options.Position = { 520.0f, 80.0f };
	options.Width = 420.0f;
	options.MaxHeight = 620.0f;
	if (!ui.BeginWindow("Input", &m_ShowInput, options)) return;

	// The pads plugged in now.
	bool anyPad = false;
	for (int pad = 0; pad < Input::MaxGamepads; ++pad)
	{
		if (!Input::IsGamepadConnected(pad)) continue;
		anyPad = true;
		ui.LabelColored(std::format("Gamepad {}: {} ({})", pad + 1, Input::GetGamepadName(pad), TypeLabel(Input::GetGamepadType(pad))), UI::Color::Hex(0x5CD6A9));
	}
	if (!anyPad) ui.LabelDim("No gamepad (Xbox, PlayStation and most others are detected when plugged in)");
	ui.LabelDim("Scripts: Action(\"Jump\"), ActionDown(\"Jump\"), Axis(\"Horizontal\")");
	ui.Separator();

	InputActions& actions = InputActions::Get();
	auto& mappings = actions.GetMappings();
	bool changed = false;
	int removeMapping = -1;
	for (size_t i = 0; i < mappings.size(); ++i)
	{
		InputMapping& m = mappings[i];
		ui.PushID(static_cast<int32>(i));
		ui.BeginRow();
		changed |= ui.InputText("###name", m.Name, { .Placeholder = "Name", .MaxLength = 32 });
		if (ui.Button(m.IsAxis ? "Axis###kind" : "Action###kind", { .Width = UI::Size::Fixed(64.0f), .Height = 24.0f }))
		{
			m.IsAxis = !m.IsAxis;
			changed = true;
		}
		ui.SetTooltip("Action: pressed or not (Action / ActionDown). Axis: -1..1 (Axis), keys add +1 or -1");
		// The live value: try the controls while the window is open.
		const float value = m.IsAxis ? actions.Axis(m.Name) : (actions.Pressed(m.Name) ? 1.0f : 0.0f);
		ui.Text(std::format("{:+.2f}", value), 13.0f, std::abs(value) > 0.01f ? UI::Color::Hex(0x5CD6A9) : UI::Color::Hex(0x6B7385));
		if (ui.Button("###remove_mapping", { .Width = UI::Size::Fixed(24.0f), .Height = 24.0f, .Icon = UI::Icon::Close })) removeMapping = static_cast<int>(i);
		ui.SetTooltip("Remove this control");
		ui.EndRow();

		int removeBinding = -1;
		for (size_t b = 0; b < m.Bindings.size(); ++b)
		{
			InputBinding& binding = m.Bindings[b];
			ui.PushID(static_cast<int32>(b));
			ui.BeginRow();
			ui.Spacer(UI::Size::Fixed(16.0f), UI::Size::Fixed(1.0f));
			ui.Label(InputActions::BindingName(binding));
			ui.Spacer(UI::Size::Grow(), UI::Size::Fixed(1.0f));
			if (m.IsAxis && ui.Button("###sign", { .Width = UI::Size::Fixed(24.0f), .Height = 22.0f, .Icon = binding.Scale < 0.0f ? UI::Icon::Minus : UI::Icon::Plus }))
			{
				binding.Scale = -binding.Scale;
				changed = true;
			}
			if (m.IsAxis) ui.SetTooltip("Which way it moves the axis");
			if (ui.Button("###remove_binding", { .Width = UI::Size::Fixed(24.0f), .Height = 22.0f, .Icon = UI::Icon::Close })) removeBinding = static_cast<int>(b);
			ui.EndRow();
			ui.PopID();
		}
		if (removeBinding >= 0)
		{
			m.Bindings.erase(m.Bindings.begin() + removeBinding);
			changed = true;
		}

		ui.BeginRow();
		ui.Spacer(UI::Size::Fixed(16.0f), UI::Size::Fixed(1.0f));
		const bool capturing = m_InputCapture == static_cast<int>(i);
		if (ui.Button(capturing ? "Press a key, mouse or pad button...###add" : (m.IsAxis ? "Add (positive)###add" : "Add###add"), { .Width = UI::Size::Grow(), .Primary = capturing, .Height = 22.0f, .Icon = capturing ? UI::Icon::None : UI::Icon::Plus }))
		{
			m_InputCapture = capturing ? -1 : static_cast<int>(i);
			m_InputCaptureNegative = false;
			m_InputCaptureTime = 0.0f;
		}
		ui.SetTooltip("Then press the key, mouse button or gamepad button (or push a stick); Escape cancels");
		if (m.IsAxis && ui.Button("Negative###addneg", { .Width = UI::Size::Fixed(96.0f), .Height = 22.0f, .Icon = UI::Icon::Minus }))
		{
			m_InputCapture = static_cast<int>(i);
			m_InputCaptureNegative = true;
			m_InputCaptureTime = 0.0f;
		}
		ui.EndRow();
		ui.PopID();
		ui.Separator();
	}
	if (removeMapping >= 0)
	{
		mappings.erase(mappings.begin() + removeMapping);
		m_InputCapture = -1;
		changed = true;
	}

	ui.BeginRow();
	if (ui.Button("Add action###input_add_action", { .Width = UI::Size::Grow(), .Height = 24.0f }))
	{
		mappings.push_back({ "Action " + std::to_string(mappings.size() + 1), false, {} });
		changed = true;
	}
	if (ui.Button("Add axis###input_add_axis", { .Width = UI::Size::Grow(), .Height = 24.0f }))
	{
		mappings.push_back({ "Axis " + std::to_string(mappings.size() + 1), true, {} });
		changed = true;
	}
	if (ui.Button("Defaults###input_defaults", { .Width = UI::Size::Grow(), .Height = 24.0f }))
	{
		actions.SetDefaults();
		m_InputCapture = -1;
		changed = true;
	}
	ui.SetTooltip("Back to Horizontal, Vertical, LookX, LookY, Jump, Fire, Restart");
	ui.EndRow();
	ui.EndWindow();

	if (changed)
	{
		if (actions.SaveFile()) m_SceneStatus = "Controls saved to " + std::string(InputActions::kFile);
		else m_SceneStatus = "Cannot save " + std::string(InputActions::kFile);
	}
}
