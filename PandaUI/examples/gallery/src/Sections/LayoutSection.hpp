#pragma once

#include "Demo/DemoComponent.hpp"

#include <memory>

namespace PandaUI::Gallery {

// Layout section: the Flex layout — direction, align/justify, gap/padding, grow, Spacer — and
// the layout chosen for a container (View::setChildLayout): one card by Flex, by conditions and
// by hand.
class LayoutSection final : public DemoComponent {
public:
    LayoutSection();

private:
    void addSubviews() override;
    void setupLayout() override;
    void setupStyle() override;

    std::shared_ptr<PandaUI::Panel> makeBlock(float width, float height) const;
    std::shared_ptr<PandaUI::Panel> makeStrip() const;
    // The layout of the card: 0 — Flex, 1 — by conditions, 2 — by hand.
    void layOutCard(int layout);

    std::shared_ptr<PandaUI::View> m_card;
    std::shared_ptr<PandaUI::View> m_field;
    std::shared_ptr<PandaUI::View> m_actions;
};

} // namespace PandaUI::Gallery
