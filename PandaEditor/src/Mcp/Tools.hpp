#pragma once

namespace Panda {
class EditorLayer;
}
namespace Panda::Mcp {
class Server;
}

// The tools of the MCP server of the editor, a file in Mcp/Tools for each group: the code, then
// what an agent reads of it — the name, the text, the arguments. A tool whose work takes more than
// the frame it was called in answers later (Mcp::PendingResult).
namespace Panda::McpTools {

class AfterAnswer;

void addStatusTools(Mcp::Server &server, EditorLayer &editor); // status, logs
void addScreenshotTool(Mcp::Server &server, EditorLayer &editor);
void addDocumentTools(Mcp::Server &server, EditorLayer &editor); // reload, focus, save, open_world
void addPlayTools(Mcp::Server &server, EditorLayer &editor);     // play, stop
void addGameInputTool(Mcp::Server &server, EditorLayer &editor);
void addViewTools(Mcp::Server &server, EditorLayer &editor); // camera, show
void addUiTool(Mcp::Server &server, EditorLayer &editor);
void addPointerTool(Mcp::Server &server, EditorLayer &editor);
void addKeyTool(Mcp::Server &server, EditorLayer &editor);
void addCommandTool(Mcp::Server &server, EditorLayer &editor);
void addBuildTool(Mcp::Server &server, EditorLayer &editor);
void addExportTool(Mcp::Server &server, EditorLayer &editor);
// open_project, create_project, restart, quit
void addProjectTools(Mcp::Server &server, EditorLayer &editor, AfterAnswer &afterAnswer);

} // namespace Panda::McpTools
