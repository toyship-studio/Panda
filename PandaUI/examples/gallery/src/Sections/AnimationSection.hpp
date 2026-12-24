#pragma once

#include "Demo/DemoComponent.hpp"

#include <memory>

namespace PandaUI::Gallery {

// Animation section: changes made inside animate() — a stack whose rows come, go and change
// places, views that come and go by their Transition, the offset and the opacity on a curve, a
// view scaled and turned, colors and values of a view's own, and what follows a change: its
// completion, and a change that repeats.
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
    void addTransformExample();
    void addValueExample();
    void addSequenceExample();
    void movePuck(const PandaUI::Animation &animation);
    void shake(int left);

    std::shared_ptr<PandaUI::StackView> m_rows;
    int m_rowsMade = 0;

    std::shared_ptr<PandaUI::View> m_fading;
    std::shared_ptr<PandaUI::View> m_moving;
    std::shared_ptr<PandaUI::View> m_flowing;
    std::shared_ptr<PandaUI::View> m_growing;
    std::shared_ptr<PandaUI::View> m_sliding;
    bool m_shown = true;

    std::shared_ptr<PandaUI::Panel> m_puck;
    bool m_puckAtEnd = false;

    std::shared_ptr<PandaUI::Panel> m_card;
    std::shared_ptr<PandaUI::Label> m_pressed;
    int m_pressCount = 0;
    bool m_cardLarge = false;
    bool m_cardAtCorner = false;

    std::shared_ptr<PandaUI::Panel> m_swatch;
    std::shared_ptr<PandaUI::ProgressView> m_bar;
    bool m_swatchWarm = false;
    int m_barStep = 0;

    std::shared_ptr<PandaUI::Panel> m_shaker;
    std::shared_ptr<PandaUI::Panel> m_pulse;
    std::shared_ptr<PandaUI::Label> m_finished;
    int m_finishedCount = 0;
    bool m_pulsing = false;
};

} // namespace PandaUI::Gallery
