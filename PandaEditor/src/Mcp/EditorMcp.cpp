#include "Mcp/EditorMcp.hpp"

#include "App/EditorLayer.hpp"
#include "Mcp/Tools.hpp"

#include <Foundation/Logger.hpp>
#include <Panda/Base/Version.hpp>

namespace Panda {

namespace {

    const char *INSTRUCTIONS =
        "The Panda editor with a game project open in it. The files of the project are the contract: edit worlds "
        "(.world), materials (.mat), shaders (.hlsl), .Panda/project.json and the scripts (Scripts/<name>/src, in the "
        "language of the project: `status` names it) as text with your own tools, then call `reload` so that the "
        "editor takes them, `screenshot` to look at the result and `logs` to read what the editor said (shader and "
        "import errors are there). `play` runs the game inside the editor, `stop` returns to editing. `status` says "
        "what is open. The editor keeps running between the calls; `restart` starts it again with the same project "
        "when the editor itself was rebuilt or the module set of project.json has changed.";

} // namespace

EditorMcp::EditorMcp(EditorLayer &editor)
    : m_editor(editor)
    , m_server("panda-editor", "Panda Editor", ENGINE_VERSION, INSTRUCTIONS) {
    McpTools::addStatusTools(m_server, editor);
    McpTools::addScreenshotTool(m_server, editor);
    McpTools::addDocumentTools(m_server, editor);
    McpTools::addPlayTools(m_server, editor);
    McpTools::addGameInputTool(m_server, editor);
    McpTools::addViewTools(m_server, editor);
    McpTools::addUiTool(m_server, editor);
    McpTools::addPointerTool(m_server, editor);
    McpTools::addKeyTool(m_server, editor);
    McpTools::addCommandTool(m_server, editor);
    McpTools::addBuildTool(m_server, editor);
    McpTools::addExportTool(m_server, editor);
    McpTools::addProjectTools(m_server, editor, m_afterAnswer);
}

void EditorMcp::update() {
    syncServer();
    m_server.update();
    m_afterAnswer.update(m_server);
}

void EditorMcp::syncServer() {
    int port = 0;
    if (m_editor.launch().mcpPort > 0 && m_editor.launch().mcpPort < 65536) {
        // Asked for on the command line: the server is there whatever is open (the start screen
        // too) — work on the editor itself.
        port = m_editor.launch().mcpPort;
    } else if (m_editor.project().hasOpenedProject()) {
        const ProjectMcpSettings &settings = m_editor.documents().projectSettings().mcp;
        if (settings.enabled && settings.port > 0 && settings.port < 65536) { port = settings.port; }
    }
    // Decided once per change: a port that could not be taken is not tried again every frame.
    if (port == m_port) { return; }
    // The answer on its way leaves first (Reload rereads project.json inside a call).
    if (m_server.isRunning() && m_server.hasUnsentData()) { return; }
    m_port = port;
    m_server.stop();
    if (port == 0) { return; }
    if (m_server.start(static_cast<uint16_t>(port))) {
        LOG_INFO_EDITOR("MCP server: http://127.0.0.1:%d/mcp", port);
    } else {
        LOG_ERROR_EDITOR(
            "MCP server: port %d is taken (another editor with the same port?). Change \"mcp\".\"port\" in "
            ".Panda/project.json and the url in .mcp.json of the project.",
            port
        );
    }
}

} // namespace Panda
