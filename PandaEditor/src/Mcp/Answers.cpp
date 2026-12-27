#include "Mcp/Answers.hpp"

#include "App/EditorLayer.hpp"

#include <chrono>
#include <cmath>

namespace Panda::McpTools {

namespace {

    using Foundation::LogHistory;
    using Foundation::LogRecord;
    using LogLevel = Foundation::Logger::MessageType;

    constexpr size_t CALL_LOG_LINES = 60; // of what a call logged, in its answer

    const char *levelName(LogLevel level) {
        switch (level) {
            case LogLevel::_TRACE: return "trace";
            case LogLevel::_INFO: return "info ";
            case LogLevel::_WARNING: return "WARN ";
            case LogLevel::_ERROR: return "ERROR";
            case LogLevel::_CRITICAL: return "FATAL";
        }
        return "info ";
    }

} // namespace

Mcp::PendingResult reply(std::string text) {
    return Mcp::ready(textResult(std::move(text)));
}

Mcp::PendingResult fail(std::string why) {
    return Mcp::ready(Mcp::ToolResult::error(std::move(why)));
}

Mcp::ToolResult textResult(std::string text) {
    Mcp::ToolResult result;
    result.text = std::move(text);
    return result;
}

bool hasProject(EditorLayer &editor) {
    return editor.project().hasOpenedProject();
}

Mcp::PendingResult noProject() {
    return fail("No project is open in the editor");
}

path_t inProject(EditorLayer &editor, const std::string &file) {
    const path_t path(file);
    return (path.is_relative() ? editor.project().getOpenedProjectPath() / path : path).lexically_normal();
}

std::vector<std::string> unsavedDocuments(EditorLayer &editor) {
    std::vector<std::string> titles;
    const FileDocumentList files = editor.documents().list();
    for (FileDocument *file : files.all) {
        if (file->isDirty()) { titles.push_back(file->title()); }
    }
    return titles;
}

std::string unsavedProblem(EditorLayer &editor, const Rain::Value &arguments) {
    const std::vector<std::string> unsaved = unsavedDocuments(editor);
    if (unsaved.empty() || Mcp::boolArgument(arguments, "discard", false)) { return {}; }
    std::string text = "Unsaved documents: ";
    for (size_t i = 0; i < unsaved.size(); ++i) { text += (i > 0 ? ", " : "") + unsaved[i]; }
    return text + ". Call `save` first, or pass discard=true to lose their changes.";
}

std::string logSince(uint64_t from) {
    size_t total = 0;
    const std::vector<LogRecord> lines = LogHistory::read(from, LogLevel::_INFO, CALL_LOG_LINES, &total);
    std::string text;
    if (total > lines.size()) {
        text += "(the last " + std::to_string(lines.size()) + " of " + std::to_string(total) +
                " log lines; `logs` has all)\n";
    }
    appendLines(text, lines);
    return text;
}

void appendLines(std::string &text, const std::vector<LogRecord> &lines) {
    for (const LogRecord &line : lines) {
        text += "[";
        text += line.time;
        text += "] ";
        text += levelName(line.type);
        text += " ";
        text += line.text;
        text += "\n";
    }
}

double nowSeconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

double cut(double value) {
    return std::abs(value) < 1e15 ? std::trunc(value * 1000.0) / 1000.0 : value;
}

Rain::Value vectorValue(glm::vec3 value) {
    Rain::Value array = Rain::Value::array();
    for (float component : {value.x, value.y, value.z}) { array.push(cut(component)); }
    return array;
}

Rain::Value cameraValue(EditorLayer &editor) {
    CameraController &camera = editor.viewports().cameraController();
    Rain::Value answer = Rain::Value::object();
    answer.add("position", vectorValue(camera.getPosition()));
    answer.add("forward", vectorValue(camera.getForward()));
    return answer;
}

const char *viewName(ViewportKind view) {
    return view == ViewportKind::Scene ? "world" : "game";
}

} // namespace Panda::McpTools
