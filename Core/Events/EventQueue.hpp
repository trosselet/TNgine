#ifndef EVENT_QUEUE_H__INCLUDED
#define EVENT_QUEUE_H__INCLUDED

#include <functional>
#include <utility>

#include "../Containers/DynArray.hpp"

namespace TNgine
{
    // Deferred, typed event queue.
    // Push() stores events; Dispatch() (main thread, once per frame) delivers them.
    // Subscribers may be any callable (lambdas with captures, member binds, ...).
    template<typename T>
    class EventQueue
    {
    public:

        using EventType = T;
        using Callback = std::function<void(const EventType&)>;

        struct Subscriber
        {
            uint64 Id;
            Callback Function;
        };

    public:

        void Push(const T& event)
        {
            m_Events.PushBack(event);
        }

        [[nodiscard]] uint64 Subscribe(Callback callback)
        {
            uint64 id = m_NextId++;

            m_Subscribers.PushBack({ id, std::move(callback) });

            return id;
        }

        void Unsubscribe(uint64 id)
        {
            for (uint64 i = 0; i < m_Subscribers.Size(); ++i)
            {
                if (m_Subscribers[i].Id == id)
                {
                    m_Subscribers.Erase(i);
                    return;
                }
            }
        }

        void Dispatch()
        {
            if (m_Events.Empty())
            {
                return;
            }

            // Swap out first: callbacks may push new events, which would otherwise
            // reallocate the array we are iterating (use-after-free).
            DynArray<T> events = std::move(m_Events);
            m_Events = DynArray<T>();

            for (uint64 e = 0; e < events.Size(); ++e)
            {
                for (uint64 s = 0; s < m_Subscribers.Size(); ++s)
                {
                    m_Subscribers[s].Function(events[e]);
                }
            }
        }

        void Clear()
        {
            m_Events.Clear();
        }

    private:

        uint64 m_NextId = 1;

        DynArray<T> m_Events;
        DynArray<Subscriber> m_Subscribers;
    };
}

#endif // !EVENT_QUEUE_H__INCLUDED
