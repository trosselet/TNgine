#include "GLFWWindow.h"

#include "../../Input/Input.h"
#include "../../FileSystem/VirtualFileSystem.h"

#if defined(TNGINE_HAS_VULKAN_HEADERS)
	#define GLFW_INCLUDE_VULKAN
#else
	#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>

#if defined(TNGINE_OS_WINDOWS)
	#define GLFW_EXPOSE_NATIVE_WIN32
	#include <GLFW/glfw3native.h>
#endif

#include <algorithm>

namespace TNgine
{
	// GLFW is a process-wide library: initialise on first window, terminate with the last.
	static uint32 s_GLFWWindowCount = 0;

	static GLFWWindow* GetThis(GLFWwindow* window)
	{
		return static_cast<GLFWWindow*>(glfwGetWindowUserPointer(window));
	}
}

void TNgine::GLFWWindow::ErrorCallback(int error, const char* description)
{
	CLOG_ERROR("GLFW Error ({0}): {1}", error, description);
}

void TNgine::GLFWWindow::KeyCallback(GLFWwindow* window, int key, int /*scancode*/, int action, int mods)
{
	GLFWWindow* pThis = GetThis(window);

	uint8 modifiers = KeyMod_None;
	if (mods & GLFW_MOD_SHIFT)   modifiers |= KeyMod_Shift;
	if (mods & GLFW_MOD_CONTROL) modifiers |= KeyMod_Control;
	if (mods & GLFW_MOD_ALT)     modifiers |= KeyMod_Alt;
	if (mods & GLFW_MOD_SUPER)   modifiers |= KeyMod_Super;

	switch (action)
	{
	case GLFW_PRESS:
		Input::SetKey(static_cast<Key>(key), true);
		pThis->m_EventBus.KeyPressed.Push(KeyPressedEvent(key, false, modifiers));
		break;
	case GLFW_REPEAT:
		Input::SetKey(static_cast<Key>(key), true);
		pThis->m_EventBus.KeyPressed.Push(KeyPressedEvent(key, true, modifiers));
		break;
	case GLFW_RELEASE:
		Input::SetKey(static_cast<Key>(key), false);
		pThis->m_EventBus.KeyReleased.Push(KeyReleasedEvent(key));
		break;
	default:
		break;
	}
}

void TNgine::GLFWWindow::CharCallback(GLFWwindow* window, unsigned int codepoint)
{
	GetThis(window)->m_EventBus.KeyTyped.Push(KeyTypedEvent(codepoint));
}

void TNgine::GLFWWindow::MouseButtonCallback(GLFWwindow* window, int button, int action, int /*mods*/)
{
	GLFWWindow* pThis = GetThis(window);

	if (action == GLFW_PRESS)
	{
		Input::SetMouseButton(static_cast<MouseButton>(button), true);
		pThis->m_EventBus.MouseButtonPressed.Push(MouseButtonPressedEvent(button));
	}
	else if (action == GLFW_RELEASE)
	{
		Input::SetMouseButton(static_cast<MouseButton>(button), false);
		pThis->m_EventBus.MouseButtonReleased.Push(MouseButtonReleasedEvent(button));
	}
}

void TNgine::GLFWWindow::CursorPosCallback(GLFWwindow* window, double x, double y)
{
	Input::SetMousePosition(static_cast<float32>(x), static_cast<float32>(y));
	GetThis(window)->m_EventBus.MouseMoved.Push(MouseMovedEvent(static_cast<float32>(x), static_cast<float32>(y)));
}

void TNgine::GLFWWindow::ScrollCallback(GLFWwindow* window, double x, double y)
{
	Input::AddScroll(static_cast<float32>(y));
	GetThis(window)->m_EventBus.MouseScrolled.Push(MouseScrolledEvent(static_cast<float32>(x), static_cast<float32>(y)));
}

void TNgine::GLFWWindow::WindowCloseCallback(GLFWwindow* window)
{
	GetThis(window)->m_EventBus.WindowClose.Push(WindowCloseEvent());
}

void TNgine::GLFWWindow::WindowSizeCallback(GLFWwindow* window, int width, int height)
{
	GLFWWindow* pThis = GetThis(window);
	pThis->m_Width = static_cast<uint32>(std::max(0, width));
	pThis->m_Height = static_cast<uint32>(std::max(0, height));
	pThis->m_EventBus.WindowResize.Push(WindowResizeEvent(pThis->m_Width, pThis->m_Height));
}

void TNgine::GLFWWindow::FramebufferSizeCallback(GLFWwindow* window, int width, int height)
{
	GetThis(window)->m_EventBus.FramebufferResize.Push(
		FramebufferResizeEvent(static_cast<uint32>(std::max(0, width)), static_cast<uint32>(std::max(0, height))));
}

void TNgine::GLFWWindow::WindowFocusCallback(GLFWwindow* window, int focused)
{
	GetThis(window)->m_EventBus.WindowFocus.Push(WindowFocusEvent(focused == GLFW_TRUE));
}

TNgine::GLFWWindow::GLFWWindow(EventBus& eventBus) : m_EventBus(eventBus)
{
}

TNgine::GLFWWindow::~GLFWWindow()
{
	Destroy();
}

bool TNgine::GLFWWindow::Create(const WindowCreateInfo& info)
{
	if (s_GLFWWindowCount == 0)
	{
		glfwSetErrorCallback(ErrorCallback);

#if defined(TNGINE_OS_MAC)
		// Keep the working directory: by default GLFW chdirs into the bundle's Resources.
		glfwInitHint(GLFW_COCOA_CHDIR_RESOURCES, GLFW_FALSE);
#endif
		if (!glfwInit())
		{
			CLOG_ERROR("Failed to initialize GLFW");
			return false;
		}

		// Gamepads: GLFW's built-in mappings know Xbox pads (XInput), DualShock 4 and DualSense;
		// a few more are added here, and a community database (SDL's gamecontrollerdb.txt) placed
		// in Assets/ adds hundreds of others.
		static const char* kExtraMappings =
			"030000004c050000f20d000000000000,DualSense Edge,a:b1,b:b2,back:b8,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,dpup:h0.1,guide:b12,leftshoulder:b4,leftstick:b10,lefttrigger:a3,leftx:a0,lefty:a1,rightshoulder:b5,rightstick:b11,righttrigger:a4,rightx:a2,righty:a5,start:b9,x:b0,y:b3,platform:Windows,\n"
			"050000004c050000f20d000000010000,DualSense Edge,a:b1,b:b2,back:b8,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,dpup:h0.1,guide:b12,leftshoulder:b4,leftstick:b10,lefttrigger:a3,leftx:a0,lefty:a1,rightshoulder:b5,rightstick:b11,righttrigger:a4,rightx:a2,righty:a5,start:b9,x:b0,y:b3,platform:Windows,\n";
		glfwUpdateGamepadMappings(kExtraMappings);
		std::vector<byte> database;
		if (FileSystem::VirtualFileSystem::Instance().ReadAll(FileSystem::Path("Assets://gamecontrollerdb.txt"), database) && !database.empty())
		{
			database.push_back(0);
			if (glfwUpdateGamepadMappings(reinterpret_cast<const char*>(database.data()))) CLOG_INFO("[Input] gamecontrollerdb.txt loaded");
		}
	}

	glfwDefaultWindowHints();

	m_ClientAPI = info.ClientAPI;

	if (info.ClientAPI == WindowClientAPI::OpenGL)
	{
		glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, info.GLMajor);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, info.GLMinor);
		glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#if defined(TNGINE_OS_MAC)
		glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
#if defined(TNGINE_DEBUG)
		glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif
	}
	else
	{
		glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
	}

	glfwWindowHint(GLFW_RESIZABLE, info.Resizable ? GLFW_TRUE : GLFW_FALSE);
	glfwWindowHint(GLFW_MAXIMIZED, info.Maximized ? GLFW_TRUE : GLFW_FALSE);
#if defined(TNGINE_OS_MAC)
	glfwWindowHint(GLFW_SCALE_FRAMEBUFFER, GLFW_TRUE);
#endif

	mp_Window = glfwCreateWindow(static_cast<int>(info.Width), static_cast<int>(info.Height), info.Title.c_str(), nullptr, nullptr);

	if (!mp_Window)
	{
		CLOG_ERROR("Failed to create GLFW window");
		if (s_GLFWWindowCount == 0)
		{
			glfwTerminate();
		}
		return false;
	}

	++s_GLFWWindowCount;

	glfwSetWindowUserPointer(mp_Window, this);

	glfwSetKeyCallback(mp_Window, KeyCallback);
	// Shortcuts follow the letters printed on the keys (AZERTY, QWERTZ...).
	Input::SetLayoutQuery([](Key key) -> char
	{
		const char* name = glfwGetKeyName(static_cast<int>(key), 0);
		if (!name || !name[0] || name[1]) return 0;
		const char c = name[0];
		return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
	});
	glfwSetCharCallback(mp_Window, CharCallback);
	glfwSetMouseButtonCallback(mp_Window, MouseButtonCallback);
	glfwSetCursorPosCallback(mp_Window, CursorPosCallback);
	glfwSetScrollCallback(mp_Window, ScrollCallback);
	glfwSetWindowCloseCallback(mp_Window, WindowCloseCallback);
	glfwSetWindowSizeCallback(mp_Window, WindowSizeCallback);
	glfwSetFramebufferSizeCallback(mp_Window, FramebufferSizeCallback);
	glfwSetWindowFocusCallback(mp_Window, WindowFocusCallback);

	int w = 0, h = 0;
	glfwGetWindowSize(mp_Window, &w, &h);
	m_Width = static_cast<uint32>(w);
	m_Height = static_cast<uint32>(h);

	if (info.ClientAPI == WindowClientAPI::OpenGL)
	{
		glfwMakeContextCurrent(mp_Window);
	}

	if (info.Mode != WindowMode::Windowed)
	{
		SetVideoMode(info.Mode);
	}

	return true;
}

bool TNgine::GLFWWindow::Destroy()
{
	if (!mp_Window)
		return false;

	for (void*& cursor : m_Cursors)
	{
		if (cursor)
		{
			glfwDestroyCursor(static_cast<GLFWcursor*>(cursor));
			cursor = nullptr;
		}
	}

	glfwDestroyWindow(mp_Window);
	mp_Window = nullptr;

	if (--s_GLFWWindowCount == 0)
	{
		glfwTerminate();
	}

	return true;
}

void TNgine::GLFWWindow::PollEvents()
{
	glfwPollEvents();

	// Gamepads are polled (GLFW has no events for their state).
	static bool s_Connected[Input::MaxGamepads] = {};
	for (int pad = 0; pad < Input::MaxGamepads; ++pad)
	{
		GLFWgamepadstate state;
		const int joystick = GLFW_JOYSTICK_1 + pad;
		const bool present = glfwJoystickPresent(joystick) == GLFW_TRUE;
		const bool connected = present && glfwJoystickIsGamepad(joystick) && glfwGetGamepadState(joystick, &state);
		const char* name = connected ? glfwGetGamepadName(joystick) : nullptr;
		const GamepadType type = connected ? Input::DetectGamepadType(name, glfwGetJoystickGUID(joystick)) : GamepadType::None;
		if (connected != s_Connected[pad])
		{
			static const char* kTypes[] = { "", "Xbox", "PlayStation", "Nintendo", "generic" };
			if (connected) CLOG_INFO("[Input] gamepad {} connected: {} ({})", pad + 1, name ? name : "?", kTypes[static_cast<int>(type)]);
			else CLOG_INFO("[Input] gamepad {} disconnected", pad + 1);
			s_Connected[pad] = connected;
		}
		if (present && !connected && !glfwJoystickIsGamepad(joystick))
		{
			// A controller without a mapping: say it once so the player knows why it does nothing.
			static bool s_Warned[Input::MaxGamepads] = {};
			if (!s_Warned[pad])
			{
				CLOG_WARN("[Input] controller '{}' is not a known gamepad (add SDL's gamecontrollerdb.txt to Assets/)", glfwGetJoystickName(joystick) ? glfwGetJoystickName(joystick) : "?");
				s_Warned[pad] = true;
			}
		}
		bool buttons[static_cast<int>(GamepadButton::Count)] = {};
		float32 axes[static_cast<int>(GamepadAxis::Count)] = {};
		if (connected)
		{
			for (int i = 0; i < static_cast<int>(GamepadButton::Count); ++i) buttons[i] = state.buttons[i] == GLFW_PRESS;
			for (int i = 0; i < static_cast<int>(GamepadAxis::Count); ++i) axes[i] = state.axes[i];
		}
		Input::SetGamepad(pad, connected, buttons, axes, type, name ? name : "");
	}
}

void TNgine::GLFWWindow::WaitEvents()
{
	// Timeout so background systems (hot reload, ...) still tick while minimized.
	glfwWaitEventsTimeout(0.1);
}

bool TNgine::GLFWWindow::Resize(uint32 width, uint32 height)
{
	if (!mp_Window)
		return false;

	glfwSetWindowSize(mp_Window, static_cast<int>(width), static_cast<int>(height));
	return true;
}

bool TNgine::GLFWWindow::SetTitle(const char* title)
{
	if (!mp_Window)
		return false;

	glfwSetWindowTitle(mp_Window, title);
	return true;
}

bool TNgine::GLFWWindow::SetVideoMode(WindowMode mode)
{
	if (!mp_Window)
		return false;

	// Requesting the current mode toggles back to windowed (F10/F11 behaviour).
	if (mode == m_WindowMode)
		mode = WindowMode::Windowed;

	if (mode == m_WindowMode)
		return true;

	GLFWmonitor* monitor = glfwGetPrimaryMonitor();
	if (!monitor)
		return false;

	const GLFWvidmode* videoMode = glfwGetVideoMode(monitor);
	if (!videoMode)
		return false;

	if (m_WindowMode == WindowMode::Windowed)
	{
		glfwGetWindowPos(mp_Window, &m_WindowPosX, &m_WindowPosY);
		glfwGetWindowSize(mp_Window, &m_WindowedWidth, &m_WindowedHeight);
	}

	switch (mode)
	{
	case WindowMode::Windowed:
		glfwSetWindowAttrib(mp_Window, GLFW_DECORATED, GLFW_TRUE);
		glfwSetWindowMonitor(mp_Window, nullptr, m_WindowPosX, m_WindowPosY, m_WindowedWidth, m_WindowedHeight, 0);
		break;

	case WindowMode::Borderless:
	{
		int monitorX = 0, monitorY = 0;
		glfwGetMonitorPos(monitor, &monitorX, &monitorY);
		glfwSetWindowAttrib(mp_Window, GLFW_DECORATED, GLFW_FALSE);
		glfwSetWindowMonitor(mp_Window, nullptr, monitorX, monitorY, videoMode->width, videoMode->height, 0);
		break;
	}

	case WindowMode::Fullscreen:
		glfwSetWindowAttrib(mp_Window, GLFW_DECORATED, GLFW_TRUE);
		glfwSetWindowMonitor(mp_Window, monitor, 0, 0, videoMode->width, videoMode->height, videoMode->refreshRate);
		break;
	}

	m_WindowMode = mode;
	return true;
}

bool TNgine::GLFWWindow::Maximize()
{
	if (!mp_Window)
		return false;

	glfwMaximizeWindow(mp_Window);
	return true;
}

bool TNgine::GLFWWindow::Minimize()
{
	if (!mp_Window)
		return false;

	glfwIconifyWindow(mp_Window);
	return true;
}

bool TNgine::GLFWWindow::ShouldClose() const
{
	return !mp_Window || glfwWindowShouldClose(mp_Window) == GLFW_TRUE;
}

void TNgine::GLFWWindow::RequestClose()
{
	if (mp_Window)
		glfwSetWindowShouldClose(mp_Window, GLFW_TRUE);
}

void TNgine::GLFWWindow::GetFramebufferSize(uint32& width, uint32& height) const
{
	int w = 0, h = 0;
	if (mp_Window)
		glfwGetFramebufferSize(mp_Window, &w, &h);
	width = static_cast<uint32>(std::max(0, w));
	height = static_cast<uint32>(std::max(0, h));
}

bool TNgine::GLFWWindow::IsMinimized() const
{
	if (!mp_Window)
		return true;

	uint32 w = 0, h = 0;
	GetFramebufferSize(w, h);
	return glfwGetWindowAttrib(mp_Window, GLFW_ICONIFIED) == GLFW_TRUE || w == 0 || h == 0;
}

void* TNgine::GLFWWindow::GetNativeWindow() const
{
	return mp_Window;
}

TNgine::NativeWindowHandles TNgine::GLFWWindow::GetNativeHandles() const
{
	NativeWindowHandles handles;
#if defined(TNGINE_OS_WINDOWS)
	handles.Window = mp_Window ? static_cast<void*>(glfwGetWin32Window(mp_Window)) : nullptr;
#else
	handles.Window = mp_Window;
#endif
	return handles;
}

void TNgine::GLFWWindow::SetCursorShape(CursorShape shape)
{
	if (!mp_Window || shape == m_CursorShape)
		return;

	m_CursorShape = shape;

	if (shape == CursorShape::Hidden)
	{
		glfwSetInputMode(mp_Window, GLFW_CURSOR, GLFW_CURSOR_HIDDEN);
		return;
	}

	glfwSetInputMode(mp_Window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

	const int index = static_cast<int>(shape);
	if (!m_Cursors[index] && shape != CursorShape::Arrow)
	{
		int glfwShape = GLFW_ARROW_CURSOR;
		switch (shape)
		{
		case CursorShape::TextInput:  glfwShape = GLFW_IBEAM_CURSOR; break;
		case CursorShape::ResizeAll:  glfwShape = GLFW_RESIZE_ALL_CURSOR; break;
		case CursorShape::ResizeNS:   glfwShape = GLFW_VRESIZE_CURSOR; break;
		case CursorShape::ResizeEW:   glfwShape = GLFW_HRESIZE_CURSOR; break;
		case CursorShape::ResizeNESW: glfwShape = GLFW_RESIZE_NESW_CURSOR; break;
		case CursorShape::ResizeNWSE: glfwShape = GLFW_RESIZE_NWSE_CURSOR; break;
		case CursorShape::Hand:       glfwShape = GLFW_HAND_CURSOR; break;
		case CursorShape::NotAllowed: glfwShape = GLFW_NOT_ALLOWED_CURSOR; break;
		default: break;
		}

		// Some shapes do not exist on every platform: silence the error, fall back to the arrow.
		GLFWerrorfun previous = glfwSetErrorCallback(nullptr);
		m_Cursors[index] = glfwCreateStandardCursor(glfwShape);
		glfwSetErrorCallback(previous);
	}

	glfwSetCursor(mp_Window, static_cast<GLFWcursor*>(m_Cursors[index]));
}

const char* TNgine::GLFWWindow::GetClipboardText()
{
	const char* text = glfwGetClipboardString(mp_Window);
	return text ? text : "";
}

void TNgine::GLFWWindow::SetClipboardText(const char* text)
{
	glfwSetClipboardString(mp_Window, text ? text : "");
}

float32 TNgine::GLFWWindow::GetContentScale() const
{
#if defined(TNGINE_OS_MAC)
	// macOS window coordinates are already in points; Retina is handled by the framebuffer scale.
	return 1.0f;
#else
	float x = 1.0f, y = 1.0f;
	if (mp_Window)
		glfwGetWindowContentScale(mp_Window, &x, &y);
	return x > 0.0f ? x : 1.0f;
#endif
}

std::vector<const char*> TNgine::GLFWWindow::GetRequiredVulkanInstanceExtensions() const
{
	uint32 count = 0;
	const char** extensions = glfwGetRequiredInstanceExtensions(&count);

	if (!extensions)
	{
		return {};
	}

	return std::vector<const char*>(extensions, extensions + count);
}

bool TNgine::GLFWWindow::CreateVulkanSurface(void* instance, void* outSurface) const
{
#if defined(TNGINE_HAS_VULKAN_HEADERS)
	if (!mp_Window || !instance || !outSurface)
		return false;

	VkResult result = glfwCreateWindowSurface(static_cast<VkInstance>(instance), mp_Window, nullptr, static_cast<VkSurfaceKHR*>(outSurface));
	if (result != VK_SUCCESS)
	{
		CLOG_ERROR("glfwCreateWindowSurface failed ({})", static_cast<int>(result));
		return false;
	}
	return true;
#else
	(void)instance; (void)outSurface;
	CLOG_ERROR("Platform was built without Vulkan support");
	return false;
#endif
}

void TNgine::GLFWWindow::MakeContextCurrent()
{
	if (mp_Window && m_ClientAPI == WindowClientAPI::OpenGL)
		glfwMakeContextCurrent(mp_Window);
}

void TNgine::GLFWWindow::SwapBuffers()
{
	if (mp_Window && m_ClientAPI == WindowClientAPI::OpenGL)
		glfwSwapBuffers(mp_Window);
}

void TNgine::GLFWWindow::SetSwapInterval(int32 interval)
{
	if (m_ClientAPI == WindowClientAPI::OpenGL)
		glfwSwapInterval(interval);
}

void* TNgine::GLFWWindow::GetGLProcAddressFunc() const
{
	return reinterpret_cast<void*>(&glfwGetProcAddress);
}
