
#pragma once

#include "Fern/Events/Event.hpp"

namespace Fern {

// A finger on the screen: it comes down (began), moves and leaves (ended; a touch the system took
// away ends the same way). `id` names the finger from its coming down to its leaving and is never
// given to another one: a finger that lands in the same frame in which another lifted is a new
// touch for whoever reads the touches once a frame, not the old one in a new place. Points of the
// window, from its top left corner.
struct TouchBeganEvent : public Event {
    TouchBeganEvent(int id, float x, float y, Window *window)
        : Event(EventType::TouchBegan, window)
        , id(id)
        , x(x)
        , y(y) {}

    int id;
    float x, y;
};

struct TouchMovedEvent : public Event {
    TouchMovedEvent(int id, float x, float y, Window *window)
        : Event(EventType::TouchMoved, window)
        , id(id)
        , x(x)
        , y(y) {}

    int id;
    float x, y;
};

struct TouchEndedEvent : public Event {
    TouchEndedEvent(int id, Window *window)
        : Event(EventType::TouchEnded, window)
        , id(id) {}

    int id;
};

} // namespace Fern
