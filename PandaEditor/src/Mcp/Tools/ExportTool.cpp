#include "Mcp/Answers.hpp"
#include "Mcp/BuiltGameRun.hpp"
#include "Mcp/Tools.hpp"

#include "App/EditorLayer.hpp"
#include "Project/Export/GameExporter.hpp"
#include "Project/System/SystemTools.hpp"

#include <Foundation/Logger.hpp>

#include <algorithm>
#include <cstdio>

namespace Panda::McpTools {

namespace {

    // The account of a cook as text: what the pack holds, what was left out.
    std::string cookReportText(const CookReport &report, size_t limit) {
        std::string text = "The game starts in " + report.startWorld + ".\nThe pack: " + report.pack + ", " +
                           CookReport::sizeText(report.packBytes) + " in " + std::to_string(report.packFiles) +
                           " files.\n\nBy kind (assets of the project the game uses, what they take):\n";
        char line[512];
        for (const CookReportKind &kind : report.kinds) {
            std::snprintf(
                line, sizeof(line), "  %-12s %5u  %10s\n", kind.kind.c_str(), kind.assets,
                CookReport::sizeText(kind.bytes).c_str()
            );
            text += line;
        }
        text += "\nThe largest files:\n";
        for (size_t i = 0; i < report.files.size() && i < limit; i++) {
            const CookReportFile &file = report.files[i];
            std::snprintf(
                line, sizeof(line), "  %10s  %s%s%s\n", CookReport::sizeText(file.bytes).c_str(), file.path.c_str(),
                file.detail.empty() ? "" : "  — ", file.detail.c_str()
            );
            text += line;
        }
        if (report.unused.empty()) {
            text += "\nEvery asset of the project is in the game.\n";
        } else {
            text +=
                "\nNot reached from the start world and left out of the game: " + std::to_string(report.unused.size()) +
                " asset(s), " + CookReport::sizeText(report.unusedBytes) + " of source files:\n";
            for (size_t i = 0; i < report.unused.size() && i < limit; i++) {
                std::snprintf(
                    line, sizeof(line), "  %10s  %-10s %s\n", CookReport::sizeText(report.unused[i].bytes).c_str(),
                    report.unused[i].kind.c_str(), report.unused[i].path.c_str()
                );
                text += line;
            }
            if (report.unused.size() > limit) {
                text +=
                    "  … and " + std::to_string(report.unused.size() - limit) + " more (report.json has them all)\n";
            }
        }
        if (!report.warnings.empty()) {
            text += "\nWarnings:\n";
            for (const std::string &warning : report.warnings) { text += "  " + warning + "\n"; }
        }
        return text;
    }

    // Every file of the pack whose path has the filter in it.
    std::string packFilesText(const CookReport &report, const std::string &filter) {
        std::string text;
        size_t count = 0;
        uint64_t bytes = 0;
        char line[512];
        for (const CookReportFile &file : report.files) {
            if (!filter.empty() && file.path.find(filter) == std::string::npos) { continue; }
            std::snprintf(
                line, sizeof(line), "%10s  %-10s %s%s%s\n", CookReport::sizeText(file.bytes).c_str(), file.kind.c_str(),
                file.path.c_str(), file.detail.empty() ? "" : "  — ", file.detail.c_str()
            );
            text += line;
            count++;
            bytes += file.bytes;
        }
        return text + std::to_string(count) + " file(s), " + CookReport::sizeText(bytes) + "\n";
    }

    Mcp::PendingResult exportGame(EditorLayer &editor, const Rain::Value &arguments) {
        if (!hasProject(editor)) { return noProject(); }
        const std::string action = Mcp::stringArgument(arguments, "action", "cook");
        if (action != "cook" && action != "report" && action != "files" && action != "run") {
            return fail("action is cook, report, files or run");
        }
        if (action == "run") { return runBuiltGame(editor, arguments); }
        ProjectBuilds &builds = editor.builds();
        CookReport report;
        if (action == "cook") {
            const uint64_t from = Foundation::LogHistory::nextSequence();
            SystemTools::Unattended unattended;
            if (!builds.cook() || !builds.readCookReport(report)) {
                return fail("The game was not cooked.\n" + logSince(from));
            }
        } else if (!builds.readCookReport(report)) {
            return fail("The project has no cook yet: call `export` with action `cook`.");
        }
        if (action == "files") { return reply(packFilesText(report, Mcp::stringArgument(arguments, "filter"))); }
        const size_t limit =
            static_cast<size_t>(std::clamp(Mcp::numberArgument(arguments, "limit", 15.0), 1.0, 5000.0));
        return reply(cookReportText(report, limit));
    }

} // namespace

void addExportTool(Mcp::Server &server, EditorLayer &editor) {
    server.addTool({
        "export",
        "The data of the game as it will ship. `action`: `cook` (the default) — cooks it from the files of the "
        "project (an unsaved edit is not in it: `save` first): the start world of the project settings (startWorld of "
        "project.json) and everything it reaches — its assets, the worlds its scripts are given, what those name — in "
        "one pack (.Panda/Cooked/Runtime/Assets.pak); answers with what the pack holds by kind, its largest files, "
        "the warnings, and the assets of the project the game does not reach — those are left out (an asset the game "
        "needs is named by a world of the game: a field of a component or of a script). `report` — the same account "
        "of the last cook, without cooking. `files` — every file of the pack with its size (`filter`: a part of the "
        "path). The whole report is .Panda/Cooked/report.json. `build` with target `export` then builds the game, and "
        "`run` plays the built game by itself (a check run: `frames` frames, then it leaves) and answers with what it "
        "logged, how it ended and the picture of its last frame — the game as the player will see it, from the pack. "
        "The order of a full check: cook, build (target export), run.",
        R"({"type":"object","properties":{)"
        R"("action":{"type":"string","enum":["cook","report","files","run"]},)"
        R"("filter":{"type":"string","description":"files: only the paths that contain this text."},)"
        R"("limit":{"type":"number","description":"How many of the largest files and of the unused assets to list; run: how many of the last lines of the log. Default 15; run: 40."},)"
        R"("frames":{"type":"number","description":"run: how many frames the game plays before it leaves. Default 120."},)"
        R"("width":{"type":"number","description":"run: the picture is scaled down to this width. Default 1280."}}})",
        [&editor](const Rain::Value &arguments) { return exportGame(editor, arguments); },
    });
}

} // namespace Panda::McpTools
