#include "Input.h"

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

void TNgine::Input::Update()
{
	std::memcpy(s_PreviousKeys, s_CurrentKeys, sizeof(s_CurrentKeys));
	std::memcpy(s_PreviousMouse, s_CurrentMouse, sizeof(s_CurrentMouse));
	s_PrevMouseX = s_MouseX;
	s_PrevMouseY = s_MouseY;
	s_Scroll = 0.0f;
}
