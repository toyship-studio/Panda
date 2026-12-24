#pragma once

#include "PandaUI/Core/View.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace PandaUI {

enum class ControlState : uint8_t {
    Normal = 0,
    Hovered = 1 << 0,
    Highlighted = 1 << 1,
    Disabled = 1 << 2,
    Selected = 1 << 3,
    Focused = 1 << 4,
};

constexpr ControlState operator|(ControlState lhs, ControlState rhs) {
    return static_cast<ControlState>(static_cast<uint8_t>(lhs) | static_cast<uint8_t>(rhs));
}

constexpr ControlState operator&(ControlState lhs, ControlState rhs) {
    return static_cast<ControlState>(static_cast<uint8_t>(lhs) & static_cast<uint8_t>(rhs));
}

constexpr ControlState &operator|=(ControlState &lhs, ControlState rhs) {
    lhs = lhs | rhs;
    return lhs;
}

constexpr bool contains(ControlState state, ControlState flag) {
    return (static_cast<uint8_t>(state & flag) != 0);
}

// What a control tells of (the events of a UIControl): the actions added for an event are called
// when it happens. Told by the user only — a value set by the code calls nobody.
enum class ControlEvent : uint8_t {
    // What the control is for was asked of it: a press let go on it, Space or Enter with the
    // focus on it, Enter in a text field.
    PrimaryActionTriggered,
    // The value was changed: a switch, a slider, a stepper, a segmented control, a combobox, a
    // color.
    ValueChanged,
    // A press: it went down on the control; it was let go on it, or beside it; it was taken
    // away — a scroll view took the finger, the control was disabled under it.
    TouchDown,
    TouchUpInside,
    TouchUpOutside,
    TouchCancel,
    // A text field: it took the focus; its text was changed; it gave the focus up; Enter was
    // pressed in it.
    EditingDidBegin,
    EditingChanged,
    EditingDidEnd,
    EditingDidEndOnExit,
};

class Control : public View {
public:
    using ActionCallback = std::function<void(Control &)>;

    Control();

    ControlState getState() const {
        return m_controlState;
    }
    bool hasState(ControlState state) const {
        return contains(m_controlState, state);
    }

    // The three states a control is put into, each by its setter (the isEnabled, isSelected and
    // isHighlighted of a UIControl). A control of one's own that looks otherwise in one of them
    // overrides the setter: the control is highlighted by its own setter while a press is on it,
    // so an override of it hears of the press too. controlStateChanged is told of every state at
    // once — of these, of the pointer over the control and of the focus.
    void setEnabled(bool enabled) override;
    // Chosen among others: a tool in the hand, a tab that is open.
    virtual void setSelected(bool selected);
    bool isSelected() const {
        return m_isSelected;
    }
    // Held down: set by the control while a press is on it, taken back when the press leaves it or
    // ends.
    virtual void setHighlighted(bool highlighted);
    bool isHighlighted() const {
        return m_isHighlighted;
    }

    void addAction(ControlEvent event, ActionCallback action);
    void removeActions(ControlEvent event);
    void setPrimaryAction(ActionCallback action);
    // Calls the actions of an event, as the control does when it happens (the sendActions(for:)
    // of UIKit): a control of one's own tells of what was done to it by this.
    void sendActions(ControlEvent event);
    // Does what the control is for, as a press let go on it does: a button calls its action, a
    // switch turns over, a menu opens. A control of one's own overrides it to do its own.
    virtual void performPrimaryAction();

    bool pointerDown(PointerEvent &event) override;
    bool pointerUp(PointerEvent &event) override;
    bool pointerMove(PointerEvent &event) override;
    bool keyDown(KeyEvent &event) override;
    void hoverChanged(bool hovered) override;
    void focusChanged(bool focused) override;
    void interactionCancelled() override;

protected:
    // Whether a press takes hold of the control: the primary button on an enabled one.
    virtual bool acceptsPointer(const PointerEvent &event) const;
    // The state of the control (getState) went from one to another.
    virtual void controlStateChanged(ControlState previousState, ControlState currentState);

private:
    struct ActionEntry {
        ControlEvent event;
        ActionCallback callback;
    };

    bool isTrackingPointer(const PointerEvent &event) const;
    void updateControlState();

    std::vector<ActionEntry> m_actions;
    ControlState m_controlState;
    bool m_isSelected;
    bool m_isHighlighted;
    bool m_isTracking;
    PointerType m_trackingPointerType;
    int m_trackingPointerId;
};

} // namespace PandaUI
