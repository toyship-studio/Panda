#include "PandaUI/Elements/Color/ColorWell.hpp"
#include <cstdio>
#include <cmath>
#include <algorithm>

#include "PandaUI/Core/KeyboardEvent.hpp"
#include "PandaUI/Core/Theme.hpp"
#include "PandaUI/Elements/Color/ColorPicker.hpp"
#include "PandaUI/Elements/Panel.hpp"
#include "PandaUI/Elements/Popup.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <memory>
#include <utility>

namespace PandaUI {

namespace {
    constexpr float DEFAULT_WIDTH = 40.f;
    constexpr float DEFAULT_HEIGHT = 26.f;
}

ColorWell::ColorWell()
    : ColorWell(Color(0x2E7DFFFF)) {}

ColorWell::ColorWell(Color color)
    : m_color(color)
    , m_onColorChanged(nullptr) {
    setCursor(Cursor::PointingHand);
    layout().setSize({DEFAULT_WIDTH, DEFAULT_HEIGHT});
    layer().setCornerRadius(Radius::sm);
    layer().setBorderWidth(1.f);
    apply();
}

// A well that goes while its picker is open (the form was rebuilt under it) takes the picker
// along: nothing of the well is called afterwards.
ColorWell::~ColorWell() {
    if (m_picker == nullptr) { return; }
    Popup *picker = m_picker;
    m_picker = nullptr;
    if (Context *context = picker->getContext()) { context->removeFocusScope(picker); }
    picker->setOnDismiss(nullptr);
    picker->dismiss();
}

void ColorWell::setSelectedColor(Color color) {
    m_color = color;
    apply();
}

void ColorWell::setOnColorChanged(ColorChangedCallback callback) {
    m_onColorChanged = std::move(callback);
}

void ColorWell::performPrimaryAction() {
    openPicker();
}

void ColorWell::controlStateChanged(ControlState, ControlState) {
    apply();
}

void ColorWell::themeChanged() {
    apply();
}

void ColorWell::apply() {
    const Theme &t = Theme::current();
    // The well shows the color itself: a translucent fill over the dark form reads as a darker color.
    setBackgroundColor(Color(m_color.r, m_color.g, m_color.b, 1.f));
    if (hasState(ControlState::Focused)) {
        layer().setBorderColor(t.focusRing);
    } else if (hasState(ControlState::Hovered) || hasState(ControlState::Highlighted)) {
        layer().setBorderColor(t.borderStrong);
    } else {
        layer().setBorderColor(t.border);
    }
}

void ColorWell::openPicker() {
    Context *context = getContext();
    if (!context || m_picker) { return; } // already open — do not pile up pickers

    // Popover card with a shadow, with a full-fledged ColorPicker inside.
    auto card = std::make_shared<Panel>();
    applyElevation(*card, Elevation::Popover);
    card->layout().setPadding(Spacing::lg);

    auto picker = std::make_shared<ColorPicker>();
    picker->setSupportsAlpha(m_supportsAlpha);
    picker->setSelectedColor(m_color);
    // The picker may outlive the well by a frame (the overlay goes after the frame): a pick that
    // arrives then finds no well.
    std::weak_ptr<View> alive = weak_from_this();
    picker->setOnColorChanged([this, alive](ColorPicker &sender) {
        if (alive.expired()) { return; }
        m_color = sender.getSelectedColor();
        apply();
        sendActions(ControlEvent::ValueChanged);
        if (m_onColorChanged) { m_onColorChanged(*this); }
    });
    card->addSubview(picker);

    auto popup = std::make_shared<Popup>(card, getWorldFrame());
    Popup *p = popup.get();
    m_picker = p;
    popup->setOnDismiss([this, context, p] {
        m_picker = nullptr;
        context->removeFocusScope(p);
    });
    context->addOverlay(popup);
    // Close the picker when the focus has left both the picker and the well itself (Tab, etc.).
    context->addFocusScope(p, this, [p] { p->dismiss(); });
}

bool ColorWell::keyDown(KeyEvent &event) {
    if (event.key == Key::Escape && m_picker) {
        m_picker->dismiss();
        return true;
    }
    return Control::keyDown(event); // Enter/Space → performPrimaryAction → openPicker (guarded against duplicates)
}


void ColorWell::describeAccessibility(Accessibility &accessibility) const {
    auto byte = [](float channel) { return static_cast<unsigned>(std::lround(std::clamp(channel, 0.f, 1.f) * 255.f)); };
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "#%02X%02X%02X%02X", byte(m_color.r), byte(m_color.g), byte(m_color.b), byte(m_color.a));
    accessibility.role = "colorWell";
    accessibility.value = buffer;
    accessibility.atomic = true;
}

} // namespace PandaUI
