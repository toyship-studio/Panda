#pragma once

#include "PandaUI/Core/Base.hpp"

namespace PandaUI {

class View;

enum class PointerType {
    Mouse,
    Touch,
};

enum class PointerButton {
    None,
    Left,
    Right,
    Middle,
};

struct PointerEvent {
    PointerType type = PointerType::Mouse;
    PointerButton button = PointerButton::None;
    int pointerId = 0;
    // Where the pointer is in the window, and how far it went since its last event — the same
    // for every view the event comes to. A view asks for the place in its own coordinates.
    Point position;
    Point delta;
    bool isPrimary = true;
    // Which press in a row this one is, the presses in one place and soon after each other
    // (Context counts them, of a mouse and of a finger alike): 2 — a double click or a double tap,
    // 3 — a triple one. A release and the moves before it carry the count of their press.
    int clickCount = 1;
    // When it happened, in seconds of a clock that never goes back. The host gives the moment the
    // system noted, so what is told by time — a double click, the speed of a swipe — does not
    // depend on how long the frames took. 0 — the host does not know: the context puts its own
    // clock there, the frame the event came in.
    double timestamp = 0.0;
    // Keyboard modifiers at the moment of the event (as in KeyEvent). On macOS "command" is
    // isSuperDown, on Windows/Linux "multiple selection" is isControlDown.
    bool isShiftDown = false;
    bool isControlDown = false;
    bool isAltDown = false;
    bool isSuperDown = false;
    bool isHandled = false;

    // The press that acts — clicks, selects, drags: of a finger, or of the main button of a
    // mouse. The other buttons ask for a menu (View::contextMenu) or are a view's own to use.
    bool isPrimaryButton() const {
        return type == PointerType::Touch || button == PointerButton::Left;
    }
    // Where the pointer is, and where it was at its last event, in the coordinates of a view (the
    // location(in:) and previousLocation(in:) of a UITouch); null — in those of the window. A
    // view that handles the event asks for itself.
    Point locationInView(const View *view) const;
    Point previousLocationInView(const View *view) const;
};

struct ScrollEvent {
    Point position; // where the pointer is in the window
    Point delta;
    bool isTrackpad = false;
    bool isMomentum = false;
    bool isGestureEnded = false;
    // A pinch of the trackpad: the share the fingers moved apart by since the last event (0.05 —
    // 5% larger, negative — smaller); the delta is zero then. What shows something that can be
    // looked at closer (a viewport, a preview) zooms by it; a scroll view has nothing to do with it.
    float magnification = 0.f;
    double timestamp = 0.0; // when it happened, as in PointerEvent
    // Keyboard modifiers at the moment of the event, as in PointerEvent.
    bool isShiftDown = false;
    bool isControlDown = false;
    bool isAltDown = false;
    bool isSuperDown = false;
    bool isHandled = false;

    // Where the pointer is in the coordinates of a view, as in PointerEvent.
    Point locationInView(const View *view) const;
};

} // namespace PandaUI
