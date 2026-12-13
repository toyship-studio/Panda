#include "Fern/Events/EventQueue.hpp"
#include "Fern/Events/KeyEvents.hpp"
#include "Fern/Events/MenuEvents.hpp"
#include "Fern/Events/MouseEvents.hpp"
#include "Fern/Events/TouchEvents.hpp"
#include "Fern/Events/WindowEvents.hpp"
#include "Fern/Fern.hpp"

namespace Fern {

EventQueue::EventQueue()
    : m_events(30000) {}

void EventQueue::reset() {
    m_events.reset();
    m_droppedFiles.clear();
}

void EventQueue::postFilesDroppedEvent(std::vector<std::string> paths, float x, float y, Window *window) {
    if (isUnattended()) { return; }
    if (paths.empty()) { return; }
    m_droppedFiles.push_back(std::move(paths));
    FilesDroppedEvent event(static_cast<uint32_t>(m_droppedFiles.size() - 1), x, y, window);
    m_events.write(event);
}

const std::vector<std::string> &EventQueue::droppedFiles(const FilesDroppedEvent &event) const {
    static const std::vector<std::string> none;
    return event.list < m_droppedFiles.size() ? m_droppedFiles[event.list] : none;
}

Event *EventQueue::poll() {
    return static_cast<Event *>(m_events.read());
}

void EventQueue::postMouseButtonEvent(MouseButton button, bool pressed, Window *window, Modifiers modifiers) {
    if (isUnattended()) { return; }
    MouseKeyEvent event(button, pressed, window, modifiers);
    m_events.write(event);
}

void EventQueue::postSizeEvent(uint32_t width, uint32_t height, Window *window) {
    WindowResizeEvent event(width, height, window);
    m_events.write(event);
}

void EventQueue::postKeyEvent(Key key, bool down, Window *window, bool isRepeat, Modifiers modifiers) {
    if (isUnattended()) { return; }
    if (down) {
        KeyPressedEvent event(key, window, isRepeat, modifiers);
        m_events.write(event);
    } else {
        KeyReleasedEvent event(key, window, modifiers);
        m_events.write(event);
    }
}

void EventQueue::postCharEvent(uint32_t c, Window *window) {
    if (isUnattended()) { return; }
    CharacterInputEvent event(c, window);
    m_events.write(event);
}

void EventQueue::postMouseEvent(double x, double y, double dx, double dy, Window *window, Modifiers modifiers) {
    if (isUnattended()) { return; }
    MouseMovedEvent event(x, y, dx, dy, window, modifiers);
    m_events.write(event);
}

void EventQueue::postScrollEvent(
    double xoffset, double yoffset, bool isTrackpad, bool isMomentum, bool isGestureEnded, Window *window,
    Modifiers modifiers
) {
    if (isUnattended()) { return; }
    MouseScrolledEvent event(xoffset, yoffset, isTrackpad, isMomentum, isGestureEnded, window, modifiers);
    m_events.write(event);
}

void EventQueue::postMagnifyEvent(double magnification, bool isGestureEnded, Window *window, Modifiers modifiers) {
    if (isUnattended()) { return; }
    MouseScrolledEvent event(0.0, 0.0, true, false, isGestureEnded, window, modifiers);
    event.magnification = magnification;
    m_events.write(event);
}

void EventQueue::postWindowCloseRequest(Window *window) {
    WindowCloseRequestEvent event(window);
    m_events.write(event);
}

void EventQueue::postWindowFocusEvent(bool focused, Window *window) {
    WindowFocusEvent event(focused, window);
    m_events.write(event);
}

void EventQueue::postWindowMinimizedEvent(bool minimized, Window *window) {
    WindowMinimizeEvent event(minimized, window);
    m_events.write(event);
}

void EventQueue::postAppQuitRequest() {
    QuitRequestEvent event;
    m_events.write(event);
}

void EventQueue::postTouchBeganEvent(int id, float x, float y, Window *window) {
    if (isUnattended()) { return; }
    TouchBeganEvent event(id, x, y, window);
    m_events.write(event);
}

void EventQueue::postTouchMovedEvent(int id, float x, float y, Window *window) {
    if (isUnattended()) { return; }
    TouchMovedEvent event(id, x, y, window);
    m_events.write(event);
}

void EventQueue::postTouchEndedEvent(int id, Window *window) {
    if (isUnattended()) { return; }
    TouchEndedEvent event(id, window);
    m_events.write(event);
}

void EventQueue::postMenuCommandEvent(MenuCommandId commandId, Window *window) {
    MenuCommandEvent event(commandId, window);
    m_events.write(event);
}

} // namespace Fern
