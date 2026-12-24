#pragma once

#include "PandaUI/Core/Appearance.hpp"
#include "PandaUI/Elements/Control.hpp"
#include "PandaUI/Elements/Label.hpp"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace PandaUI {

// Semantic button style: a preset of the appearance (Button::defaultAppearance(style)).
enum class ButtonStyle {
    Neutral,       // neutral (secondary) button
    Accent,        // accent (primary action) — solid fill
    AccentOutline, // outline-primary: soft accent backing + accent text (Add Component / New)
    Link,          // text link button: no background or border, accent text (hover — lighter)
    Destructive,   // dangerous primary action (deletion): solid fill with the danger color
};

// Button size: font size + padding as a single value (Button::defaultMetrics(size)). The button
// height is determined by its content — there is no need to fix it from outside (layout().setHeight):
// padding that does not fit into the given height squashes the title box.
enum class ButtonSize {
    Regular, // dialogs, forms, main flow: font size 16, height 28
    Small,   // inspector rows and dense panels: font size 14, height 22
};

// The look of a button: the plate and the title color in each state, the font, the geometry. The
// presets of the editor are the defaults; a game replaces the plates with nine-slice images, the
// font with its own, the radius with its shape.
struct ButtonAppearance {
    struct State {
        LayerStyle layer;
        ThemeColor titleColor = ThemeColor::textPrimary;
    };
    // The states of a control (ControlState) a button has a look for. focused: the keyboard focus
    // without the cursor.
    State normal, hovered, highlighted, focused, disabled;

    Font font = Font(16.f);
    EdgeInsets padding = EdgeInsets(5.f, Spacing::lg, 5.f, Spacing::lg);
    float minHeight = 28.f;
    CornerRadii cornerRadius = CornerRadii(Radius::sm);
    float borderWidth = 1.f;
    TextShadow titleShadow;
    TextOutline titleOutline;
};

// The metrics of a ButtonSize: applied over the appearance of the style.
struct ButtonMetrics {
    float fontSize = 16.f;
    EdgeInsets padding = EdgeInsets(5.f, Spacing::lg, 5.f, Spacing::lg);
    float minHeight = 28.f;
};

class Button : public Control {
public:
    using ClickCallback = std::function<void(Button &)>;

    Button();
    explicit Button(std::string title);

    // The look of the buttons of a style created from now on, and the metrics of a size
    // (Appearance.hpp). setStyle takes the appearance of the style, setButtonSize lays the metrics over it.
    static ButtonAppearance &defaultAppearance(ButtonStyle style);
    static ButtonMetrics &defaultMetrics(ButtonSize size);
    void setAppearance(const ButtonAppearance &appearance); // this button only, as given
    const ButtonAppearance &appearance() const {
        return m_appearance;
    }

    // The title, for a state of the button (the setTitle(_:for:) of a UIButton). The title of
    // ControlState::Normal is the one of every state that has none of its own; an empty title
    // takes the own one of a state away.
    void setTitle(std::string title, ControlState state = ControlState::Normal);
    // What a state shows: its own title, or the normal one.
    const std::string &getTitle(ControlState state = ControlState::Normal) const;
    // What the button shows now.
    const std::string &getCurrentTitle() const {
        return m_titleLabel->getText();
    }
    // The color of the title in a state. The color of ControlState::Normal is given to every
    // state — the hovered, the highlighted, the focused and the disabled one get their own after it.
    void setTitleColor(ThemeColor color, ControlState state = ControlState::Normal);
    const ThemeColor &getTitleColor(ControlState state = ControlState::Normal) const;

    void setStyle(ButtonStyle style);
    ButtonStyle getStyle() const {
        return m_style;
    }
    // How big the button is: the metrics of the size (the buttonSize of a UIButton.Configuration).
    void setButtonSize(ButtonSize size);
    ButtonSize getButtonSize() const {
        return m_size;
    }
    void setOnClick(ClickCallback callback);
    void setFont(Font font); // family + style + size in a single setter (UIKit-style)
    const Font &getFont() const {
        return m_titleLabel->getFont();
    }
    void setNumberOfLines(int numberOfLines); // of the title: 1 unless set, 0 — as many as it takes
    int getNumberOfLines() const {
        return m_titleLabel->getNumberOfLines();
    }
    std::shared_ptr<Label> getTitleLabel() const {
        return m_titleLabel;
    }

    void describeAccessibility(Accessibility &accessibility) const override;
    void performPrimaryAction() override;

protected:
    void controlStateChanged(ControlState previousState, ControlState currentState) override;
    void themeChanged() override;

private:
    const ButtonAppearance::State &currentState() const;
    const std::string &titleOfNow() const;
    void applyMetrics();    // the size over the appearance
    void applyAppearance(); // geometry, font, decorations; then the state colors
    void updateAppearance(); // the plate and the title color of the current state

    std::string m_title;                                             // of ControlState::Normal
    std::vector<std::pair<ControlState, std::string>> m_stateTitles; // of the states that have their own
    std::shared_ptr<Label> m_titleLabel;
    ClickCallback m_onClick;
    ButtonStyle m_style;
    ButtonSize m_size;
    ButtonAppearance m_appearance;
};

} // namespace PandaUI
