#pragma once

#include "PandaUI/Elements/Control.hpp"

#include <functional>

namespace PandaUI {

class Popup;

// Interactive color swatch (the "editable" variation): shows the color and, when pressed,
// opens a ColorPicker in a popup overlay. Editing in the palette updates the color live (the
// UIColorWell of UIKit).
class ColorWell : public Control {
public:
    using ColorChangedCallback = std::function<void(ColorWell &)>;

    ColorWell();
    explicit ColorWell(Color color);
    ~ColorWell() override;
    // The picker of the well gets an Opacity slider (ColorPicker::setSupportsAlpha).
    void setSupportsAlpha(bool supportsAlpha) {
        m_supportsAlpha = supportsAlpha;
    }
    bool supportsAlpha() const {
        return m_supportsAlpha;
    }

    void setSelectedColor(Color color);
    Color getSelectedColor() const {
        return m_color;
    }
    void setOnColorChanged(ColorChangedCallback callback);
    // The color as "#RRGGBBAA".
    void describeAccessibility(Accessibility &accessibility) const override;
    void performPrimaryAction() override;

protected:
    void controlStateChanged(ControlState previous, ControlState current) override;
    void themeChanged() override;
    bool keyDown(KeyEvent &event) override; // Escape closes the picker; Enter/Space opens it (via Control)

private:
    void apply();
    void openPicker();

    Color m_color;
    bool m_supportsAlpha = false;
    ColorChangedCallback m_onColorChanged;
    Popup *m_picker = nullptr; // the open picker (or null) — to avoid opening duplicates in a stack
};

} // namespace PandaUI
