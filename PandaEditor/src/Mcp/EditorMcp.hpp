#pragma once

#include "Mcp/AfterAnswer.hpp"

#include <Panda/Mcp/McpServer.hpp>

#include <cstdint>

namespace Panda {

class EditorLayer;

// The MCP server of the editor (Panda/Mcp/McpServer.hpp; PandaSDK/docs/reference/mcp.md): how an
// AI agent that works in the project folder sees the result of its work and drives the editor.
//
// The server is thin on purpose. The files of the project are the contract (context/vision.md):
// the agent edits worlds, materials, shaders, settings and scripts as text, with its own tools.
// What it cannot do with files is the editor's part, and only that is here — to look (a
// screenshot of a viewport), to read what the editor said (the log), to make the editor take the
// files (Reload, Save), to run the game (Play, Stop), to place the editor camera, to restart. The
// screenshot of the whole window shows the agent the editor itself, when the editor is its work,
// and `pointer` and `key` let it use what it sees as the user would: press a button, drag a
// label, type into a field — the input goes into the UI of the editor where the mouse and the
// keyboard of the user go. `ui` is the same window as elements instead of pixels — what every
// control is, shows and holds (PandaUI/Runtime/AccessibilityTree.hpp) — and `pointer` and `key`
// take the path of an element in place of a point: a UI test of the editor is written with
// these three.
// There are no tools that edit a world or an asset: that would be a second way to do what a text
// file already does.
//
// A tool acts as the user does, through the same functions of EditorLayer, at the start of a
// frame. Nobody is at the screen while it runs: a native dialog is not shown
// (SystemTools::Unattended) — the tool fails and says what the editor wanted to ask.
//
// The tools are in Mcp/Tools, a file for each group (Mcp/Tools.hpp lists them); here is the life of
// the server. It follows the "mcp" section of the open project (ProjectMcpSettings): it listens
// while a project with the section on is open, on the port of the section.
class EditorMcp final {
public:
    explicit EditorMcp(EditorLayer &editor);
    EditorMcp(const EditorMcp &) = delete;
    EditorMcp &operator=(const EditorMcp &) = delete;

    // Once a frame, before the frame of the editor is built.
    void update();
    uint64_t handledRequests() const { // of the server (Mcp::Server::handledRequests)
        return m_server.handledRequests();
    }

private:
    void syncServer(); // the server follows the project and its "mcp" section

    EditorLayer &m_editor;
    McpTools::AfterAnswer m_afterAnswer; // restart, quit, another project
    Mcp::Server m_server;
    int m_port = 0; // the port the server was last asked to listen on; 0 — off
};

} // namespace Panda
