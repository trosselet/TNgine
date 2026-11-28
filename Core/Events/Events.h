#ifndef EVENTS_H__INCLUDED
#define EVENTS_H__INCLUDED

#include "../TMath.h"

namespace TNgine
{
    enum class EventType
    {
        None = 0,

        KeyPressed,
        KeyReleased,
        KeyTyped,

        MouseMoved,
        MouseButtonPressed,
        MouseButtonReleased,
        MouseScrolled,

        WindowClose,
        WindowResize,
        WindowFocus,
        FramebufferResize
    };

    struct Event
    {
        EventType Type = EventType::None;
    };

    // Modifier bits carried by key events (state at the moment of the key press:
    // a quick Ctrl+C can be released before the frame reads the keyboard).
    enum KeyModifier : uint8
    {
        KeyMod_None    = 0,
        KeyMod_Shift   = 1 << 0,
        KeyMod_Control = 1 << 1,
        KeyMod_Alt     = 1 << 2,
        KeyMod_Super   = 1 << 3
    };

    struct KeyPressedEvent : public Event
    {
        int32 Key = 0;
        bool Repeat = false;
        uint8 Mods = KeyMod_None;

        KeyPressedEvent() { Type = EventType::KeyPressed; }
        KeyPressedEvent(int32 key, bool repeat, uint8 mods = KeyMod_None) : Key(key), Repeat(repeat), Mods(mods) { Type = EventType::KeyPressed; }
    };

    struct KeyReleasedEvent : public Event
    {
        int32 Key = 0;

        KeyReleasedEvent() { Type = EventType::KeyReleased; }
        KeyReleasedEvent(int32 key) : Key(key) { Type = EventType::KeyReleased; }
    };

    // Unicode code point typed by the user (text input for UI).
    struct KeyTypedEvent : public Event
    {
        uint32 Codepoint = 0;

        KeyTypedEvent() { Type = EventType::KeyTyped; }
        KeyTypedEvent(uint32 codepoint) : Codepoint(codepoint) { Type = EventType::KeyTyped; }
    };

    struct MouseMovedEvent : public Event
    {
        float32 X = 0.0f;
        float32 Y = 0.0f;

        MouseMovedEvent() { Type = EventType::MouseMoved; }
        MouseMovedEvent(float32 x, float32 y) : X(x), Y(y) { Type = EventType::MouseMoved; }
    };

    struct MouseButtonPressedEvent : public Event
    {
        int32 Button = 0;

        MouseButtonPressedEvent() { Type = EventType::MouseButtonPressed; }
        MouseButtonPressedEvent(int32 button) : Button(button) { Type = EventType::MouseButtonPressed; }
    };

    struct MouseButtonReleasedEvent : public Event
    {
        int32 Button = 0;

        MouseButtonReleasedEvent() { Type = EventType::MouseButtonReleased; }
        MouseButtonReleasedEvent(int32 button) : Button(button) { Type = EventType::MouseButtonReleased; }
    };

    struct MouseScrolledEvent : public Event
    {
        float32 OffsetX = 0.0f;
        float32 OffsetY = 0.0f;

        MouseScrolledEvent() { Type = EventType::MouseScrolled; }
        MouseScrolledEvent(float32 x, float32 y) : OffsetX(x), OffsetY(y) { Type = EventType::MouseScrolled; }
    };

    struct WindowCloseEvent : public Event
    {
        WindowCloseEvent() { Type = EventType::WindowClose; }
    };

    // Window size in screen coordinates.
    struct WindowResizeEvent : public Event
    {
        uint32 Width = 800;
        uint32 Height = 600;

        WindowResizeEvent() { Type = EventType::WindowResize; }
        WindowResizeEvent(uint32 width, uint32 height) : Width(width), Height(height) { Type = EventType::WindowResize; }
    };

    // Drawable size in pixels (differs from window size on HiDPI / Retina).
    struct FramebufferResizeEvent : public Event
    {
        uint32 Width = 0;
        uint32 Height = 0;

        FramebufferResizeEvent() { Type = EventType::FramebufferResize; }
        FramebufferResizeEvent(uint32 width, uint32 height) : Width(width), Height(height) { Type = EventType::FramebufferResize; }
    };

    struct WindowFocusEvent : public Event
    {
        bool Focused = true;

        WindowFocusEvent() { Type = EventType::WindowFocus; }
        WindowFocusEvent(bool focused) : Focused(focused) { Type = EventType::WindowFocus; }
    };
}

#endif // !EVENTS_H__INCLUDED
