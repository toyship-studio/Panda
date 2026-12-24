#pragma once

#include "Demo/DemoComponent.hpp"

#include <memory>

namespace PandaUI::Gallery {

// ProgressView section: determinate progress (driven by a slider) and indeterminate (animation).
class ProgressViewSection final : public DemoComponent {
public:
    ProgressViewSection();

private:
    void addSubviews() override;
    void setupLayout() override;
    void setupStyle() override;

    std::shared_ptr<PandaUI::ProgressView> m_bar;
    std::shared_ptr<PandaUI::Label> m_valueLabel;
};

} // namespace PandaUI::Gallery
