#pragma once

#include <Foundation/CommandBuffer.hpp>

namespace Fern {

class Window;

enum EventType {
    None = 0,
    WindowResize,
    WindowCloseRequest,
    // The window got or lost the keyboard focus (macOS: the key window; Windows: WM_SETFOCUS /
    // WM_KILLFOCUS; GLFW: the focus callback). A loss drops every held key and button of the
    // consumers: the releases of keys held across the loss never arrive.
    WindowFocus,
    WindowLostFocus,
    // The window was minimized / came back: nothing is visible and no input arrives in between.
    WindowMinimized,
    WindowRestored,
    QuitRequest,
    KeyPressed,
    InputCharacter,
    KeyReleased,
    MouseButtonPressed,
    MouseButtonReleased,
    MouseMoved,
    MouseScrolled,
    TouchBegan,
    TouchMoved,
    TouchEnded,
    MenuCommand,
    // Files dropped onto a window from the file manager (FilesDroppedEvent): macOS, Windows,
    // Linux. Their paths are in the queue (EventQueue::droppedFiles) until it is reset.
    FilesDropped
};

struct Event : public Foundation::CommandBuffer::Command {
    Event(EventType type, Window *window = nullptr)
        : Command(type)
        , window(window) {}

    Window *getWindow() const {
        return window;
    }

    bool isHandled = false;
    Window *window = nullptr;
    // When it happened, in seconds of a clock that never goes back (std::chrono::steady_clock):
    // the moment the system noted, not the one the application got to it. Under GLFW, which does
    // not hand that moment over, it is when the event was taken from the system.
    double time = 0.0;
};

} // namespace Fern
