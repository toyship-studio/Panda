#pragma once

#include "Demo/DemoComponent.hpp"

#include <memory>

namespace PandaUI::Gallery {

// Layer section: background, corner radius, border, shadow, opacity, clipping.
class LayerSection final : public DemoComponent {
public:
    LayerSection();

private:
    void addSubviews() override;
    void setupLayout() override;
    void setupStyle() override;

    std::shared_ptr<PandaUI::Panel> makeTile() const;
};

} // namespace PandaUI::Gallery
