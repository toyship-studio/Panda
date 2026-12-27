#include "Mcp/Answers.hpp"
#include "Mcp/Tools.hpp"

#include "App/EditorLayer.hpp"
#include "Project/System/SystemTools.hpp"

#include <Foundation/Logger.hpp>

namespace Panda::McpTools {

namespace {

    using Foundation::LogHistory;

    Mcp::PendingResult play(EditorLayer &editor, const Rain::Value &arguments) {
        if (!hasProject(editor)) { return noProject(); }
        if (editor.isPlaying()) { return reply("The game is playing already."); }
        const std::string where = Mcp::stringArgument(arguments, "from", "world");
        if (where != "world" && where != "startWorld") {
            return fail("Unknown from: " + where + " (world, startWorld)");
        }
        const PlayFrom playFrom = where == "startWorld" ? PlayFrom::StartWorld : PlayFrom::World;
        if (!editor.hasWorld()) { return fail("No world is open: the game is shown in a world tab (open_world)."); }
        if (playFrom == PlayFrom::StartWorld) {
            if (const std::string problem = editor.startWorldProblem(); !problem.empty()) { return fail(problem); }
        }
        const uint64_t from = LogHistory::nextSequence();
        SystemTools::Unattended unattended;
        // The scripts are not built, or changed since: the answer waits for the build and the start.
        if (editor.buildBeforePlay(/*ask*/ false, playFrom)) {
            return [&editor, from]() -> std::optional<Mcp::ToolResult> {
                if (editor.isPlaying()) { return textResult("Built the scripts, playing.\n" + logSince(from)); }
                if (editor.isWaitingToPlay()) { return std::nullopt; }
                return Mcp::ToolResult::error(
                    "The scripts did not build, so the game did not start.\n" + logSince(from)
                );
            };
        }
        editor.play(playFrom);
        if (!editor.isPlaying()) { return fail("The game did not start.\n" + logSince(from)); }
        return reply("Playing.\n" + logSince(from));
    }

    Mcp::PendingResult stop(EditorLayer &editor) {
        if (!hasProject(editor)) { return noProject(); }
        if (!editor.isPlaying()) { return reply("The game is not playing."); }
        const uint64_t from = LogHistory::nextSequence();
        SystemTools::Unattended unattended;
        editor.stop();
        return reply("Stopped.\n" + logSince(from));
    }

} // namespace

void addPlayTools(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "play",
        "Starts the game inside the editor (Play): the scripts and the physics run in a copy of a world, the world "
        "tab shows the frame of the Game. The world is the active one, or with `from` the start world of the project "
        "(startWorld of project.json) as the editor holds it — its open tab with the unsaved edits, else its file; "
        "the tab stays the one of the active world and shows that world again after `stop`. When the scripts were "
        "never built, or their sources changed since, they are built first and the answer waits for it. Answers with "
        "what the start logged.",
        R"({"type":"object","properties":{)"
        R"("from":{"type":"string","enum":["world","startWorld"],"description":"Where the game starts: the active world (the default) or the start world of the project."}}})",
        [&editor](const Rain::Value &arguments) { return play(editor, arguments); },
    });
    server.addTool({
        "stop",
        "Stops the game (Stop): the editor returns to the world being edited; what the game changed is gone.",
        {},
        [&editor](const Rain::Value &) { return stop(editor); },
    });
}

} // namespace Panda::McpTools
