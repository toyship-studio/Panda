#pragma once

#include <Panda/Mcp/McpServer.hpp>

namespace Panda {
class EditorLayer;
}

namespace Panda::McpTools {

// Plays the built game by itself (a check run: Panda/Runtime/CheckRun.hpp) and answers with how it
// ended, the last lines of its log and the picture of its last frame.
Mcp::PendingResult runBuiltGame(EditorLayer &editor, const Rain::Value &arguments);

} // namespace Panda::McpTools
