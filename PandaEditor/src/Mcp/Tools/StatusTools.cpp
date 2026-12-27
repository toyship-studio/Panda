#include "Mcp/Answers.hpp"
#include "Mcp/Tools.hpp"

#include "App/EditorLayer.hpp"
#include "App/SystemStats.hpp"
#include "Project/System/ProjectLanguages.hpp"
#include "Project/System/SystemTools.hpp"

#include <Foundation/Logger.hpp>
#include <Miren/Miren.hpp>
#include <Panda/Application/Application.hpp>
#include <Panda/Base/Version.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace Panda::McpTools {

namespace {

    using Foundation::LogHistory;
    using Foundation::LogRecord;
    using LogLevel = Foundation::Logger::MessageType;

    // Relative to the project; empty — a new world that has no file yet.
    std::string projectFile(EditorLayer &editor, const path_t &file) {
        if (file.empty()) { return {}; }
        std::error_code error;
        const path_t relative = std::filesystem::relative(file, editor.project().getOpenedProjectPath(), error);
        return error ? file.string() : relative.generic_string();
    }

    Rain::Value namesValue(const std::vector<std::string> &names) {
        Rain::Value value = Rain::Value::array();
        for (const std::string &name : names) { value.push(name); }
        return value;
    }

    Rain::Value editorValue() {
        Rain::Value value = Rain::Value::object();
        value.add("version", ENGINE_VERSION);
        if (ENGINE_BUILD_COMMIT[0] != '\0') { value.add("commit", ENGINE_BUILD_COMMIT); }
        value.add("pid", SystemTools::currentProcessId());
        // The languages a project may be written in here: those the SDK of the editor is packaged for.
        Rain::Value languages = Rain::Value::array();
        for (const ProjectLanguage &language : ProjectLanguages::all()) { languages.push(language.id); }
        value.add("languages", std::move(languages));
        return value;
    }

    Rain::Value projectValue(EditorLayer &editor) {
        Rain::Value value = Rain::Value::object();
        value.add("name", editor.project().projectName());
        value.add("path", editor.project().getOpenedProjectPath().string());
        value.add("language", editor.documents().projectSettings().language);
        return value;
    }

    Rain::Value worldsValue(EditorLayer &editor) {
        Rain::Value value = Rain::Value::array();
        for (const std::unique_ptr<WorldFile> &world : editor.documents().worlds()) {
            Rain::Value item = Rain::Value::object();
            item.add("file", projectFile(editor, world->path()));
            item.add("active", world.get() == editor.documents().activeWorld());
            item.add("unsaved", world->isDirty());
            item.add("changedOnDisk", world->isChangedOnDisk());
            value.push(std::move(item));
        }
        return value;
    }

    Rain::Value viewportsValue(EditorLayer &editor) {
        const EditorViewports &viewports = editor.viewports();
        Rain::Value value = Rain::Value::object();
        value.add(
            "rendering", viewName(viewports.live())
        ); // one viewport renders per frame: the one whose tab is in front
        for (ViewportKind view : {ViewportKind::Scene, ViewportKind::Game}) {
            const ViewportSurface &surface = viewports.surface(view);
            Rain::Value size = Rain::Value::object();
            size.add("width", surface.pixelWidth());
            size.add("height", surface.pixelHeight());
            value.add(viewName(view), std::move(size));
        }
        return value;
    }

    Rain::Value frameValue(EditorLayer &editor) {
        const Renderer3D::Statistics stats3d = editor.viewports().statistics3D();
        const Renderer2D::Statistics stats2d = editor.viewports().statistics2D();
        const Miren::GpuStats gpu = Miren::getGpuStats();
        const Editor::SystemStats system = Editor::sampleSystemStats();
        const double megabyte = 1024.0 * 1024.0;
        Rain::Value value = Rain::Value::object();
        value.add("fps", Application::get()->fps);
        value.add("gpuMs", cut(gpu.frameMs));
        value.add("drawCalls", stats3d.drawCalls);
        value.add("shadowDrawCalls", stats3d.shadowDrawCalls);
        value.add("drawCalls2d", stats2d.drawCalls);
        value.add("memoryMb", std::round(static_cast<double>(system.residentBytes) / megabyte));
        value.add("videoMemoryMb", std::round(static_cast<double>(gpu.allocatedBytes) / megabyte));
        return value;
    }

    // The disk of the project, followed: whether the editor is in front (it takes what changes on
    // disk by itself then) and whether a change waits to be taken.
    Rain::Value diskValue(EditorLayer &editor) {
        Rain::Value value = Rain::Value::object();
        value.add("inFront", editor.diskWatch().isInFront());
        value.add("waiting", editor.diskWatch().isWaiting());
        return value;
    }

    Rain::Value logValue() {
        size_t errors = 0;
        LogHistory::read(0, LogLevel::_ERROR, 0, &errors);
        Rain::Value value = Rain::Value::object();
        value.add("next", LogHistory::nextSequence());
        value.add("errors", errors);
        return value;
    }

    Mcp::PendingResult status(EditorLayer &editor) {
        Rain::Value answer = Rain::Value::object();
        answer.add("editor", editorValue());
        if (!hasProject(editor)) {
            answer.add("project", nullptr);
            return reply(Rain::writeJson(answer));
        }
        answer.add("project", projectValue(editor));
        answer.add("state", editor.isPlaying() ? "play" : "edit");
        // The world the game is in: not always the active one (Play from the start world, a world
        // a script went to).
        if (editor.isPlaying()) { answer.add("playing", projectFile(editor, editor.playingWorldFile())); }
        answer.add("worlds", worldsValue(editor));
        answer.add("unsaved", namesValue(unsavedDocuments(editor))); // `save` writes them
        answer.add("viewports", viewportsValue(editor));
        answer.add("camera", cameraValue(editor));
        answer.add("frame", frameValue(editor));
        answer.add("disk", diskValue(editor));
        answer.add("shaderFeatures", namesValue(editor.documents().projectSettings().shaderFeatures));
        answer.add("log", logValue());
        return reply(Rain::writeJson(answer));
    }

    Mcp::PendingResult logs(const Rain::Value &arguments) {
        const uint64_t since = static_cast<uint64_t>(std::max(0.0, Mcp::numberArgument(arguments, "since", 0.0)));
        const size_t limit =
            static_cast<size_t>(std::clamp(Mcp::numberArgument(arguments, "limit", 100.0), 1.0, 1000.0));
        const std::string level = Mcp::stringArgument(arguments, "level", "info");
        LogLevel minimum = LogLevel::_INFO;
        if (level == "trace") {
            minimum = LogLevel::_TRACE;
        } else if (level == "warning") {
            minimum = LogLevel::_WARNING;
        } else if (level == "error") {
            minimum = LogLevel::_ERROR;
        } else if (level != "info") {
            return fail("level is one of: trace, info, warning, error");
        }
        size_t total = 0;
        // The sequence first: a line written between the two calls is returned again next time
        // rather than lost.
        const uint64_t next = LogHistory::nextSequence();
        const std::vector<LogRecord> lines = LogHistory::read(since, minimum, limit, &total);
        std::string text = "next=" + std::to_string(next) + "\n";
        if (total > lines.size()) {
            text += "(the last " + std::to_string(lines.size()) + " of " + std::to_string(total) + " lines)\n";
        }
        appendLines(text, lines);
        return reply(std::move(text));
    }

} // namespace

void addStatusTools(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "status",
        "The state of the editor: the project, Edit or Play (`playing` — the world the game is in), the open worlds, "
        "the unsaved documents, the viewports, the editor camera, the frame statistics, the disk (whether the editor "
        "is in front and takes what changes on disk by itself, whether a change waits to be taken), the shader "
        "features of the project, the number of errors in the log. Call it first.",
        {},
        [&editor](const Rain::Value &) { return status(editor); },
    });
    server.addTool({
        "logs",
        "The log of the editor and the engine, the oldest line first: what the Output panel shows the user (shader, "
        "import and script errors) and the engine console. The first line of the answer is `next=<n>`: pass it as "
        "`since` in the next call to get only the new lines.",
        R"({"type":"object","properties":{)"
        R"("since":{"type":"integer","description":"Only the lines from this sequence number on (`next` of an earlier answer). Without it: the last lines."},)"
        R"("level":{"type":"string","enum":["trace","info","warning","error"],"description":"The lowest level to return. Default: info."},)"
        R"("limit":{"type":"integer","description":"At most this many lines, the newest ones. Default 100, at most 1000."}}})",
        [](const Rain::Value &arguments) { return logs(arguments); },
    });
}

} // namespace Panda::McpTools
