#include "PandaUI/Elements/Button.hpp"

#include "PandaUI/Core/Theme.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

namespace PandaUI {

namespace {

    // The presets of the editor (the design): the plate per state and the title color.
    ButtonAppearance makeDefaultAppearance(ButtonStyle style) {
        const Color transparent(0.f, 0.f, 0.f, 0.f);
        ButtonAppearance a;
        switch (style) {
            case ButtonStyle::Accent:
                a.normal = {LayerStyle(ThemeColor::accent), ThemeColor::onAccent};
                a.hovered = {LayerStyle(ThemeColor::accentHover), ThemeColor::onAccent};
                a.highlighted = {LayerStyle(ThemeColor::accentPressed), ThemeColor::onAccent};
                a.focused = {LayerStyle(ThemeColor::accent), ThemeColor::onAccent};
                a.disabled = {LayerStyle(ThemeColor::controlPressed), ThemeColor::onAccent};
                break;
            case ButtonStyle::AccentOutline:
                // The backing is constant; the feedback goes through the border.
                a.normal = {
                    LayerStyle(ThemeColor::accentMutedSurface, ThemeColor::accentMutedBorder), ThemeColor::accentText
                };
                a.hovered = {LayerStyle(ThemeColor::accentMutedSurface, ThemeColor::accent), ThemeColor::accentText};
                a.highlighted = a.hovered;
                a.focused = a.hovered;
                a.disabled = {LayerStyle(ThemeColor::controlPressed, ThemeColor::border), ThemeColor::accentText};
                break;
            case ButtonStyle::Link:
                // Flat: no plate at all, the feedback is the text color.
                a.normal = {LayerStyle(transparent), ThemeColor::accent};
                a.hovered = {LayerStyle(transparent), ThemeColor::accentHover};
                a.highlighted = a.hovered;
                a.focused = a.hovered;
                a.disabled = {LayerStyle(transparent), ThemeColor::textMuted};
                break;
            case ButtonStyle::Destructive:
                a.normal = {LayerStyle(ThemeColor::danger), ThemeColor::onAccent};
                a.hovered = {LayerStyle(ThemeColor::danger.withShade(0.18f)), ThemeColor::onAccent};
                a.highlighted = {LayerStyle(ThemeColor::danger.withShade(-0.18f)), ThemeColor::onAccent};
                a.focused = {LayerStyle(ThemeColor::danger), ThemeColor::onAccent};
                a.disabled = {LayerStyle(ThemeColor::controlPressed), ThemeColor::onAccent};
                break;
            case ButtonStyle::Neutral:
            default:
                a.normal = {LayerStyle(ThemeColor::control, ThemeColor::border), ThemeColor::textPrimary};
                a.hovered = {LayerStyle(ThemeColor::controlHover, ThemeColor::borderStrong), ThemeColor::textPrimary};
                a.highlighted = {
                    LayerStyle(ThemeColor::controlPressed, ThemeColor::borderStrong), ThemeColor::textPrimary
                };
                a.focused = {LayerStyle(ThemeColor::control, ThemeColor::borderStrong), ThemeColor::textPrimary};
                a.disabled = {LayerStyle(ThemeColor::controlPressed, ThemeColor::border), ThemeColor::textPrimary};
                break;
        }
        return a;
    }

    // The look an appearance has for one state of a control; null — it has none for it (a state
    // made of several flags, the selected one).
    template<typename Appearance>
    auto stateOf(Appearance &appearance, ControlState state) -> decltype(&appearance.normal) {
        switch (state) {
            case ControlState::Normal: return &appearance.normal;
            case ControlState::Hovered: return &appearance.hovered;
            case ControlState::Highlighted: return &appearance.highlighted;
            case ControlState::Focused: return &appearance.focused;
            case ControlState::Disabled: return &appearance.disabled;
            default: return nullptr;
        }
    }

} // namespace

ButtonAppearance &Button::defaultAppearance(ButtonStyle style) {
    static std::array<ButtonAppearance, 5> appearances = {
        makeDefaultAppearance(ButtonStyle::Neutral),       makeDefaultAppearance(ButtonStyle::Accent),
        makeDefaultAppearance(ButtonStyle::AccentOutline), makeDefaultAppearance(ButtonStyle::Link),
        makeDefaultAppearance(ButtonStyle::Destructive),
    };
    const size_t index = static_cast<size_t>(style);
    return appearances[index < appearances.size() ? index : 0];
}

ButtonMetrics &Button::defaultMetrics(ButtonSize size) {
    // The heights of GPUI's buttons: 28 for the regular one (Medium), 22 for the small one (Default).
    static std::array<ButtonMetrics, 2> metrics = {
        ButtonMetrics{16.f, EdgeInsets(5.f, Spacing::lg, 5.f, Spacing::lg), 28.f},
        ButtonMetrics{14.f, EdgeInsets(Spacing::xs, Spacing::md, Spacing::xs, Spacing::md), 22.f},
    };
    return metrics[size == ButtonSize::Small ? 1 : 0];
}

Button::Button()
    : Button("") {}

Button::Button(std::string title)
    : m_title(std::move(title))
    , m_titleLabel(std::make_shared<Label>(m_title))
    , m_onClick(nullptr)
    , m_style(ButtonStyle::Neutral)
    , m_size(ButtonSize::Regular)
    , m_appearance(defaultAppearance(ButtonStyle::Neutral)) {
    setCursor(Cursor::PointingHand);
    // No shadow: by design only floating layers (popovers/dialogs) have shadows; buttons are flat.
    layout().setFlexDirection(FlexDirection::Row);
    layout().setAlignItems(Align::Center);
    layout().setJustifyContent(Justify::Center);

    m_titleLabel->setNumberOfLines(1);
    m_titleLabel->setUserInteractionEnabled(false);
    m_titleLabel->layout().setFlexShrink(1.f);
    addSubview(m_titleLabel);

    applyMetrics();
    applyAppearance();
}

void Button::setAppearance(const ButtonAppearance &appearance) {
    m_appearance = appearance;
    applyAppearance();
}

void Button::setStyle(ButtonStyle style) {
    if (m_style == style) { return; }
    m_style = style;
    m_appearance = defaultAppearance(style);
    applyMetrics();
    applyAppearance();
}

void Button::setButtonSize(ButtonSize size) {
    if (m_size == size) { return; }
    m_size = size;
    applyMetrics();
    applyAppearance();
}

void Button::applyMetrics() {
    const ButtonMetrics &metrics = defaultMetrics(m_size);
    m_appearance.font = m_appearance.font.withSize(metrics.fontSize);
    m_appearance.padding = metrics.padding;
    m_appearance.minHeight = metrics.minHeight;
}

void Button::applyAppearance() {
    m_titleLabel->setFont(m_appearance.font);
    m_titleLabel->setTextShadow(m_appearance.titleShadow);
    m_titleLabel->setTextOutline(m_appearance.titleOutline);
    layout().setPadding(Edge::Top, m_appearance.padding.top);
    layout().setPadding(Edge::Left, m_appearance.padding.left);
    layout().setPadding(Edge::Right, m_appearance.padding.right);
    layout().setPadding(Edge::Bottom, m_appearance.padding.bottom);
    layout().setMinHeight(Length::points(m_appearance.minHeight));
    layer().setCornerRadii(m_appearance.cornerRadius);
    layer().setBorderWidth(m_appearance.borderWidth);
    updateAppearance();
}

void Button::setTitle(std::string title, ControlState state) {
    if (state == ControlState::Normal) {
        m_title = std::move(title);
    } else {
        const auto found = std::find_if(m_stateTitles.begin(), m_stateTitles.end(), [state](const auto &entry) {
            return entry.first == state;
        });
        if (title.empty()) {
            if (found != m_stateTitles.end()) { m_stateTitles.erase(found); }
        } else if (found != m_stateTitles.end()) {
            found->second = std::move(title);
        } else {
            m_stateTitles.emplace_back(state, std::move(title));
        }
    }
    m_titleLabel->setText(titleOfNow());
}

const std::string &Button::getTitle(ControlState state) const {
    for (const auto &entry : m_stateTitles) {
        if (entry.first == state) { return entry.second; }
    }
    return m_title;
}

// The title of the state the button is in: of exactly that state, or of the strongest of its
// flags that has one, or the normal one.
const std::string &Button::titleOfNow() const {
    if (m_stateTitles.empty()) { return m_title; }
    const ControlState now = getState();
    for (const auto &entry : m_stateTitles) {
        if (entry.first == now) { return entry.second; }
    }
    for (ControlState flag :
         {ControlState::Disabled,
          ControlState::Highlighted,
          ControlState::Selected,
          ControlState::Focused,
          ControlState::Hovered}) {
        if (!hasState(flag)) { continue; }
        for (const auto &entry : m_stateTitles) {
            if (entry.first == flag) { return entry.second; }
        }
    }
    return m_title;
}

void Button::setTitleColor(ThemeColor color, ControlState state) {
    if (state == ControlState::Normal) {
        for (ButtonAppearance::State *each :
             {&m_appearance.normal,
              &m_appearance.hovered,
              &m_appearance.highlighted,
              &m_appearance.focused,
              &m_appearance.disabled}) {
            each->titleColor = color;
        }
    } else if (ButtonAppearance::State *own = stateOf(m_appearance, state)) {
        own->titleColor = color;
    }
    updateAppearance();
}

const ThemeColor &Button::getTitleColor(ControlState state) const {
    const ButtonAppearance::State *own = stateOf(m_appearance, state);
    return (own != nullptr ? own : &m_appearance.normal)->titleColor;
}

void Button::setOnClick(ClickCallback callback) {
    m_onClick = std::move(callback);
}

void Button::describeAccessibility(Accessibility &accessibility) const {
    accessibility.role = "button";
    // A button without a title goes by what its tooltip says it does.
    accessibility.label = getCurrentTitle().empty() ? getTooltip() : getCurrentTitle();
    accessibility.selected = isSelected();
    accessibility.atomic = true;
}

void Button::setFont(Font font) {
    m_appearance.font = font;
    m_titleLabel->setFont(font);
}

void Button::setNumberOfLines(int numberOfLines) {
    m_titleLabel->setNumberOfLines(numberOfLines);
}

void Button::performPrimaryAction() {
    Control::performPrimaryAction();
    if (m_onClick) { m_onClick(*this); }
}

void Button::controlStateChanged(ControlState, ControlState) {
    updateAppearance();
}

void Button::themeChanged() {
    updateAppearance(); // the tokens resolve at draw; the plate of the state is set again anyway
}

const ButtonAppearance::State &Button::currentState() const {
    if (hasState(ControlState::Disabled)) { return m_appearance.disabled; }
    if (hasState(ControlState::Highlighted)) { return m_appearance.highlighted; }
    if (hasState(ControlState::Hovered)) { return m_appearance.hovered; }
    if (hasState(ControlState::Focused)) { return m_appearance.focused; }
    return m_appearance.normal;
}

void Button::updateAppearance() {
    const ButtonAppearance::State &state = currentState();
    state.layer.applyTo(layer());
    m_titleLabel->setTextColor(state.titleColor);
    if (!m_stateTitles.empty()) { m_titleLabel->setText(titleOfNow()); }
}

} // namespace PandaUI
