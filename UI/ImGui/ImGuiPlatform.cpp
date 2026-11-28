#include "ImGuiPlatform.h"

#include <imgui.h>

#include <Platform/Input/Input.h>

namespace TNgine::UI
{
	namespace
	{
		ImGuiKey ToImGuiKey(Key key)
		{
			switch (key)
			{
			case Key::Tab:          return ImGuiKey_Tab;
			case Key::Left:         return ImGuiKey_LeftArrow;
			case Key::Right:        return ImGuiKey_RightArrow;
			case Key::Up:           return ImGuiKey_UpArrow;
			case Key::Down:         return ImGuiKey_DownArrow;
			case Key::PageUp:       return ImGuiKey_PageUp;
			case Key::PageDown:     return ImGuiKey_PageDown;
			case Key::Home:         return ImGuiKey_Home;
			case Key::End:          return ImGuiKey_End;
			case Key::Insert:       return ImGuiKey_Insert;
			case Key::Delete:       return ImGuiKey_Delete;
			case Key::Backspace:    return ImGuiKey_Backspace;
			case Key::Space:        return ImGuiKey_Space;
			case Key::Enter:        return ImGuiKey_Enter;
			case Key::Escape:       return ImGuiKey_Escape;
			case Key::Apostrophe:   return ImGuiKey_Apostrophe;
			case Key::Comma:        return ImGuiKey_Comma;
			case Key::Minus:        return ImGuiKey_Minus;
			case Key::Period:       return ImGuiKey_Period;
			case Key::Slash:        return ImGuiKey_Slash;
			case Key::Semicolon:    return ImGuiKey_Semicolon;
			case Key::Equal:        return ImGuiKey_Equal;
			case Key::LeftBracket:  return ImGuiKey_LeftBracket;
			case Key::Backslash:    return ImGuiKey_Backslash;
			case Key::RightBracket: return ImGuiKey_RightBracket;
			case Key::GraveAccent:  return ImGuiKey_GraveAccent;
			case Key::World1:
			case Key::World2:       return ImGuiKey_Oem102;
			case Key::CapsLock:     return ImGuiKey_CapsLock;
			case Key::ScrollLock:   return ImGuiKey_ScrollLock;
			case Key::NumLock:      return ImGuiKey_NumLock;
			case Key::PrintScreen:  return ImGuiKey_PrintScreen;
			case Key::Pause:        return ImGuiKey_Pause;
			case Key::KPDecimal:    return ImGuiKey_KeypadDecimal;
			case Key::KPDivide:     return ImGuiKey_KeypadDivide;
			case Key::KPMultiply:   return ImGuiKey_KeypadMultiply;
			case Key::KPSubtract:   return ImGuiKey_KeypadSubtract;
			case Key::KPAdd:        return ImGuiKey_KeypadAdd;
			case Key::KPEnter:      return ImGuiKey_KeypadEnter;
			case Key::KPEqual:      return ImGuiKey_KeypadEqual;
			case Key::LeftShift:    return ImGuiKey_LeftShift;
			case Key::LeftControl:  return ImGuiKey_LeftCtrl;
			case Key::LeftAlt:      return ImGuiKey_LeftAlt;
			case Key::LeftSuper:    return ImGuiKey_LeftSuper;
			case Key::RightShift:   return ImGuiKey_RightShift;
			case Key::RightControl: return ImGuiKey_RightCtrl;
			case Key::RightAlt:     return ImGuiKey_RightAlt;
			case Key::RightSuper:   return ImGuiKey_RightSuper;
			case Key::Menu:         return ImGuiKey_Menu;
			default: break;
			}

			// Contiguous ranges (values follow GLFW key codes).
			const int k = static_cast<int>(key);
			if (k >= static_cast<int>(Key::D0) && k <= static_cast<int>(Key::D9))   return static_cast<ImGuiKey>(ImGuiKey_0 + (k - static_cast<int>(Key::D0)));
			if (k >= static_cast<int>(Key::A) && k <= static_cast<int>(Key::Z))     return static_cast<ImGuiKey>(ImGuiKey_A + (k - static_cast<int>(Key::A)));
			if (k >= static_cast<int>(Key::F1) && k <= static_cast<int>(Key::F24))  return static_cast<ImGuiKey>(ImGuiKey_F1 + (k - static_cast<int>(Key::F1)));
			if (k >= static_cast<int>(Key::KP0) && k <= static_cast<int>(Key::KP9)) return static_cast<ImGuiKey>(ImGuiKey_Keypad0 + (k - static_cast<int>(Key::KP0)));

			return ImGuiKey_None;
		}

		CursorShape ToCursorShape(ImGuiMouseCursor cursor)
		{
			switch (cursor)
			{
			case ImGuiMouseCursor_None:       return CursorShape::Hidden;
			case ImGuiMouseCursor_TextInput:  return CursorShape::TextInput;
			case ImGuiMouseCursor_ResizeAll:  return CursorShape::ResizeAll;
			case ImGuiMouseCursor_ResizeNS:   return CursorShape::ResizeNS;
			case ImGuiMouseCursor_ResizeEW:   return CursorShape::ResizeEW;
			case ImGuiMouseCursor_ResizeNESW: return CursorShape::ResizeNESW;
			case ImGuiMouseCursor_ResizeNWSE: return CursorShape::ResizeNWSE;
			case ImGuiMouseCursor_Hand:       return CursorShape::Hand;
			case ImGuiMouseCursor_NotAllowed: return CursorShape::NotAllowed;
			default:                          return CursorShape::Arrow;
			}
		}
	}
}

TNgine::UI::ImGuiPlatform::ImGuiPlatform(IWindow& window, EventBus& eventBus) : m_Window(window), m_EventBus(eventBus)
{
	ImGuiIO& io = ImGui::GetIO();
	io.BackendPlatformName = "TNgine";
	io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors;

	ImGuiPlatformIO& platformIO = ImGui::GetPlatformIO();
	platformIO.Platform_ClipboardUserData = this;
	platformIO.Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char*
	{
		auto* self = static_cast<ImGuiPlatform*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
		self->m_ClipboardCache = self->m_Window.GetClipboardText();
		return self->m_ClipboardCache.c_str();
	};
	platformIO.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text)
	{
		auto* self = static_cast<ImGuiPlatform*>(ImGui::GetPlatformIO().Platform_ClipboardUserData);
		self->m_Window.SetClipboardText(text);
	};

	m_KeyPressed = eventBus.KeyPressed.Subscribe([this](const KeyPressedEvent& e)
	{
		UpdateModifiers();
		ImGui::GetIO().AddKeyEvent(ToImGuiKey(static_cast<Key>(e.Key)), true);
	});

	m_KeyReleased = eventBus.KeyReleased.Subscribe([this](const KeyReleasedEvent& e)
	{
		UpdateModifiers();
		ImGui::GetIO().AddKeyEvent(ToImGuiKey(static_cast<Key>(e.Key)), false);
	});

	m_KeyTyped = eventBus.KeyTyped.Subscribe([](const KeyTypedEvent& e)
	{
		ImGui::GetIO().AddInputCharacter(e.Codepoint);
	});

	m_MouseMoved = eventBus.MouseMoved.Subscribe([](const MouseMovedEvent& e)
	{
		ImGui::GetIO().AddMousePosEvent(e.X, e.Y);
	});

	m_MouseDown = eventBus.MouseButtonPressed.Subscribe([this](const MouseButtonPressedEvent& e)
	{
		UpdateModifiers();
		if (e.Button >= 0 && e.Button < ImGuiMouseButton_COUNT)
			ImGui::GetIO().AddMouseButtonEvent(e.Button, true);
	});

	m_MouseUp = eventBus.MouseButtonReleased.Subscribe([this](const MouseButtonReleasedEvent& e)
	{
		UpdateModifiers();
		if (e.Button >= 0 && e.Button < ImGuiMouseButton_COUNT)
			ImGui::GetIO().AddMouseButtonEvent(e.Button, false);
	});

	m_MouseScrolled = eventBus.MouseScrolled.Subscribe([](const MouseScrolledEvent& e)
	{
		ImGui::GetIO().AddMouseWheelEvent(e.OffsetX, e.OffsetY);
	});

	m_Focus = eventBus.WindowFocus.Subscribe([](const WindowFocusEvent& e)
	{
		ImGui::GetIO().AddFocusEvent(e.Focused);
	});
}

TNgine::UI::ImGuiPlatform::~ImGuiPlatform()
{
	m_EventBus.KeyPressed.Unsubscribe(m_KeyPressed);
	m_EventBus.KeyReleased.Unsubscribe(m_KeyReleased);
	m_EventBus.KeyTyped.Unsubscribe(m_KeyTyped);
	m_EventBus.MouseMoved.Unsubscribe(m_MouseMoved);
	m_EventBus.MouseButtonPressed.Unsubscribe(m_MouseDown);
	m_EventBus.MouseButtonReleased.Unsubscribe(m_MouseUp);
	m_EventBus.MouseScrolled.Unsubscribe(m_MouseScrolled);
	m_EventBus.WindowFocus.Unsubscribe(m_Focus);

	ImGuiPlatformIO& platformIO = ImGui::GetPlatformIO();
	platformIO.Platform_GetClipboardTextFn = nullptr;
	platformIO.Platform_SetClipboardTextFn = nullptr;
	platformIO.Platform_ClipboardUserData = nullptr;

	ImGuiIO& io = ImGui::GetIO();
	io.BackendPlatformName = nullptr;
	io.BackendFlags &= ~ImGuiBackendFlags_HasMouseCursors;
}

void TNgine::UI::ImGuiPlatform::UpdateModifiers()
{
	ImGuiIO& io = ImGui::GetIO();
	io.AddKeyEvent(ImGuiMod_Ctrl, Input::IsKeyPressed(Key::LeftControl) || Input::IsKeyPressed(Key::RightControl));
	io.AddKeyEvent(ImGuiMod_Shift, Input::IsKeyPressed(Key::LeftShift) || Input::IsKeyPressed(Key::RightShift));
	io.AddKeyEvent(ImGuiMod_Alt, Input::IsKeyPressed(Key::LeftAlt) || Input::IsKeyPressed(Key::RightAlt));
	io.AddKeyEvent(ImGuiMod_Super, Input::IsKeyPressed(Key::LeftSuper) || Input::IsKeyPressed(Key::RightSuper));
}

void TNgine::UI::ImGuiPlatform::UpdateCursor()
{
	ImGuiIO& io = ImGui::GetIO();
	if (io.ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange)
	{
		return;
	}

	const ImGuiMouseCursor cursor = ImGui::GetMouseCursor();
	m_Window.SetCursorShape(io.MouseDrawCursor ? CursorShape::Hidden : ToCursorShape(cursor));
}

void TNgine::UI::ImGuiPlatform::NewFrame(float32 deltaTime)
{
	ImGuiIO& io = ImGui::GetIO();

	const float32 width = static_cast<float32>(m_Window.GetWidth());
	const float32 height = static_cast<float32>(m_Window.GetHeight());
	uint32 fbWidth = 0, fbHeight = 0;
	m_Window.GetFramebufferSize(fbWidth, fbHeight);

	io.DisplaySize = ImVec2(width, height);
	if (width > 0.0f && height > 0.0f)
	{
		io.DisplayFramebufferScale = ImVec2(static_cast<float32>(fbWidth) / width, static_cast<float32>(fbHeight) / height);
	}

	io.DeltaTime = deltaTime > 0.0f ? deltaTime : 1.0f / 60.0f;

	UpdateCursor();
}
