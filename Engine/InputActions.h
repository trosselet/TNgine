#ifndef INPUT_ACTIONS_H__INCLUDED
#define INPUT_ACTIONS_H__INCLUDED

#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include <Platform/Input/KeyCode.h>

namespace TNgine
{
	// One input that triggers an action or moves an axis.
	struct InputBinding
	{
		enum class Kind : uint8_t { Key, Mouse, PadButton, PadAxis };
		Kind Type = Kind::Key;
		int Code = 0;          // Key, MouseButton, GamepadButton or GamepadAxis value
		float Scale = 1.0f;    // axes: what it adds (keys: +1 / -1; stick: its value times this)

		bool operator==(const InputBinding& o) const { return Type == o.Type && Code == o.Code && Scale == o.Scale; }
	};

	// A named action ("Jump": Space or the A button) or axis ("Horizontal": D +1, A -1, left stick X).
	struct InputMapping
	{
		std::string Name;
		bool IsAxis = false;
		std::vector<InputBinding> Bindings;
	};

	// The game's controls by name, like Unity's Input Manager: scripts ask Action("Jump") and
	// Axis("Horizontal"), the player plays with the keyboard, the mouse or a gamepad, and the
	// bindings live in a file (Assets://Input.json) edited in the editor's Input window.
	class InputActions
	{
	public:
		static InputActions& Get();
		static constexpr const char* kFile = "Assets://Input.json";

		bool Pressed(std::string_view action) const;   // held
		bool Down(std::string_view action) const;      // went down this frame
		float Axis(std::string_view axis) const;       // -1..1 (an action reads 0 / 1)

		InputMapping* Find(std::string_view name);
		std::vector<InputMapping>& GetMappings() { return m_Mappings; }

		// Horizontal, Vertical, LookX, LookY, Jump, Fire, Restart (keyboard, mouse, gamepad).
		void SetDefaults();
		nlohmann::json Save() const;
		bool Load(const nlohmann::json& data);
		// The defaults when the file is missing or broken.
		void LoadFile(const std::string& path = kFile);
		bool SaveFile(const std::string& path = kFile) const;

		static std::string BindingName(const InputBinding& binding);
		static std::string KeyName(Key key);

	private:
		float Value(const InputBinding& binding) const;
		std::vector<InputMapping> m_Mappings;
	};
}

#endif // !INPUT_ACTIONS_H__INCLUDED
