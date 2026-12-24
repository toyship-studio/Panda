#include "Sections/SwitchSection.hpp"

#include "Demo/DemoExample.hpp"
#include "Demo/DemoStyle.hpp"
#include "Demo/PageHeader.hpp"

#include <memory>

namespace PandaUI::Gallery {

SwitchSection::SwitchSection() {
    addSubviews();
    setupLayout();
    setupStyle();
}

void SwitchSection::addSubviews() {
    addSubview(
        std::make_shared<PageHeader>(
            "Switch", "A boolean control (the UISwitch of UIKit) on top of ControlState::Selected."
        )
    );

    {
        auto example = std::make_shared<DemoExample>("Value", "Switch::setOnValueChanged.");
        auto toggle = std::make_shared<Switch>();
        m_stateLabel = std::make_shared<Label>("Off");
        m_stateLabel->setFont(Font(Style::BodyFont));
        m_stateLabel->setTextRole(TextRole::Secondary);
        toggle->setOnValueChanged([this](Switch &sender) {
            if (m_stateLabel) { m_stateLabel->setText(sender.isOn() ? "On" : "Off"); }
        });
        example->addContent(toggle);
        example->addContent(m_stateLabel);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>("Initially on", "Switch::setOn(true).");
        auto toggle = std::make_shared<Switch>();
        toggle->setOn(true);
        example->addContent(toggle);
        addSubview(example);
    }
    {
        auto example = std::make_shared<DemoExample>("Disabled", "setEnabled(false).");
        auto off = std::make_shared<Switch>();
        off->setEnabled(false);
        auto on = std::make_shared<Switch>();
        on->setOn(true);
        on->setEnabled(false);
        example->addContent(off);
        example->addContent(on);
        addSubview(example);
    }
}

void SwitchSection::setupLayout() {
    layout().setFlexDirection(FlexDirection::Column);
    layout().setGap(Style::PageGap);
}

void SwitchSection::setupStyle() {
    setBackgroundColor(Color(0x00000000));
}

} // namespace PandaUI::Gallery
