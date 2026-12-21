#pragma once

#include "PandaUI/Core/Base.hpp"

namespace PandaUI {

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
    Point position;
    Point delta;
    bool isPrimary = true;
    // Which press in a row this one is, the presses in one place and soon after each other
    // (Context counts them, of a mouse and of a finger alike): 2 — a double click or a double tap,
    // 3 — a triple one. A release and the moves before it carry the count of their press.
    int clickCount = 1;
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
};

struct ScrollEvent {
    Point position;
    Point delta;
    bool isTrackpad = false;
    bool isMomentum = false;
    bool isGestureEnded = false;
    // A pinch of the trackpad: the share the fingers moved apart by since the last event (0.05 —
    // 5% larger, negative — smaller); the delta is zero then. What shows something that can be
    // looked at closer (a viewport, a preview) zooms by it; a scroll view has nothing to do with it.
    float magnification = 0.f;
    // Keyboard modifiers at the moment of the event, as in PointerEvent.
    bool isShiftDown = false;
    bool isControlDown = false;
    bool isAltDown = false;
    bool isSuperDown = false;
    bool isHandled = false;
};

} // namespace PandaUI
