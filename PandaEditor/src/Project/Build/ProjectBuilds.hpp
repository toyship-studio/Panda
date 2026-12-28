#pragma once

#include "Project/Build/ProjectBuilder.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Panda {

struct CookReport;

class FileDocuments;
class ProjectLoader;

// Build — compiles; Clean — deletes the build folder. Of the game besides: Cook — its data alone;
// Open — its data, then its project in an IDE.
enum class BuildAction { Build, Clean, Cook, Open };
enum class BuildTargetKind { Scripts, Export }; // the library of the scripts, the game
// The steps of an export, in their order.
enum class ExportStep { None, Cook, Build };

// Who shows the build of the scripts (the Build panel). Called on the main thread.
class ScriptsBuildOutput {
public:
    virtual ~ScriptsBuildOutput() = default;
    virtual void buildStarted() = 0;
    virtual void buildOutput(const std::vector<std::string> &lines) = 0;
    virtual void buildFinished(bool success, bool canceled) = 0;
    virtual void buildForgotten() = 0; // its project closes: there is no build and no output
};

// The builds of the open project: its scripts and its game, with the data the game is built from.
//
// How each is built says the builder of the language of the project (ProjectBuilder); this is
// what every build has in common. One build at a time: its steps run on a PandaAsync worker, their
// lines are collected once a frame (update). What is missing before the first step — a program, the
// SDK — is a line of the output and a failed build, the same way for every start.
//
// The two are shown in two places. The scripts are the inner loop: the Build panel is given
// their output as it comes (ScriptsBuildOutput). The export is a task of its own with a window
// of its own, which asks what it shows when it draws: the run (kind, action, lastResult,
// lastOutput), its step, the game it made, the report of its cook. See context/editor-builds.md.
class ProjectBuilds final {
public:
    // scriptsBuilt — a Build of the scripts succeeded: the library on disk is a new one.
    ProjectBuilds(ProjectLoader &project, FileDocuments &documents, std::function<void()> scriptsBuilt);
    ~ProjectBuilds();

    void setOutput(ScriptsBuildOutput *output); // null — nobody shows the build of the scripts

    // What a build builds: the configuration of the scripts; the platform and the configuration
    // of the export. The Build panel and the Export window show and change them; a command
    // (Build Scripts) builds what is chosen.
    BuildConfig scriptsConfig() const {
        return m_scriptsConfig;
    }
    void setScriptsConfig(BuildConfig config) {
        m_scriptsConfig = config;
    }
    // The choice is a file: it is kept in the session of the project (ProjectSession), so a
    // project is exported next time the way it was last. A platform chosen on another machine is
    // not one of this machine: the first of its own stands in.
    ExportPlatform exportPlatform() const;
    void setExportPlatform(ExportPlatform platform);
    BuildConfig exportConfig() const;
    void setExportConfig(BuildConfig config);
    // The IDE the game is opened in (BuildAction::Open): "Xcode"; empty — none for the platform.
    std::string exportIde();

    // The library of the scripts is not what a build would make now: the sources or the SDK are
    // newer (ProjectLoader::isScriptsBuildBehind), or it was built with another editor or
    // toolchain, which the times of the files do not say. false — it was never built.
    bool isScriptsBuildBehind();
    // A start while a build runs does nothing. An export cooks the data of the game first — on
    // the main thread, which stops the editor for its time, so it waits for the frame that shows
    // it has begun (update).
    void start(BuildTargetKind kind, BuildAction action);
    void cancel(); // cooperative: a step stops at its next line of output
    // The builds are of the open project and go with it: a build that runs is stopped, and nothing
    // of it reaches the next project — no scripts, no output.
    void projectWillClose();
    bool isRunning() const {
        return m_lastResult == Result::Running;
    }
    bool isBuildingScripts() const { // the build that runs ends with a new library of the scripts
        return isRunning() && m_kind == BuildTargetKind::Scripts && m_action == BuildAction::Build;
    }
    // The run that was started last, for who did not watch it (the Export window, a tool of the
    // MCP server): what it was, how it ended — Running until update has taken its last line —
    // and everything it said.
    enum class Result { None, Running, Succeeded, Failed, Canceled };
    BuildTargetKind kind() const {
        return m_kind;
    }
    BuildAction action() const {
        return m_action;
    }
    Result lastResult() const {
        return m_lastResult;
    }
    const std::vector<std::string> &lastOutput() const {
        return m_lastOutput;
    }
    // The step an export is at, or the one its last run ended in (a failed run: the step that
    // failed). None — the last run was not an export.
    ExportStep exportStep() const {
        return m_exportStep;
    }

    // The data of the game (GameExporter), from the files of the project: the start world of the
    // project settings and everything it reaches, with what the engine needs on the chosen
    // platform → .Panda/Cooked/Data. What is wrong, what is not saved and what the project has
    // that the game does not reach goes to the log of the editor and into cookMessages(); the
    // whole account — cookReportFile(). false — nothing usable was written.
    bool cook();
    // What the last cook said — its errors, its warnings, the summary of the pack — as lines of
    // the output: an export shows them before what the build says.
    const std::vector<std::string> &cookMessages() const {
        return m_cookMessages;
    }
    // Grows with every cook: who shows the report of the last one reads it again.
    uint32_t cookCount() const {
        return m_cookCount;
    }
    // The game that was built for the chosen platform and configuration.
    struct BuiltGame {
        path_t product;    // what the build made: the .app bundle, the .exe; empty — it is not built
        path_t executable; // what runs here: empty for a game of another platform (an iOS build)
    };
    BuiltGame builtGame();
    bool runBuiltGame(); // starts it as the system starts an application; false — nothing to run here
    // .Panda/Cooked/report.json: what the last cook made (CookReport).
    path_t cookReportFile() const;
    // The report of the last cook of the project, read from that file; false — no cook was made.
    bool readCookReport(CookReport &report) const;
    path_t folder(BuildTargetKind kind);      // what is built: Scripts/<Name>, Export
    void showFolder(BuildTargetKind kind);    // that folder, in the file manager
    path_t buildFolder(BuildTargetKind kind); // where it is built in its chosen configuration

    void update(); // once a frame: the lines and the end of the build; an export that waits begins

private:
    // The build that runs. The job on the worker holds it too: the builds may go (the editor
    // closes) while a step still runs.
    struct Run {
        BuildRun steps;
        std::optional<Result> ended; // main thread: set when it ends, taken by update
    };

    BuildRequest request(BuildTargetKind kind);
    void launch(); // the build that began: its steps are made and started
    std::vector<BuildStep> makeSteps();

    ProjectLoader &m_project;
    FileDocuments &m_documents;
    std::vector<std::string> m_cookMessages;
    std::function<void()> m_scriptsBuilt;
    ScriptsBuildOutput *m_output = nullptr;
    BuildConfig m_scriptsConfig = BuildConfig::Debug;
    uint32_t m_cookCount = 0;
    int m_framesBeforeCook = 0; // of an export that began (start)
    // The build that runs, or the last one.
    std::shared_ptr<Run> m_run;
    BuildTargetKind m_kind = BuildTargetKind::Scripts;
    BuildAction m_action = BuildAction::Build;
    ExportStep m_exportStep = ExportStep::None;
    Result m_lastResult = Result::None;
    std::vector<std::string> m_lastOutput;
};

} // namespace Panda
