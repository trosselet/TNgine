#include "Input.h"
#include <string>
#include <cstdio>
#include <cctype>

#include <cstring>

namespace TNgine
{
	bool Input::s_CurrentKeys[Input::MaxKeys] = {};
	bool Input::s_PreviousKeys[Input::MaxKeys] = {};

	bool Input::s_CurrentMouse[Input::MaxMouseButtons] = {};
	bool Input::s_PreviousMouse[Input::MaxMouseButtons] = {};

	float32 Input::s_MouseX = 0.0f;
	float32 Input::s_MouseY = 0.0f;
	float32 Input::s_PrevMouseX = 0.0f;
	float32 Input::s_PrevMouseY = 0.0f;
	float32 Input::s_Scroll = 0.0f;

	static inline bool ValidKey(Key key)
	{
		const int32 k = static_cast<int32>(key);
		return k >= 0 && k < Input::MaxKeys;
	}

	static inline bool ValidButton(MouseButton button)
	{
		const int32 b = static_cast<int32>(button);
		return b >= 0 && b < Input::MaxMouseButtons;
	}
}

bool TNgine::Input::IsKeyPressed(Key key)
{
	return ValidKey(key) && s_CurrentKeys[static_cast<int32>(key)];
}

bool TNgine::Input::IsKeyDown(Key key)
{
	return ValidKey(key) && s_CurrentKeys[static_cast<int32>(key)] && !s_PreviousKeys[static_cast<int32>(key)];
}

bool TNgine::Input::IsKeyReleased(Key key)
{
	return ValidKey(key) && !s_CurrentKeys[static_cast<int32>(key)] && s_PreviousKeys[static_cast<int32>(key)];
}

bool TNgine::Input::IsMouseButtonPressed(MouseButton button)
{
	return ValidButton(button) && s_CurrentMouse[static_cast<int32>(button)];
}

bool TNgine::Input::IsMouseButtonDown(MouseButton button)
{
	return ValidButton(button) && s_CurrentMouse[static_cast<int32>(button)] && !s_PreviousMouse[static_cast<int32>(button)];
}

bool TNgine::Input::IsMouseButtonReleased(MouseButton button)
{
	return ValidButton(button) && !s_CurrentMouse[static_cast<int32>(button)] && s_PreviousMouse[static_cast<int32>(button)];
}

float32 TNgine::Input::GetMouseX() { return s_MouseX; }
float32 TNgine::Input::GetMouseY() { return s_MouseY; }
float32 TNgine::Input::GetMouseDeltaX() { return s_MouseX - s_PrevMouseX; }
float32 TNgine::Input::GetMouseDeltaY() { return s_MouseY - s_PrevMouseY; }
float32 TNgine::Input::GetScrollDelta() { return s_Scroll; }

void TNgine::Input::SetKey(Key key, bool pressed)
{
	// GLFW reports GLFW_KEY_UNKNOWN (-1) for some keys: never index with it.
	if (ValidKey(key))
	{
		s_CurrentKeys[static_cast<int32>(key)] = pressed;
	}
}

void TNgine::Input::SetMouseButton(MouseButton button, bool pressed)
{
	if (ValidButton(button))
	{
		s_CurrentMouse[static_cast<int32>(button)] = pressed;
	}
}

void TNgine::Input::SetMousePosition(float32 x, float32 y)
{
	s_MouseX = x;
	s_MouseY = y;
}

void TNgine::Input::AddScroll(float32 delta)
{
	s_Scroll += delta;
}

std::function<char(TNgine::Key)> TNgine::Input::s_LayoutQuery;
TNgine::Key TNgine::Input::s_LetterKeys[26] = {};
uint32 TNgine::Input::s_LayoutFrames = 0;

void TNgine::Input::SetLayoutQuery(std::function<char(Key)> query)
{
	s_LayoutQuery = std::move(query);
	RefreshLayout();
}

void TNgine::Input::RefreshLayout()
{
	// Default: the US layout (key A types 'a').
	for (int i = 0; i < 26; ++i)
	{
		s_LetterKeys[i] = static_cast<Key>(static_cast<int>(Key::A) + i);
	}
	if (!s_LayoutQuery)
	{
		return;
	}
	for (int i = 0; i < 26; ++i)
	{
		const Key key = static_cast<Key>(static_cast<int>(Key::A) + i);
		const char typed = s_LayoutQuery(key);
		if (typed >= 'a' && typed <= 'z')
		{
			s_LetterKeys[typed - 'a'] = key;
		}
	}
}

char TNgine::Input::KeyLetter(Key key)
{
	for (int i = 0; i < 26; ++i)
	{
		if (LetterKey(static_cast<char>('a' + i)) == key) return static_cast<char>('a' + i);
	}
	return 0;
}

TNgine::Key TNgine::Input::LetterKey(char letter)
{
	if (letter >= 'A' && letter <= 'Z') letter = static_cast<char>(letter - 'A' + 'a');
	if (letter < 'a' || letter > 'z') return Key::Unknown;
	return s_LetterKeys[letter - 'a'] == static_cast<Key>(0) ? static_cast<Key>(static_cast<int>(Key::A) + (letter - 'a')) : s_LetterKeys[letter - 'a'];
}

TNgine::Input::GamepadState TNgine::Input::s_Pads[TNgine::Input::MaxGamepads];
TNgine::Input::GamepadState TNgine::Input::s_PreviousPads[TNgine::Input::MaxGamepads];

bool TNgine::Input::IsGamepadConnected(int32 pad)
{
	return pad >= 0 && pad < MaxGamepads && s_Pads[pad].Connected;
}

bool TNgine::Input::IsGamepadButtonPressed(GamepadButton button, int32 pad)
{
	return IsGamepadConnected(pad) && s_Pads[pad].Buttons[static_cast<int>(button)];
}

bool TNgine::Input::IsGamepadButtonDown(GamepadButton button, int32 pad)
{
	return IsGamepadConnected(pad) && s_Pads[pad].Buttons[static_cast<int>(button)] && !s_PreviousPads[pad].Buttons[static_cast<int>(button)];
}

float32 TNgine::Input::GetGamepadAxis(GamepadAxis axis, int32 pad)
{
	if (!IsGamepadConnected(pad)) return 0.0f;
	const float32 value = s_Pads[pad].Axes[static_cast<int>(axis)];
	if (axis == GamepadAxis::LeftTrigger || axis == GamepadAxis::RightTrigger) return value;
	// Dead zone: a resting stick reads 0, then the rest of the range is stretched back to 1.
	constexpr float32 dead = 0.15f;
	const float32 magnitude = value < 0.0f ? -value : value;
	if (magnitude < dead) return 0.0f;
	const float32 scaled = (magnitude - dead) / (1.0f - dead);
	return value < 0.0f ? -scaled : scaled;
}

int32 TNgine::Input::FirstGamepad()
{
	for (int32 pad = 0; pad < MaxGamepads; ++pad) if (s_Pads[pad].Connected) return pad;
	return -1;
}

TNgine::GamepadType TNgine::Input::GetGamepadType(int32 pad)
{
	return IsGamepadConnected(pad) ? s_Pads[pad].Type : GamepadType::None;
}

const char* TNgine::Input::GetGamepadName(int32 pad)
{
	return IsGamepadConnected(pad) ? s_Pads[pad].Name : "";
}

TNgine::GamepadType TNgine::Input::DetectGamepadType(const char* name, const char* guid)
{
	// The vendor id is in the GUID (characters 8-11, little endian): the most reliable sign.
	if (guid && std::strlen(guid) >= 12)
	{
		const std::string vendor(guid + 8, 4);
		if (vendor == "4c05") return GamepadType::PlayStation;   // Sony 054c
		if (vendor == "5e04") return GamepadType::Xbox;          // Microsoft 045e
		if (vendor == "7e05") return GamepadType::Nintendo;      // Nintendo 057e
	}
	std::string lower = name ? name : "";
	for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	auto has = [&](const char* word) { return lower.find(word) != std::string::npos; };
	if (has("xbox") || has("xinput") || has("x-box")) return GamepadType::Xbox;
	if (has("ps3") || has("ps4") || has("ps5") || has("dualshock") || has("dualsense") || has("playstation") || has("sony")) return GamepadType::PlayStation;
	if (has("nintendo") || has("switch") || has("joy-con") || has("pro controller")) return GamepadType::Nintendo;
	return GamepadType::Generic;
}

void TNgine::Input::SetGamepad(int32 pad, bool connected, const bool* buttons, const float32* axes, GamepadType type, const char* name)
{
	if (pad < 0 || pad >= MaxGamepads) return;
	GamepadState& state = s_Pads[pad];
	state.Connected = connected;
	state.Type = connected ? type : GamepadType::None;
	std::snprintf(state.Name, sizeof(state.Name), "%s", connected && name ? name : "");
	for (int i = 0; i < static_cast<int>(GamepadButton::Count); ++i) state.Buttons[i] = connected && buttons && buttons[i];
	for (int i = 0; i < static_cast<int>(GamepadAxis::Count); ++i) state.Axes[i] = connected && axes ? axes[i] : 0.0f;
	// Triggers: GLFW gives -1 (released) .. 1 (pressed).
	if (connected && axes)
	{
		state.Axes[static_cast<int>(GamepadAxis::LeftTrigger)] = (axes[static_cast<int>(GamepadAxis::LeftTrigger)] + 1.0f) * 0.5f;
		state.Axes[static_cast<int>(GamepadAxis::RightTrigger)] = (axes[static_cast<int>(GamepadAxis::RightTrigger)] + 1.0f) * 0.5f;
	}
}

void TNgine::Input::Update()
{
	std::memcpy(s_PreviousPads, s_Pads, sizeof(s_Pads));
	// The layout can change while running (Win+Space): look again now and then.
	if (s_LayoutQuery && ++s_LayoutFrames % 120 == 0)
	{
		RefreshLayout();
	}

	std::memcpy(s_PreviousKeys, s_CurrentKeys, sizeof(s_CurrentKeys));
	std::memcpy(s_PreviousMouse, s_CurrentMouse, sizeof(s_CurrentMouse));
	s_PrevMouseX = s_MouseX;
	s_PrevMouseY = s_MouseY;
	s_Scroll = 0.0f;
}
