#include "Mcp/Answers.hpp"
#include "Mcp/Tools.hpp"

#include "App/EditorLayer.hpp"
#include "Project/System/SystemTools.hpp"
#include "UI/EditorController.hpp"

#include <Foundation/Logger.hpp>

#include <algorithm>
#include <filesystem>

namespace Panda::McpTools {

namespace {

    using Foundation::LogHistory;
    using SaveChangesChoice = SystemTools::SaveChangesChoice;

    Mcp::PendingResult reload(EditorLayer &editor, const Rain::Value &arguments) {
        if (!hasProject(editor)) { return noProject(); }
        const bool discard = Mcp::boolArgument(arguments, "discard", false);
        const uint64_t from = LogHistory::nextSequence();
        // Don't Save of the question about a conflict is "take the version on disk".
        SystemTools::Unattended unattended(discard ? SaveChangesChoice::DontSave : SaveChangesChoice::Cancel);
        // With `discard` the disk wins everywhere: a document with unsaved edits is read again even
        // when its file has not changed.
        if (discard) { editor.documentActions().revertUnsaved(); }
        editor.documentActions().reloadFromDisk();
        Mcp::ToolResult result;
        if (!discard && !unattended.questions().empty()) {
            result.isError = true;
            result.text = "Reload stopped at a conflict: " + unattended.questions().front() +
                          ". `reload` with discard=true takes the version on disk; `save` with overwrite=true keeps "
                          "the version of the editor.\n";
        }
        result.text += logSince(from);
        return Mcp::ready(std::move(result));
    }

    Mcp::PendingResult save(EditorLayer &editor, const Rain::Value &arguments) {
        if (!hasProject(editor)) { return noProject(); }
        const bool overwrite = Mcp::boolArgument(arguments, "overwrite", false);
        const uint64_t from = LogHistory::nextSequence();
        SystemTools::Unattended unattended(overwrite ? SaveChangesChoice::Save : SaveChangesChoice::Cancel);
        const bool saved = editor.documentActions().saveAll();
        Mcp::ToolResult result;
        if (!saved && unattended.questions().empty()) {
            // Nothing was asked: a file could not be written (a full disk, a read-only file).
            result.isError = true;
            result.text = "Not everything was saved: a file could not be written, the log below says why.\n";
        } else if (!saved) {
            result.isError = true;
            result.text = "Not everything was saved: " + unattended.questions().front() +
                          ". A file changed on disk needs `save` with overwrite=true (the version of the editor wins) "
                          "or `reload` with discard=true (the disk wins); a new world that has no file yet is named "
                          "by the user in the editor.\n";
        } else if (unsavedDocuments(editor).empty()) {
            result.text = "Saved.\n";
        }
        result.text += logSince(from);
        return Mcp::ready(std::move(result));
    }

    Mcp::PendingResult focus(EditorLayer &editor, const Rain::Value &arguments) {
        const bool front = Mcp::boolArgument(arguments, "front", true);
        const double until = nowSeconds() + std::clamp(Mcp::numberArgument(arguments, "wait", 1.0), 0.0, 30.0);
        const uint64_t from = LogHistory::nextSequence();
        editor.diskWatch().setInFront(front);
        return [front, until, from]() -> std::optional<Mcp::ToolResult> {
            if (nowSeconds() < until) { return std::nullopt; }
            return textResult(
                std::string(front ? "The editor is in front.\n" : "The editor is behind.\n") + logSince(from)
            );
        };
    }

    Mcp::PendingResult openWorld(EditorLayer &editor, const Rain::Value &arguments) {
        if (!hasProject(editor)) { return noProject(); }
        const std::string name = Mcp::stringArgument(arguments, "path");
        if (name.empty()) { return fail("path is the .world file to open"); }
        const path_t file = inProject(editor, name);
        std::error_code error;
        if (!std::filesystem::is_regular_file(file, error)) { return fail("No such file: " + file.string()); }
        const uint64_t from = LogHistory::nextSequence();
        SystemTools::Unattended unattended;
        // The game plays a copy of the active world: it ends before another world takes that place.
        editor.stop();
        if (editor.documents().openWorld(file) == nullptr) {
            return fail(file.filename().string() + " could not be opened: " + file.string() + "\n" + logSince(from));
        }
        if (editor.controller()) { editor.controller()->showWorldView(); }
        return reply("Opened " + file.filename().string() + ".\n" + logSince(from));
    }

} // namespace

void addDocumentTools(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "reload",
        "Makes the editor take what changed on disk — worlds, assets, shaders, the settings, the script build — now, "
        "whether it is the application in front or not. Call it after editing files of the project. Stops the game if "
        "it plays. A document with unsaved edits in the editor that was also changed on disk is a conflict: the tool "
        "fails and names it. Answers with what the editor logged.",
        R"({"type":"object","properties":{)"
        R"("discard":{"type":"boolean","description":"The disk wins: every unsaved edit made in the editor is dropped and its document is read again from its file, changed on disk or not. Default false."}}})",
        [&editor](const Rain::Value &arguments) { return reload(editor, arguments); },
    });
    server.addTool({
        "focus",
        "Tells the editor that it is the application in front, or behind. In front, the editor takes by itself what "
        "changed on disk — the way `reload` does, but without stopping at a conflict: a document with unsaved edits "
        "is left as it is — within a moment of the change; behind, the changes wait until it comes back. An editor "
        "nobody is at (--unattended) is behind until this tool says otherwise, so a test decides when the user "
        "\"comes back\"; in an editor a person works with, the real window decides and this tool holds only until the "
        "window says otherwise. While the game plays the changes wait for Stop. Answers after `wait` seconds with "
        "what the editor logged meanwhile.",
        R"({"type":"object","properties":{)"
        R"("front":{"type":"boolean","description":"true (the default) — the editor is in front; false — it is behind."},)"
        R"("wait":{"type":"number","description":"Seconds before the answer: the time the editor has to take what waits. Default 1, at most 30."}}})",
        [&editor](const Rain::Value &arguments) { return focus(editor, arguments); },
    });
    server.addTool({
        "save",
        "Saves every unsaved document of the editor (Save All): what the user changed in the editor reaches the "
        "files. A file changed on disk since the editor read it is a conflict: the tool fails and names it.",
        R"({"type":"object","properties":{)"
        R"("overwrite":{"type":"boolean","description":"In a conflict the version of the editor wins and the file on disk is overwritten. Default false."}}})",
        [&editor](const Rain::Value &arguments) { return save(editor, arguments); },
    });
    server.addTool({
        "open_world",
        "Opens a world file of the project in a tab of the editor and makes it the document in front: the one the "
        "viewports and the Hierarchy show and Play runs. A world placed in other worlds (a lamp, a tree) opens the "
        "same way. Stops the game if it plays.",
        R"({"type":"object","properties":{)"
        R"("path":{"type":"string","description":"The .world file: relative to the project folder (Assets/world.world, Assets/Parts/Lamp.world) or absolute."}},)"
        R"("required":["path"]})",
        [&editor](const Rain::Value &arguments) { return openWorld(editor, arguments); },
    });
}

} // namespace Panda::McpTools
