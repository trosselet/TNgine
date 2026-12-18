#include "InputActions.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include <Core/Utils/Utils.hpp>
#include <Platform/FileSystem/VirtualFileSystem.h>
#include <Platform/Input/Input.h>

namespace TNgine
{
	namespace
	{
		const char* kButtonNames[] = { "A", "B", "X", "Y", "LB", "RB", "Back", "Start", "Guide", "Left stick press", "Right stick press",
			"D-pad up", "D-pad right", "D-pad down", "D-pad left" };
		const char* kAxisNames[] = { "Left stick X", "Left stick Y", "Right stick X", "Right stick Y", "Left trigger", "Right trigger" };
		const char* kKindNames[] = { "key", "mouse", "padButton", "padAxis" };

		InputBinding KeyBinding(Key key, float scale = 1.0f) { return { InputBinding::Kind::Key, static_cast<int>(key), scale }; }
		InputBinding Button(GamepadButton b) { return { InputBinding::Kind::PadButton, static_cast<int>(b), 1.0f }; }
		InputBinding Stick(GamepadAxis a, float scale) { return { InputBinding::Kind::PadAxis, static_cast<int>(a), scale }; }
	}

	InputActions& InputActions::Get()
	{
		static InputActions actions = []
		{
			InputActions a;
			a.SetDefaults();
			return a;
		}();
		return actions;
	}

	void InputActions::SetDefaults()
	{
		m_Mappings = {
			{ "Horizontal", true, { KeyBinding(Key::D), KeyBinding(Key::A, -1.0f), KeyBinding(Key::Right), KeyBinding(Key::Left, -1.0f), Stick(GamepadAxis::LeftX, 1.0f) } },
			{ "Vertical", true, { KeyBinding(Key::W), KeyBinding(Key::S, -1.0f), KeyBinding(Key::Up), KeyBinding(Key::Down, -1.0f), Stick(GamepadAxis::LeftY, -1.0f) } },
			{ "LookX", true, { Stick(GamepadAxis::RightX, 1.0f) } },
			{ "LookY", true, { Stick(GamepadAxis::RightY, -1.0f) } },
			{ "Jump", false, { KeyBinding(Key::Space), Button(GamepadButton::A) } },
			{ "Fire", false, { { InputBinding::Kind::Mouse, static_cast<int>(MouseButton::Left), 1.0f }, Stick(GamepadAxis::RightTrigger, 1.0f) } },
			{ "Restart", false, { KeyBinding(Key::R), Button(GamepadButton::Start) } },
			{ "Pause", false, { KeyBinding(Key::P), Button(GamepadButton::Back) } },
		};
	}

	InputMapping* InputActions::Find(std::string_view name)
	{
		for (InputMapping& m : m_Mappings) if (m.Name == name) return &m;
		return nullptr;
	}

	float InputActions::Value(const InputBinding& b) const
	{
		const int pad = Input::FirstGamepad();
		switch (b.Type)
		{
		case InputBinding::Kind::Key: return Input::IsKeyPressed(static_cast<Key>(b.Code)) ? b.Scale : 0.0f;
		case InputBinding::Kind::Mouse: return Input::IsMouseButtonPressed(static_cast<MouseButton>(b.Code)) ? b.Scale : 0.0f;
		case InputBinding::Kind::PadButton: return pad >= 0 && Input::IsGamepadButtonPressed(static_cast<GamepadButton>(b.Code), pad) ? b.Scale : 0.0f;
		case InputBinding::Kind::PadAxis: return pad >= 0 ? Input::GetGamepadAxis(static_cast<GamepadAxis>(b.Code), pad) * b.Scale : 0.0f;
		}
		return 0.0f;
	}

	bool InputActions::Pressed(std::string_view action) const
	{
		for (const InputMapping& m : m_Mappings)
		{
			if (m.Name != action) continue;
			for (const InputBinding& b : m.Bindings) if (std::abs(Value(b)) > 0.5f) return true;
		}
		return false;
	}

	bool InputActions::Down(std::string_view action) const
	{
		const int pad = Input::FirstGamepad();
		for (const InputMapping& m : m_Mappings)
		{
			if (m.Name != action) continue;
			for (const InputBinding& b : m.Bindings)
			{
				switch (b.Type)
				{
				case InputBinding::Kind::Key: if (Input::IsKeyDown(static_cast<Key>(b.Code))) return true; break;
				case InputBinding::Kind::Mouse: if (Input::IsMouseButtonDown(static_cast<MouseButton>(b.Code))) return true; break;
				case InputBinding::Kind::PadButton: if (pad >= 0 && Input::IsGamepadButtonDown(static_cast<GamepadButton>(b.Code), pad)) return true; break;
				case InputBinding::Kind::PadAxis: break;   // an analog trigger has no edge here; Pressed() reads it
				}
			}
		}
		return false;
	}

	float InputActions::Axis(std::string_view axis) const
	{
		float sum = 0.0f;
		for (const InputMapping& m : m_Mappings)
		{
			if (m.Name != axis) continue;
			for (const InputBinding& b : m.Bindings) sum += Value(b);
		}
		return std::clamp(sum, -1.0f, 1.0f);
	}

	nlohmann::json InputActions::Save() const
	{
		nlohmann::json mappings = nlohmann::json::array();
		for (const InputMapping& m : m_Mappings)
		{
			nlohmann::json bindings = nlohmann::json::array();
			for (const InputBinding& b : m.Bindings)
			{
				nlohmann::json j = { { "type", kKindNames[static_cast<int>(b.Type)] }, { "code", b.Code } };
				if (b.Scale != 1.0f) j["scale"] = b.Scale;
				bindings.push_back(j);
			}
			mappings.push_back({ { "name", m.Name }, { "axis", m.IsAxis }, { "bindings", bindings } });
		}
		return { { "format", "TNgine.Input" }, { "version", 1 }, { "mappings", mappings } };
	}

	bool InputActions::Load(const nlohmann::json& data)
	{
		if (!data.is_object() || data.value("format", std::string()) != "TNgine.Input") return false;
		try
		{
			std::vector<InputMapping> mappings;
			for (const auto& m : data.at("mappings"))
			{
				InputMapping mapping;
				mapping.Name = m.value("name", std::string());
				mapping.IsAxis = m.value("axis", false);
				for (const auto& b : m.value("bindings", nlohmann::json::array()))
				{
					InputBinding binding;
					const std::string type = b.value("type", std::string("key"));
					for (int k = 0; k < 4; ++k) if (type == kKindNames[k]) binding.Type = static_cast<InputBinding::Kind>(k);
					binding.Code = b.value("code", 0);
					binding.Scale = b.value("scale", 1.0f);
					mapping.Bindings.push_back(binding);
				}
				if (!mapping.Name.empty()) mappings.push_back(std::move(mapping));
			}
			m_Mappings = std::move(mappings);
			return true;
		}
		catch (const std::exception&)
		{
			return false;
		}
	}

	void InputActions::LoadFile(const std::string& path)
	{
		std::vector<byte> bytes;
		if (FileSystem::VirtualFileSystem::Instance().ReadAll(FileSystem::Path(path), bytes))
		{
			try
			{
				if (Load(nlohmann::json::parse(bytes.begin(), bytes.end()))) return;
			}
			catch (const std::exception&) {}
			CLOG_WARN("[Input] {} is not a valid input file: the default controls are used", path);
		}
		SetDefaults();
	}

	bool InputActions::SaveFile(const std::string& path) const
	{
		const auto resolved = FileSystem::VirtualFileSystem::Instance().ResolveWritePath(FileSystem::Path(path));
		if (!resolved) return false;
		const std::string disk = resolved->String();
		std::ofstream out(std::filesystem::path(std::u8string(disk.begin(), disk.end())), std::ios::binary | std::ios::trunc);
		out << Save().dump(2) << '\n';
		return static_cast<bool>(out);
	}

	std::string InputActions::KeyName(Key key)
	{
		const int code = static_cast<int>(key);
		// The letter printed on the key (the W position types Z on an AZERTY keyboard).
		if (const char letter = Input::KeyLetter(key)) return std::string(1, static_cast<char>(letter - 'a' + 'A'));
		if (code >= static_cast<int>(Key::A) && code <= static_cast<int>(Key::A) + 25) return std::string(1, static_cast<char>('A' + (code - static_cast<int>(Key::A))));
		if (code >= static_cast<int>(Key::D0) && code <= static_cast<int>(Key::D0) + 9) return std::string(1, static_cast<char>('0' + (code - static_cast<int>(Key::D0))));
		if (code >= static_cast<int>(Key::F1) && code <= static_cast<int>(Key::F1) + 11) return "F" + std::to_string(code - static_cast<int>(Key::F1) + 1);
		switch (key)
		{
		case Key::Space: return "Space";
		case Key::Escape: return "Escape";
		case Key::Enter: return "Enter";
		case Key::Tab: return "Tab";
		case Key::Backspace: return "Backspace";
		case Key::Left: return "Left";
		case Key::Right: return "Right";
		case Key::Up: return "Up";
		case Key::Down: return "Down";
		case Key::LeftShift: return "Left Shift";
		case Key::LeftControl: return "Left Ctrl";
		default: return "Key " + std::to_string(code);
		}
	}

	std::string InputActions::BindingName(const InputBinding& b)
	{
		std::string name;
		switch (b.Type)
		{
		case InputBinding::Kind::Key: name = KeyName(static_cast<Key>(b.Code)); break;
		case InputBinding::Kind::Mouse: name = b.Code == 0 ? "Left mouse" : b.Code == 1 ? "Right mouse" : b.Code == 2 ? "Middle mouse" : "Mouse " + std::to_string(b.Code); break;
		case InputBinding::Kind::PadButton:
		{
			// Named like the pad in hand: Cross / Circle on PlayStation, B / A swapped on Nintendo.
			static const char* kSony[] = { "Cross", "Circle", "Square", "Triangle", "L1", "R1", "Share", "Options", "PS", "L3", "R3",
				"D-pad up", "D-pad right", "D-pad down", "D-pad left" };
			static const char* kNintendo[] = { "B", "A", "Y", "X", "L", "R", "-", "+", "Home", "Left stick press", "Right stick press",
				"D-pad up", "D-pad right", "D-pad down", "D-pad left" };
			const GamepadType type = Input::GetGamepadType(std::max(Input::FirstGamepad(), 0));
			const char* const* names = type == GamepadType::PlayStation ? kSony : type == GamepadType::Nintendo ? kNintendo : kButtonNames;
			name = "Pad " + std::string(b.Code >= 0 && b.Code < 15 ? names[b.Code] : "?");
			break;
		}
		case InputBinding::Kind::PadAxis: name = b.Code >= 0 && b.Code < 6 ? kAxisNames[b.Code] : "Axis ?"; break;
		}
		if (b.Scale < 0.0f) name += " (-)";
		return name;
	}
}
