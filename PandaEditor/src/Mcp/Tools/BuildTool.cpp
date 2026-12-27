#include "Mcp/Answers.hpp"
#include "Mcp/Tools.hpp"

#include "App/EditorLayer.hpp"

#include <algorithm>

namespace Panda::McpTools {

namespace {

    Mcp::PendingResult build(EditorLayer &editor, const Rain::Value &arguments) {
        if (!hasProject(editor)) { return noProject(); }
        const std::string target = Mcp::stringArgument(arguments, "target", "scripts");
        const std::string action = Mcp::stringArgument(arguments, "action", "build");
        if (target != "scripts" && target != "export") { return fail("target is \"scripts\" or \"export\""); }
        if (action != "build" && action != "configure" && action != "clean") {
            return fail("action is \"build\", \"configure\" or \"clean\"");
        }
        ProjectBuilds &builds = editor.builds();
        if (builds.isRunning()) { return fail("A build is running: wait for it, or stop it (the command build.stop)"); }
        const size_t limit =
            static_cast<size_t>(std::clamp(Mcp::numberArgument(arguments, "lines", 80.0), 1.0, 2000.0));
        builds.start(
            target == "export" ? BuildTargetKind::Export : BuildTargetKind::Scripts,
            action == "configure" ? BuildAction::Configure
            : action == "clean"   ? BuildAction::Clean
                                  : BuildAction::Build
        );
        if (builds.lastResult() == ProjectBuilds::Result::None) { return fail("The build did not start"); }
        return [&editor, limit]() -> std::optional<Mcp::ToolResult> {
            ProjectBuilds &builds = editor.builds();
            if (builds.lastResult() == ProjectBuilds::Result::Running) { return std::nullopt; }
            const std::vector<std::string> &output = builds.lastOutput();
            std::string text = builds.lastResult() == ProjectBuilds::Result::Succeeded  ? "Finished."
                               : builds.lastResult() == ProjectBuilds::Result::Canceled ? "Canceled."
                                                                                        : "Failed.";
            const size_t first = output.size() > limit ? output.size() - limit : 0;
            if (first > 0) {
                text += " The last " + std::to_string(limit) + " of " + std::to_string(output.size()) + " lines:";
            }
            for (size_t i = first; i < output.size(); ++i) { text += "\n" + output[i]; }
            if (builds.lastResult() == ProjectBuilds::Result::Succeeded) { return textResult(std::move(text)); }
            return Mcp::ToolResult::error(std::move(text));
        };
    }

} // namespace

void addBuildTool(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "build",
        "Builds the code of the project the way the editor does and answers when the build has ended: how it ended "
        "and what cmake said (the compiler errors are there). `target`: `scripts` (the default) — the scripts of the "
        "project, in the configuration the CMake panel shows; `export` — the game as an Xcode or Visual Studio "
        "project, from the data cooked first, for the target and the configuration the Export window shows. `action`: "
        "`build` (the default; configures a build folder that is not configured), `configure` (cmake again: after a "
        "source file was added), `clean` (deletes the build folder). The editor loads scripts that were built — at "
        "once, or when the game stops if it plays.",
        R"({"type":"object","properties":{)"
        R"("target":{"type":"string","enum":["scripts","export"]},)"
        R"("action":{"type":"string","enum":["build","configure","clean"]},)"
        R"("lines":{"type":"number","description":"How many of the last lines of the output to answer with. Default 80."}}})",
        [&editor](const Rain::Value &arguments) { return build(editor, arguments); },
    });
}

} // namespace Panda::McpTools
