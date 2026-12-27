#include "Mcp/AfterAnswer.hpp"
#include "Mcp/Answers.hpp"
#include "Mcp/Tools.hpp"

#include "App/EditorLayer.hpp"
#include "Project/System/ProjectCreator.hpp"
#include "Project/System/ProjectLanguages.hpp"
#include "Project/System/SystemTools.hpp"

#include <filesystem>

namespace Panda::McpTools {

namespace {

    Mcp::PendingResult openProject(EditorLayer &editor, AfterAnswer &afterAnswer, const Rain::Value &arguments) {
        const path_t folder = path_t(Mcp::stringArgument(arguments, "path")).lexically_normal();
        std::error_code error;
        if (folder.empty() || !folder.is_absolute() || !std::filesystem::is_directory(folder, error)) {
            return fail("path is the folder of a project, absolute: " + folder.string());
        }
        std::string problem;
        const std::string name = ProjectLoader::readName(folder, &problem);
        if (name.empty()) { return fail(problem); }
        if (hasProject(editor) && folder == editor.project().getOpenedProjectPath()) {
            return reply("This project is open already.");
        }
        problem = unsavedProblem(editor, arguments);
        if (!problem.empty()) { return fail(problem); }
        afterAnswer.run([&editor, folder] { editor.openProject(folder); });
        return reply("The editor opens " + name + ": poll `status`.");
    }

    std::string missingLanguage(const std::string &id) {
        std::string text = "The SDK of this editor is not packaged for the language \"" + id + "\". It has: ";
        const std::vector<ProjectLanguage> &languages = ProjectLanguages::all();
        for (size_t i = 0; i < languages.size(); ++i) { text += (i > 0 ? ", " : "") + languages[i].id; }
        return text + (languages.empty() ? "no SDK at all." : ".");
    }

    Mcp::PendingResult createProject(EditorLayer &editor, AfterAnswer &afterAnswer, const Rain::Value &arguments) {
        const path_t folder = path_t(Mcp::stringArgument(arguments, "path")).lexically_normal();
        std::error_code error;
        if (folder.empty() || !folder.is_absolute() || std::filesystem::exists(folder, error)) {
            return fail("path is the folder the project is made in, absolute and not there yet: " + folder.string());
        }
        const std::string name = Mcp::stringArgument(arguments, "name", folder.filename().string());
        const std::string languageId = Mcp::stringArgument(arguments, "language", ProjectLanguages::DEFAULT);
        const ProjectLanguage *language = ProjectLanguages::find(languageId);
        if (!language) { return fail(missingLanguage(languageId)); }
        std::string problem = unsavedProblem(editor, arguments);
        if (!problem.empty()) { return fail(problem); }
        if (!ProjectCreator().createProject(name, folder, languageId, &problem)) { return fail(problem); }
        std::string text =
            "The project " + name + " is made, in " + language->title + ". The editor opens it: poll `status`.";
        if (!language->tool.empty() && !SystemTools::findExecutable(language->tool)) {
            text += "\n" + language->toolHint;
        }
        afterAnswer.run([&editor, folder] { editor.openProject(folder); });
        return reply(std::move(text));
    }

    Mcp::PendingResult restart(EditorLayer &editor, AfterAnswer &afterAnswer, const Rain::Value &arguments) {
        if (const std::string problem = unsavedProblem(editor, arguments); !problem.empty()) { return fail(problem); }
        afterAnswer.run([&editor] { editor.restartEditor(); });
        return reply("The editor restarts with the same project: it exits now and answers again in a few seconds.");
    }

    Mcp::PendingResult quit(EditorLayer &editor, AfterAnswer &afterAnswer, const Rain::Value &arguments) {
        if (const std::string problem = unsavedProblem(editor, arguments); !problem.empty()) { return fail(problem); }
        afterAnswer.run([&editor] { editor.closeAppRequest("the tool `quit` of the MCP server"); });
        return reply("The editor closes.");
    }

} // namespace

void addProjectTools(Mcp::Server &server, EditorLayer &editor, AfterAnswer &afterAnswer) {
    server.addTool({
        "open_project",
        "Opens another project in this editor window, as File → Open Project does: the open project is saved and "
        "closed, the other one takes its place. The answer comes first, then the editor switches; its server follows "
        "the `mcp` section of the project it opens — the same address when the editor was started with `--mcp "
        "<port>`, otherwise the port of that project (poll `status`). Fails when documents are unsaved.",
        R"({"type":"object","properties":{)"
        R"("path":{"type":"string","description":"The folder of the project (the one that holds .Panda/project.json), absolute."},)"
        R"("discard":{"type":"boolean","description":"Switch although documents are unsaved: their changes are lost. Default false."}},)"
        R"("required":["path"]})",
        [&editor, &afterAnswer](const Rain::Value &arguments) { return openProject(editor, afterAnswer, arguments); },
    });
    server.addTool({
        "create_project",
        "Makes a new project and opens it in this editor window, as New Project of the start screen does: the "
        "template of the editor, with a script library and its first script in the language of the project — one for "
        "the whole project, chosen here. The languages are those the SDK of this editor is packaged for (`languages` "
        "of `status`). The answer comes first, then the editor switches (poll `status`). Fails when documents are "
        "unsaved.",
        R"({"type":"object","properties":{)"
        R"("path":{"type":"string","description":"The folder of the project, absolute: it is made, and must not be there yet."},)"
        R"("name":{"type":"string","description":"The name of the project. Default: the name of the folder."},)"
        R"("language":{"type":"string","description":"An id of `languages` of `status` (cpp, swift, ...). Default: cpp."},)"
        R"("discard":{"type":"boolean","description":"Switch although documents are unsaved: their changes are lost. Default false."}},)"
        R"("required":["path"]})",
        [&editor, &afterAnswer](const Rain::Value &arguments) { return createProject(editor, afterAnswer, arguments); },
    });
    server.addTool({
        "restart",
        "Restarts the editor with the same project: after the editor itself was rebuilt, or when the module set of "
        "project.json has changed. The answer comes first, then the editor exits and starts again; the server answers "
        "again in a few seconds (poll `status`). Fails when documents are unsaved.",
        R"({"type":"object","properties":{)"
        R"("discard":{"type":"boolean","description":"Restart although documents are unsaved: their changes are lost. Default false."}}})",
        [&editor, &afterAnswer](const Rain::Value &arguments) { return restart(editor, afterAnswer, arguments); },
    });
    server.addTool({
        "quit",
        "Closes the editor. Fails when documents are unsaved.",
        R"({"type":"object","properties":{)"
        R"("discard":{"type":"boolean","description":"Close although documents are unsaved: their changes are lost. Default false."}}})",
        [&editor, &afterAnswer](const Rain::Value &arguments) { return quit(editor, afterAnswer, arguments); },
    });
}

} // namespace Panda::McpTools
