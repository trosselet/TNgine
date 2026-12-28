#include "GamePlatform.h"

#include <algorithm>

#include <GLFW/glfw3.h>

#include <Platform/Input/Input.h>
#include <Platform/OS/PlatformUtils.h>

using namespace TNgine;

namespace Strates
{
	namespace
	{
		MouseButton ButtonOf(int button) { return button == 0 ? MouseButton::Left : button == 1 ? MouseButton::Right : MouseButton::Middle; }
	}

	void GamePlatform::CaptureCursor(bool captured)
	{
		if (captured != m_Captured) m_IgnoreMoves = 2;
		m_Captured = captured;
		GLFWwindow* window = static_cast<GLFWwindow*>(m_App.GetWindow().GetNativeWindow());
		glfwSetInputMode(window, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
		if (captured && glfwRawMouseMotionSupported()) glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
	}

	void GamePlatform::Update()
	{
		if (m_IgnoreMoves > 0) --m_IgnoreMoves;
		GLFWwindow* window = static_cast<GLFWwindow*>(m_App.GetWindow().GetNativeWindow());
		if (m_Captured && glfwGetInputMode(window, GLFW_CURSOR) != GLFW_CURSOR_DISABLED) CaptureCursor(true);
	}

	glm::vec2 GamePlatform::MouseMove() const
	{
		return m_IgnoreMoves > 0 ? glm::vec2(0.0f) : glm::vec2(Input::GetMouseDeltaX(), Input::GetMouseDeltaY());
	}
	bool GamePlatform::ButtonHeld(int button) const { return Input::IsMouseButtonPressed(ButtonOf(button)); }
	bool GamePlatform::ButtonPressed(int button) const { return Input::IsMouseButtonDown(ButtonOf(button)); }
	float GamePlatform::Wheel() const { return Input::GetScrollDelta(); }

	glm::vec2 GamePlatform::ViewSize() const
	{
		const IWindow& window = m_App.GetWindow();
		const float scale = std::max(0.5f, window.GetContentScale());
		return glm::vec2(float(window.GetWidth()), float(window.GetHeight())) / scale;
	}

	std::string GamePlatform::SaveFolder() const { return (Platform::GetExecutableDirectory() / m_Worlds).String(); }
	std::string GamePlatform::SettingsFile() const { return (Platform::GetExecutableDirectory() / "options.txt").String(); }

	void GamePlatform::Apply(const Settings& settings)
	{
		IWindow& window = m_App.GetWindow();
		m_App.GetAudio().GetMixer().SetMasterVolume(settings.Volume);
		// Only what changed: the engine's own keys and options may have set them otherwise.
		if (settings.FullScreen != m_Applied.FullScreen && settings.FullScreen != (window.GetVideoMode() != WindowMode::Windowed))
			window.SetVideoMode(settings.FullScreen ? WindowMode::Borderless : WindowMode::Windowed);
		if (settings.WaitsForScreen != m_Applied.WaitsForScreen) m_App.GetDevice().SetVSync(settings.WaitsForScreen);
		m_Applied = settings;
	}
}
