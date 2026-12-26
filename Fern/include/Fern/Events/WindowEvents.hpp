#include "Fern/Events/Event.hpp"

#include <cstdint>

namespace Fern {

class WindowResizeEvent : public Event {
public:
    WindowResizeEvent(uint16_t width, uint16_t height, Window *window)
        : Event(EventType::WindowResize, window)
        , width(width)
        , height(height) {}

    uint16_t getWidth() const {
        return width;
    }

    uint16_t getHeight() const {
        return height;
    }

private:
    uint16_t width, height;
};

class WindowCloseRequestEvent : public Event {
public:
    WindowCloseRequestEvent(Window *window)
        : Event(EventType::WindowCloseRequest, window) {}
};

class QuitRequestEvent : public Event {
public:
    QuitRequestEvent()
        : Event(EventType::QuitRequest) {}
};

// WindowFocus / WindowLostFocus: the window got or lost the keyboard focus.
class WindowFocusEvent : public Event {
public:
    WindowFocusEvent(bool focused, Window *window)
        : Event(focused ? EventType::WindowFocus : EventType::WindowLostFocus, window)
        , focused(focused) {}

    bool focused;
};

// FilesDropped: files of the file manager dropped onto the window — the list of their paths in the
// queue (EventQueue::droppedFiles) and the point of the drop, in the coordinates of the mouse
// events.
class FilesDroppedEvent : public Event {
public:
    FilesDroppedEvent(uint32_t list, float x, float y, Window *window)
        : Event(EventType::FilesDropped, window)
        , list(list)
        , x(x)
        , y(y) {}
    uint32_t list;
    float x, y;
};

// WindowMinimized / WindowRestored. On a phone: the application goes to the background and comes back.
// The first is taken at once, before the system holds the application (Fern::dispatchEvents).
class WindowMinimizeEvent : public Event {
public:
    WindowMinimizeEvent(bool minimized, Window *window)
        : Event(minimized ? EventType::WindowMinimized : EventType::WindowRestored, window)
        , minimized(minimized) {}

    bool minimized;
};

} // namespace Fern
