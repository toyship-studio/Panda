#include "PandaUI/Elements/Switch.hpp"

#include "PandaUI/Core/Theme.hpp"

#include <utility>

namespace PandaUI {

SwitchAppearance &Switch::defaultAppearance() {
    static SwitchAppearance appearance;
    return appearance;
}

Switch::Switch()
    : m_thumbView(std::make_shared<Panel>())
    , m_onValueChanged(nullptr)
    , m_appearance(defaultAppearance()) {
    setCursor(Cursor::PointingHand);
    m_thumbView->setUserInteractionEnabled(false);
    // No shadow — a flat look per the design (only floating layers have shadows).
    m_thumbView->layout().setPositionType(PositionType::Absolute);
    addSubview(m_thumbView);
    applyAppearance();
}

void Switch::setAppearance(const SwitchAppearance &appearance) {
    m_appearance = appearance;
    applyAppearance();
}

float Switch::knobSlide() const {
    return m_appearance.trackWidth - 2.f * m_appearance.knobInset - m_appearance.knobSize;
}

void Switch::applyAppearance() {
    layer().setCornerRadius(m_appearance.trackHeight * 0.5f);
    layer().setBorderWidth(m_appearance.borderWidth);
    layout().setSize({m_appearance.trackWidth, m_appearance.trackHeight});

    m_thumbView->layer().setCornerRadius(m_appearance.knobSize * 0.5f);
    m_thumbView->layout().setSize({m_appearance.knobSize, m_appearance.knobSize});
    m_thumbView->layout().setPosition(Edge::Top, Length::points(m_appearance.knobInset));
    // The knob sits in the off position through layout; the on/off shift is its offset (a redraw
    // only, no relayout every frame).
    m_thumbView->layout().setPosition(Edge::Left, Length::points(m_appearance.knobInset));
    if (m_appearance.knobImage) {
        m_thumbView->layer().setBackgroundImage(m_appearance.knobImage);
    } else {
        m_thumbView->layer().clearBackgroundImage();
    }
    m_thumbView->setOffset(Point(isOn() ? knobSlide() : 0.f, 0.f));

    updateAppearance();
}

void Switch::setOn(bool on) {
    setOn(on, false);
}

void Switch::setOn(bool on, bool animated) {
    m_setsAtOnce = !animated;
    setSelected(on);
    m_setsAtOnce = false;
}

void Switch::setOnValueChanged(ValueChangedCallback callback) {
    m_onValueChanged = std::move(callback);
}

void Switch::performPrimaryAction() {
    setOn(!isOn(), true);
    sendActions(ControlEvent::ValueChanged);
    if (m_onValueChanged) { m_onValueChanged(*this); }
    Control::performPrimaryAction();
}

void Switch::controlStateChanged(ControlState previousState, ControlState currentState) {
    // The knob position depends only on on/off, so it is moved only on an actual change of
    // Selected, not on hover/focus/highlight.
    if (contains(previousState, ControlState::Selected) == contains(currentState, ControlState::Selected)) {
        updateAppearance();
        return;
    }
    // The knob slides to its side and the track takes the color of that side with it; in a
    // switch that is not shown yet both are just there.
    const Point target(isOn() ? knobSlide() : 0.f, 0.f);
    if (m_setsAtOnce) {
        withoutAnimation([this, target] {
            updateAppearance();
            m_thumbView->setOffset(target);
        });
        return;
    }
    animate(m_appearance.animation, [this, target] {
        updateAppearance();
        m_thumbView->setOffset(target);
    });
}

void Switch::themeChanged() {
    updateAppearance();
}

void Switch::updateAppearance() {
    const bool on = isOn();
    ThemeColor track = on ? m_appearance.trackOn : m_appearance.trackOff;
    ThemeColor knob = m_appearance.knob;
    ThemeColor border = Color(0.f, 0.f, 0.f, 0.f); // no visible border (design); a border only in focus

    if (hasState(ControlState::Disabled)) {
        track = m_appearance.trackDisabled;
        knob = m_appearance.knobDisabled;
    } else if (hasState(ControlState::Highlighted)) {
        track = track.withShade(on ? m_appearance.pressedShadeOn : m_appearance.pressedShadeOff);
    } else if (hasState(ControlState::Hovered) || hasState(ControlState::Focused)) {
        track = track.withShade(m_appearance.hoverShade);
        if (hasState(ControlState::Focused)) { border = m_appearance.focusBorder; }
    }

    setBackgroundColor(track);
    layer().setBorderColor(border);
    const LayerImage &trackImage = on ? m_appearance.trackOnImage : m_appearance.trackOffImage;
    if (trackImage) {
        layer().setBackgroundImage(trackImage);
    } else {
        layer().clearBackgroundImage();
    }
    m_thumbView->setBackgroundColor(knob);
}

} // namespace PandaUI
