#pragma once

#include "Mcp/Window/Input.hpp"

#include <string>
#include <vector>

namespace Panda::McpTools {

// A gesture of the pointer as a call of `pointer` describes it.
struct Gesture final {
    std::string action = "click";
    PandaUI::Point at;                                            // window points
    PandaUI::Point to;                                            // drag: where it ends
    PandaUI::PointerButton button = PandaUI::PointerButton::Left; // drag, down, up
    bool shift = false;
    bool control = false;
    bool alt = false;
    bool super = false;
    int steps = 0;              // drag: the frames of the movement; scroll: the events of the swipe; 0 — the default
    PandaUI::Point scrollDelta; // scroll
    bool trackpad = false;      // scroll
    float magnification = 0.f;  // pinch
    std::vector<std::string> files; // drop
};

// The gesture as frames of input, with the two at its end in which what it set off (a popover, a
// rebuilt form) is laid out and drawn.
std::vector<InputStep> gestureSteps(const Gesture &gesture);

} // namespace Panda::McpTools
