#pragma once

#include "Viewport/EditorViewports.hpp" // ViewportKind

#include <Foundation/Logger.hpp>
#include <Panda/Mcp/McpServer.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace Panda {
class EditorLayer;
}

// What the tools make their answers of.
namespace Panda::McpTools {

// The answer of a tool that is done in the frame it was called in: it did what it says, or it did
// not and the text says why.
Mcp::PendingResult reply(std::string text);
Mcp::PendingResult fail(std::string why);
Mcp::ToolResult textResult(std::string text); // the same as `reply` for a tool that took more frames

bool hasProject(EditorLayer &editor);
Mcp::PendingResult noProject();                                 // fails: the tool needs an open project
path_t inProject(EditorLayer &editor, const std::string &file); // relative to the project folder, or absolute

// The documents with edits their files do not have.
std::vector<std::string> unsavedDocuments(EditorLayer &editor);
// Why a tool that closes the documents does not go on: some are unsaved, and the call does not say
// `discard`. Empty — it may.
std::string unsavedProblem(EditorLayer &editor, const Rain::Value &arguments);

// What the editor logged since `from` (LogHistory::nextSequence): the tail of the answer of a tool
// that changed something.
std::string logSince(uint64_t from);
void appendLines(std::string &text, const std::vector<Foundation::LogRecord> &lines);

double nowSeconds();
double cut(double value); // a number an agent reads: the decimals beyond the third go (cut, not rounded)
Rain::Value vectorValue(glm::vec3 value);
Rain::Value cameraValue(EditorLayer &editor); // where the editor camera is and looks
const char *viewName(ViewportKind view);      // "world", "game": as the switch of the toolbar names them

} // namespace Panda::McpTools
