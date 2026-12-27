#include "Mcp/Window/Gesture.hpp"

#include <algorithm>

namespace Panda::McpTools {

std::vector<InputStep> gestureSteps(const Gesture &gesture) {
    std::vector<InputStep> steps;
    const auto add = [&](InputStep::Kind kind, PandaUI::Point position) -> InputStep & {
        InputStep &step = steps.emplace_back();
        step.kind = kind;
        step.position = position;
        step.shift = gesture.shift;
        step.control = gesture.control;
        step.alt = gesture.alt;
        step.super = gesture.super;
        return step;
    };
    const auto press = [&](PandaUI::PointerButton button, bool newClick) {
        InputStep &down = add(InputStep::Kind::Down, gesture.at);
        down.button = button;
        down.newClick = newClick;
    };
    const auto release = [&](PandaUI::PointerButton button, PandaUI::Point position) {
        add(InputStep::Kind::Up, position).button = button;
    };

    // The pointer arrives first: the hover of a frame is what the press of the next one meets.
    // `move` is this step alone.
    add(InputStep::Kind::Move, gesture.at);
    const std::string &action = gesture.action;
    if (action == "click" || action == "doubleClick") {
        press(PandaUI::PointerButton::Left, true);
        release(PandaUI::PointerButton::Left, gesture.at);
        if (action == "doubleClick") {
            press(PandaUI::PointerButton::Left, false);
            release(PandaUI::PointerButton::Left, gesture.at);
        }
    } else if (action == "rightClick") {
        press(PandaUI::PointerButton::Right, true);
        release(PandaUI::PointerButton::Right, gesture.at);
    } else if (action == "down") {
        press(gesture.button, true);
    } else if (action == "up") {
        release(gesture.button, gesture.at);
    } else if (action == "drag") {
        press(gesture.button, true);
        const int count = std::clamp(gesture.steps > 0 ? gesture.steps : 8, 1, 240);
        for (int i = 1; i <= count; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(count);
            add(InputStep::Kind::Move,
                PandaUI::Point(
                    gesture.at.x + (gesture.to.x - gesture.at.x) * t, gesture.at.y + (gesture.to.y - gesture.at.y) * t
                ));
        }
        // The pointer rests over the place of the drop for a frame: what lies there has answered
        // whether it takes the drop before the button goes up.
        add(InputStep::Kind::Move, gesture.to);
        release(gesture.button, gesture.to);
    } else if (action == "scroll") {
        // A swipe is many events in a row, a frame apart: `steps` of them, each by dx, dy.
        const int count = std::clamp(gesture.steps > 0 ? gesture.steps : 1, 1, 240);
        for (int i = 0; i < count; ++i) {
            InputStep &scroll = add(InputStep::Kind::Scroll, gesture.at);
            scroll.delta = gesture.scrollDelta;
            scroll.trackpad = gesture.trackpad;
        }
    } else if (action == "pinch") {
        InputStep &pinch = add(InputStep::Kind::Scroll, gesture.at);
        pinch.trackpad = true;
        pinch.magnification = gesture.magnification;
    } else if (action == "drop") {
        add(InputStep::Kind::Drop, gesture.at).files = gesture.files;
    }
    add(InputStep::Kind::Idle, gesture.at);
    add(InputStep::Kind::Idle, gesture.at);
    return steps;
}

} // namespace Panda::McpTools
