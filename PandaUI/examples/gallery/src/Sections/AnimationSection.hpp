#pragma once

#include "Demo/DemoComponent.hpp"

#include <memory>

namespace PandaUI::Gallery {

// Animation section: changes made inside View::animate — a stack whose rows come, go and change
// places, views that come and go by their Transition, the offset and the opacity on a curve.
class AnimationSection final : public DemoComponent {
public:
    AnimationSection();

private:
    void addSubviews() override;
    void setupLayout() override;
    void setupStyle() override;

    void addStackExample();
    void addTransitionExample();
    void addCurveExample();
    void movePuck(const PandaUI::Animation &animation);

    std::shared_ptr<PandaUI::StackView> m_rows;
    int m_rowsMade = 0;

    std::shared_ptr<PandaUI::View> m_fading;
    std::shared_ptr<PandaUI::View> m_moving;
    std::shared_ptr<PandaUI::View> m_flowing;
    bool m_shown = true;

    std::shared_ptr<PandaUI::Panel> m_puck;
    bool m_puckAtEnd = false;
};

} // namespace PandaUI::Gallery
