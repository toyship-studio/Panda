#pragma once

#include "Mcp/Window/Input.hpp"

#include <functional>
#include <string>
#include <vector>

namespace Panda::McpTools {

constexpr double TARGET_WAIT_SECONDS = 2.0; // how long a tool waits for the element a path names

// A place a gesture goes to, named by the path of an element (PandaUI/Runtime/AccessibilityTree.hpp).
struct Target final {
    std::string path;
    PandaUI::Point at = PandaUI::Point(0.5f, 0.5f); // where in the element, in shares of its size
    bool takesPress = true;                         // the press of the gesture lands here: nothing may lie over it
};

// Waits for the elements (at most `wait` seconds), then plays what `steps` makes of their points in
// the window. An element is looked for anew every frame until it stands still where a press
// reaches it: the form it is in may be on its way — rebuilt by the last call, scrolled, opening.
// An element that never does fails the call with what is in the way.
Mcp::PendingResult playAtTargets(
    EditorLayer &editor,
    std::vector<Target> targets,
    double wait,
    std::function<std::vector<InputStep>(const std::vector<PandaUI::Point> &)> steps
);

} // namespace Panda::McpTools
