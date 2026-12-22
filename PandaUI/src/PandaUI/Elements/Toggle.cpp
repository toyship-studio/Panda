#include "PandaUI/Elements/Toggle.hpp"

#include "PandaUI/Core/Theme.hpp"

#include <utility>

namespace PandaUI {

ToggleAppearance &Toggle::defaultAppearance() {
    static ToggleAppearance appearance;
    return appearance;
}

Toggle::Toggle()
    : m_thumbView(std::make_shared<Panel>())
    , m_onValueChanged(nullptr)
    , m_appearance(defaultAppearance()) {
    setCursor(Cursor::PointingHand);
    m_thumbView->setUserInteractionEnabled(false);
    // No toggle shadow — a flat look per the design (only floating layers have shadows).
    m_thumbView->layout().setPositionType(PositionType::Absolute);
    addSubview(m_thumbView);
    applyAppearance();
}

void Toggle::setAppearance(const ToggleAppearance &appearance) {
    m_appearance = appearance;
    applyAppearance();
}

float Toggle::knobSlide() const {
    return m_appearance.trackWidth - 2.f * m_appearance.knobInset - m_appearance.knobSize;
}

void Toggle::applyAppearance() {
    surface().setCornerRadius(m_appearance.trackHeight * 0.5f);
    surface().setBorderWidth(m_appearance.borderWidth);
    layout().setSize({m_appearance.trackWidth, m_appearance.trackHeight});

    m_thumbView->surface().setCornerRadius(m_appearance.knobSize * 0.5f);
    m_thumbView->layout().setSize({m_appearance.knobSize, m_appearance.knobSize});
    m_thumbView->layout().setPosition(Edge::Top, Length::points(m_appearance.knobInset));
    // The knob sits in the off position through layout; the on/off shift is its offset (a redraw
    // only, no relayout every frame).
    m_thumbView->layout().setPosition(Edge::Left, Length::points(m_appearance.knobInset));
    if (m_appearance.knobImage) {
        m_thumbView->surface().setBackgroundImage(m_appearance.knobImage);
    } else {
        m_thumbView->surface().clearBackgroundImage();
    }
    m_thumbView->setOffset(Point(isOn() ? knobSlide() : 0.f, 0.f));

    updateAppearance();
}

void Toggle::setOn(bool on) {
    setSelected(on);
}

void Toggle::setOnValueChanged(ValueChangedCallback callback) {
    m_onValueChanged = std::move(callback);
}

void Toggle::performPrimaryAction() {
    setOn(!isOn());
    sendActions(ControlEvent::ValueChanged);
    if (m_onValueChanged) { m_onValueChanged(*this); }
    Control::performPrimaryAction();
}

void Toggle::controlStateChanged(ControlState previousState, ControlState currentState) {
    // The knob position depends only on on/off, so it is moved only on an actual change of
    // Selected, not on hover/focus/highlight.
    if (contains(previousState, ControlState::Selected) == contains(currentState, ControlState::Selected)) {
        updateAppearance();
        return;
    }
    // The knob slides to its side and the track takes the color of that side with it; in a
    // toggle that is not shown yet both are just there.
    const Point target(isOn() ? knobSlide() : 0.f, 0.f);
    animate(m_appearance.animation, [this, target] {
        updateAppearance();
        m_thumbView->setOffset(target);
    });
}

void Toggle::themeChanged() {
    updateAppearance();
}

void Toggle::updateAppearance() {
    const bool on = isOn();
    ThemeColor track = on ? m_appearance.trackOn : m_appearance.trackOff;
    ThemeColor knob = m_appearance.knob;
    ThemeColor border = Color(0.f, 0.f, 0.f, 0.f); // no visible border (design); a border only in focus

    if (hasControlState(ControlState::Disabled)) {
        track = m_appearance.trackDisabled;
        knob = m_appearance.knobDisabled;
    } else if (hasControlState(ControlState::Highlighted)) {
        track = track.withShade(on ? m_appearance.pressedShadeOn : m_appearance.pressedShadeOff);
    } else if (hasControlState(ControlState::Hovered) || hasControlState(ControlState::Focused)) {
        track = track.withShade(m_appearance.hoverShade);
        if (hasControlState(ControlState::Focused)) { border = m_appearance.focusBorder; }
    }

    setBackgroundColor(track);
    surface().setBorderColor(border);
    const SurfaceImage &trackImage = on ? m_appearance.trackOnImage : m_appearance.trackOffImage;
    if (trackImage) {
        surface().setBackgroundImage(trackImage);
    } else {
        surface().clearBackgroundImage();
    }
    m_thumbView->setBackgroundColor(knob);
}

} // namespace PandaUI
