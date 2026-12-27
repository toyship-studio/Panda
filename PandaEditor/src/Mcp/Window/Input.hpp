#pragma once

#include <Panda/Mcp/McpServer.hpp>
#include <PandaUI/Core/Base.hpp>
#include <PandaUI/Core/Event.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace Fern {
class Window;
}

namespace PandaUI {
class Context;
}

namespace Panda {
class EditorLayer;
}

// Input made in place of the user: it goes into the UI of the editor where the mouse and the
// keyboard of the user go.
namespace Panda::McpTools {

// One frame of input.
struct InputStep final {
    enum class Kind { Move, Down, Up, Scroll, KeyDown, KeyUp, Text, Drop, Idle };
    Kind kind = Kind::Idle;
    PandaUI::Point position;                                      // Move, Down, Up, Scroll (window points)
    PandaUI::Point delta;                                         // Scroll
    bool trackpad = false;                                        // Scroll: a two-finger swipe, not a wheel
    float magnification = 0.f;                                    // Scroll: a pinch of the trackpad
    PandaUI::PointerButton button = PandaUI::PointerButton::Left; // Down, Up
    PandaUI::Key key = PandaUI::Key::Unknown;                     // KeyDown, KeyUp
    uint32_t codepoint = 0;                                       // Text
    bool shift = false;
    bool control = false;
    bool alt = false;
    bool super = false;
    bool newClick = false;          // Down: not the second click of a double click
    std::vector<std::string> files; // Drop: the paths dropped from the file manager
};

// The window in front: the second one (Settings, Export Game) while it is open, else the main one.
PandaUI::Context &inputContext(EditorLayer &editor);
Fern::Window *inputWindow(EditorLayer &editor);

// Plays the steps, one a frame, and answers with what is under the pointer then: the elements from
// the innermost out, the cursor, the element in focus.
Mcp::PendingResult playInput(EditorLayer &editor, std::vector<InputStep> steps);

} // namespace Panda::McpTools
