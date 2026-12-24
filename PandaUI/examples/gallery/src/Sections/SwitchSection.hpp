#pragma once

#include "Demo/DemoComponent.hpp"

#include <memory>

namespace PandaUI::Gallery {

// Switch section: on/off, value changed, disabled.
class SwitchSection final : public DemoComponent {
public:
    SwitchSection();

private:
    void addSubviews() override;
    void setupLayout() override;
    void setupStyle() override;

    std::shared_ptr<PandaUI::Label> m_stateLabel;
};

} // namespace PandaUI::Gallery
