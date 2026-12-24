#include "Sections/EventProbe.hpp"

#include "Demo/DemoStyle.hpp"

#include <string>
#include <utility>

namespace PandaUI::Gallery {

namespace {

    std::string point(Point p) {
        return "(" + std::to_string(static_cast<int>(p.x)) + ", " + std::to_string(static_cast<int>(p.y)) + ")";
    }

} // namespace

EventProbe::EventProbe(std::function<void(const std::string &)> onEvent)
    : m_onEvent(std::move(onEvent)) {
    setFocusable(true);
    setCursor(Cursor::PointingHand);
    addSubviews();
    setupLayout();
    setupStyle();
}

void EventProbe::addSubviews() {
    m_hint = std::make_shared<Label>("Click here, scroll the wheel, type after clicking");
    m_hint->setFont(Font(Style::BodyFont));
    m_hint->setUserInteractionEnabled(false);
    addSubview(m_hint);
}

void EventProbe::setupLayout() {
    layout().setHeight(Length::points(80.f));
    layout().setFlexDirection(FlexDirection::Row);
    layout().setAlignItems(Align::Center);
    layout().setJustifyContent(Justify::Center);
    layout().setPadding(12.f);
}

void EventProbe::setupStyle() {
    const Theme &t = Theme::current();
    layer().setCornerRadius(Style::CardRadius);
    layer().setBorderWidth(1.f);
    layer().setBorderColor(m_focused ? t.focusRing : t.border);
    setBackgroundColor(hasState(ControlState::Hovered) ? t.controlHover : t.control);
    m_hint->setTextRole(TextRole::Secondary);
}

bool EventProbe::pointerDown(PointerEvent &event) {
    if (m_onEvent) { m_onEvent("pointerDown " + point(event.locationInView(this))); }
    return true;
}

bool EventProbe::pointerUp(PointerEvent &event) {
    if (m_onEvent) { m_onEvent("pointerUp " + point(event.locationInView(this))); }
    return true;
}

bool EventProbe::scroll(ScrollEvent &event) {
    if (m_onEvent) {
        m_onEvent("scroll dy=" + std::to_string(static_cast<int>(event.delta.y)));
    }
    return true;
}

bool EventProbe::keyDown(KeyEvent &event) {
    if (m_onEvent) { m_onEvent("keyDown key=" + std::to_string(static_cast<int>(event.key))); }
    return true;
}

void EventProbe::focusChanged(bool focused) {
    m_focused = focused;
    if (m_onEvent) { m_onEvent(focused ? "focus gained" : "focus lost"); }
    setupStyle();
}

void EventProbe::controlStateChanged(ControlState, ControlState) {
    setupStyle();
}

void EventProbe::themeChanged() {
    setupStyle();
}

} // namespace PandaUI::Gallery
