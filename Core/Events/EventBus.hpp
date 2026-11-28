#ifndef EVENT_BUS_H__INCLUDED
#define EVENT_BUS_H__INCLUDED

#include "EventQueue.hpp"

#include "Events.h"

namespace TNgine
{
    class EventBus
    {
    public:

        EventQueue<KeyPressedEvent>  KeyPressed;
        EventQueue<KeyReleasedEvent> KeyReleased;
        EventQueue<KeyTypedEvent>    KeyTyped;

        EventQueue<MouseMovedEvent>          MouseMoved;
        EventQueue<MouseButtonPressedEvent>  MouseButtonPressed;
        EventQueue<MouseButtonReleasedEvent> MouseButtonReleased;
        EventQueue<MouseScrolledEvent>       MouseScrolled;

        EventQueue<WindowCloseEvent>       WindowClose;
        EventQueue<WindowResizeEvent>      WindowResize;
        EventQueue<WindowFocusEvent>       WindowFocus;
        EventQueue<FramebufferResizeEvent> FramebufferResize;

    public:

        void Dispatch()
        {
            KeyPressed.Dispatch();
            KeyReleased.Dispatch();
            KeyTyped.Dispatch();

            MouseMoved.Dispatch();
            MouseButtonPressed.Dispatch();
            MouseButtonReleased.Dispatch();
            MouseScrolled.Dispatch();

            WindowClose.Dispatch();
            WindowResize.Dispatch();
            WindowFocus.Dispatch();
            FramebufferResize.Dispatch();
        }
    };
}

#endif // !EVENT_BUS_H__INCLUDED
