#pragma once

#include "PandaUI/Core/Appearance.hpp"
#include "PandaUI/Core/Style.hpp"
#include "PandaUI/Elements/Control.hpp"
#include "PandaUI/Elements/Panel.hpp"

#include <functional>
#include <memory>

namespace PandaUI {

// The look of a switch: the track on and off, the knob, their images, the geometry of the pill.
struct SwitchAppearance {
    ThemeColor trackOn = ThemeColor::accent;
    ThemeColor trackOff = ThemeColor::control;
    ThemeColor trackDisabled = ThemeColor::controlPressed;
    ThemeColor knob = ThemeColor::knob;
    ThemeColor knobDisabled = ThemeColor::textDisabled;
    ThemeColor focusBorder = ThemeColor::focusRing; // the only border of the switch: the keyboard focus
    LayerImage trackOnImage;
    LayerImage trackOffImage;
    LayerImage knobImage;
    float hoverShade = 0.14f; // the track lightens by this much under the cursor and in focus
    float pressedShadeOn = 0.06f;
    float pressedShadeOff = 0.10f;
    float trackWidth = 34.f; // the compact pill of the design (inspector)
    float trackHeight = 20.f;
    float knobSize = 16.f;
    float knobInset = 2.f;
    float borderWidth = 1.f;
    Animation animation = Motion::quick; // the knob going to its side
};

class Switch : public Control {
public:
    using ValueChangedCallback = std::function<void(Switch &)>;

    Switch();

    // The look of the switches created from now on (Appearance.hpp).
    static SwitchAppearance &defaultAppearance();
    void setAppearance(const SwitchAppearance &appearance);
    const SwitchAppearance &appearance() const {
        return m_appearance;
    }

    // On or off. Set by the code, the knob is there at once; `animated` — it slides there, as it
    // does under a press (the setOn(_:animated:) of a UISwitch). Neither calls onValueChanged.
    void setOn(bool on);
    void setOn(bool on, bool animated);
    bool isOn() const {
        return isSelected();
    }

    void setOnValueChanged(ValueChangedCallback callback);
    void describeAccessibility(Accessibility &accessibility) const override {
        accessibility.role = "toggle";
        accessibility.value = isOn() ? "on" : "off";
        accessibility.atomic = true;
    }
    void performPrimaryAction() override;

protected:
    void controlStateChanged(ControlState previousState, ControlState currentState) override;
    void themeChanged() override;

private:
    void applyAppearance();
    void updateAppearance();
    float knobSlide() const; // the knob offset off → on

    std::shared_ptr<Panel> m_thumbView;
    ValueChangedCallback m_onValueChanged;
    SwitchAppearance m_appearance;
    bool m_setsAtOnce = false; // setOn(on, false) is being run: the knob does not slide
};

} // namespace PandaUI
