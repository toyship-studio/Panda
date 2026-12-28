#include "Project/Build/ProjectBuilds.hpp"

#include "Project/Documents/FileDocuments.hpp"
#include "Project/Export/GameExporter.hpp"
#include "Project/Loader/AssetHandlerEditor.hpp"
#include "Project/Loader/ProjectLoader.hpp"
#include "Project/Modules/ProjectModules.hpp"
#include "Project/System/PandaSdkLocator.hpp"
#include "Project/System/ProjectLanguages.hpp"
#include "Project/System/SystemTools.hpp"

#include <Foundation/PlatformDetection.hpp>
#include <Panda/Application/Application.hpp>
#include <Panda/GameLogic/GameContext.hpp>
#include <Rain/Coders/JsonDecoder.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <utility>

namespace Panda {

ProjectBuilds::ProjectBuilds(ProjectLoader &project, FileDocuments &documents, std::function<void()> scriptsBuilt)
    : m_project(project)
    , m_documents(documents)
    , m_scriptsBuilt(std::move(scriptsBuilt)) {}

ProjectBuilds::~ProjectBuilds() {
    cancel();
}

void ProjectBuilds::setOutput(ScriptsBuildOutput *output) {
    m_output = output;
}

/* ------------------------------ What is built ------------------------------ */

ExportPlatform ProjectBuilds::exportPlatform() const {
    const std::string &chosen = m_project.projectSession().exportTarget;
    for (ExportPlatform platform : exportPlatforms()) {
        if (chosen == exportPlatformName(platform)) { return platform; }
    }
    return exportPlatforms().front(); // not chosen yet, or chosen on another machine
}

void ProjectBuilds::setExportPlatform(ExportPlatform platform) {
    m_project.setExportChoice(exportPlatformName(platform), m_project.projectSession().exportConfiguration);
}

BuildConfig ProjectBuilds::exportConfig() const {
    return m_project.projectSession().exportConfiguration == "release" ? BuildConfig::Release : BuildConfig::Debug;
}

void ProjectBuilds::setExportConfig(BuildConfig config) {
    m_project.setExportChoice(
        m_project.projectSession().exportTarget, config == BuildConfig::Release ? "release" : "debug"
    );
}

BuildRequest ProjectBuilds::request(BuildTargetKind kind) {
    BuildRequest request;
    request.project = m_project.getOpenedProjectPath();
    request.name = m_project.projectName();
    request.language = ProjectLanguages::find(m_documents.projectSettings().language);
    request.sdk = findPandaSdk().value_or(path_t());
    request.toolchain = m_documents.editorSettings().toolchain;
    request.config = kind == BuildTargetKind::Scripts ? m_scriptsConfig : exportConfig();
    request.platform = exportPlatform();
    return request;
}

std::string ProjectBuilds::exportIde() {
    const BuildRequest game = request(BuildTargetKind::Export);
    return ProjectBuilder::of(game.language).ide(game.platform);
}

path_t ProjectBuilds::folder(BuildTargetKind kind) {
    const path_t &projectPath = m_project.getOpenedProjectPath();
    return kind == BuildTargetKind::Export ? projectPath / "Export" : projectPath / "Scripts" / m_project.projectName();
}

path_t ProjectBuilds::buildFolder(BuildTargetKind kind) {
    const BuildRequest request = this->request(kind);
    return kind == BuildTargetKind::Export ? request.gameFolder()
                                           : ProjectBuilder::of(request.language).scriptsFolder(request);
}

void ProjectBuilds::showFolder(BuildTargetKind kind) {
    if (!m_project.hasOpenedProject()) { return; }
    const path_t directory = folder(kind);
    if (!std::filesystem::exists(directory)) {
        LOG_ERROR_EDITOR("Project folder not found: %s", directory.string().c_str());
        return;
    }
    SystemTools::openWithDefaultApplication(directory); // a folder opens in the file manager
}

bool ProjectBuilds::isScriptsBuildBehind() {
    if (m_project.isScriptsBuildBehind()) { return true; }
    std::error_code error;
    if (!std::filesystem::exists(m_project.scriptsLibraryPath(), error)) { return false; } // never built, or no project
    return !BuildStamp(request(BuildTargetKind::Scripts)).changeIn(buildFolder(BuildTargetKind::Scripts)).empty();
}

/* ------------------------------ A run ------------------------------ */

void ProjectBuilds::start(BuildTargetKind kind, BuildAction action) {
    const bool scripts = kind == BuildTargetKind::Scripts;
    if (scripts && action != BuildAction::Build && action != BuildAction::Clean) { return; } // the rest is of a game
    if (!m_project.hasOpenedProject() || isRunning()) { return; }
    m_run = std::make_shared<Run>();
    m_kind = kind;
    m_action = action;
    m_exportStep = ExportStep::None;
    m_lastResult = Result::Running;
    m_lastOutput.clear();
    if (scripts && m_output != nullptr) { m_output->buildStarted(); }
    if (scripts || action == BuildAction::Clean) {
        launch();
        return;
    }
    // The cook reads the files of the game on the main thread, and the editor stands still
    // meanwhile: it begins two frames later (update), when the screen says an export runs.
    m_exportStep = ExportStep::Cook;
    m_framesBeforeCook = 2;
}

void ProjectBuilds::cancel() {
    if (m_run) { m_run->steps.cancelRequested = true; }
}

void ProjectBuilds::projectWillClose() {
    // The step that runs keeps the run it was started with: it ends there by itself.
    cancel();
    m_run.reset();
    m_framesBeforeCook = 0;
    m_exportStep = ExportStep::None;
    m_lastResult = Result::None;
    m_lastOutput.clear();
    m_cookMessages.clear();
    if (m_output != nullptr) { m_output->buildForgotten(); }
}

std::vector<BuildStep> ProjectBuilds::makeSteps() {
    if (m_action == BuildAction::Clean) { return {BuildSteps::removeFolder(buildFolder(m_kind))}; }
    const BuildRequest request = this->request(m_kind);
    if (request.sdk.empty()) { return {BuildSteps::failure("the editor has no PandaSDK")}; }
    if (request.language == nullptr) {
        return {BuildSteps::failure(
            "the PandaSDK of this editor is not packaged for the language of the project, \"" +
            m_documents.projectSettings().language + "\""
        )};
    }
    if (!linkPandaSdk(request.project)) {
        return {BuildSteps::failure(
            "the link to the PandaSDK could not be made: " + (request.project / ".Panda" / "sdk").string()
        )};
    }
    const ProjectBuilder &builder = ProjectBuilder::of(request.language);
    if (m_kind == BuildTargetKind::Scripts) { return builder.buildScripts(request); }
    return m_action == BuildAction::Open ? builder.openGame(request) : builder.buildGame(request);
}

void ProjectBuilds::launch() {
    if (m_exportStep == ExportStep::Cook) {
        // A game is built of its cooked data, and what the cook said — where the game starts, the
        // pack, what was left out — opens the output.
        const bool cooked = cook();
        for (const std::string &line : m_cookMessages) { m_run->steps.say(line); }
        if (!cooked) { m_run->steps.say("error: the data of the game was not cooked"); }
        if (!cooked || m_action == BuildAction::Cook) {
            m_run->ended = cooked ? Result::Succeeded : Result::Failed;
            return;
        }
        if (m_action == BuildAction::Build) { m_exportStep = ExportStep::Build; }
    }
    // Background priority: a long process does not take the workers from the decoding of assets.
    Application::get()->getScheduler().submit<bool>(
        PandaAsync::JobDesc{"project.build", PandaAsync::Priority::Background},
        [run = m_run, steps = makeSteps()](PandaAsync::Context &) -> bool {
            for (const BuildStep &step : steps) {
                if (!step(run->steps) || run->steps.cancelRequested) { return false; }
            }
            return true;
        },
        [run = m_run](bool &&success) {
            run->ended = run->steps.cancelRequested ? Result::Canceled : success ? Result::Succeeded : Result::Failed;
        }
    );
}

void ProjectBuilds::update() {
    if (!isRunning()) { return; }
    // An export that began: its cook, then its steps. Stopped before that — it ends here.
    if (m_framesBeforeCook > 0 && --m_framesBeforeCook == 0) {
        if (m_run->steps.cancelRequested) {
            m_run->ended = Result::Canceled;
        } else {
            launch();
        }
    }
    const bool scripts = m_kind == BuildTargetKind::Scripts;
    // The end is looked at before the lines are taken: no line comes after it.
    const std::optional<Result> ended = m_run->ended;
    const std::vector<std::string> lines = m_run->steps.takeLines();
    if (!lines.empty()) {
        if (m_output != nullptr && scripts) { m_output->buildOutput(lines); }
        m_lastOutput.insert(m_lastOutput.end(), lines.begin(), lines.end());
    }
    if (!ended) { return; }
    m_run.reset();
    m_lastResult = *ended;
    if (m_output != nullptr && scripts) {
        m_output->buildFinished(m_lastResult == Result::Succeeded, m_lastResult == Result::Canceled);
    }
    if (m_lastResult == Result::Failed) {
        LOG_ERROR_EDITOR(
            "%s failed: see %s.",
            scripts ? "The build of the scripts" : "The export of the game",
            scripts ? "the Build panel" : "the Export window (File, Export Game)"
        );
    }
    if (m_lastResult == Result::Succeeded && scripts && m_action == BuildAction::Build && m_scriptsBuilt) {
        m_scriptsBuilt();
    }
}

/* ------------------------------ The game ------------------------------ */

bool ProjectBuilds::cook() {
    ++m_cookCount;
    m_cookMessages.clear();
    // What the cook says goes to the log of the editor and is kept for the output of an export.
    const auto error = [this](const std::string &text) {
        LOG_ERROR_EDITOR("Export: %s", text.c_str());
        m_cookMessages.push_back("error: " + text);
    };
    const auto warning = [this](const std::string &text) {
        LOG_WARN_EDITOR("Export: %s", text.c_str());
        m_cookMessages.push_back("warning: " + text);
    };
    if (!m_project.hasOpenedProject()) {
        error("No project is open. Open a project before exporting.");
        return false;
    }
    const path_t projectPath = m_project.getOpenedProjectPath();
    auto *assetHandler = AssetHandlerEditor::current();

    // The cook is a function of the files of the project: the game starts in the start world of
    // the project settings, whatever world the editor shows now, and carries what that world
    // reaches. An edit that is not saved is not in the game — the cook says which.
    const std::string startWorld = m_documents.projectSettings().startWorld;
    const std::vector<std::string> errors = GameExporter::validate(projectPath, startWorld, *assetHandler);
    if (!errors.empty()) {
        for (const std::string &text : errors) { error(text); }
        error("Nothing was exported: fix the errors above and export again.");
        return false;
    }

    {
        FileDocumentList documents = m_documents.list();
        std::string unsaved;
        int count = 0;
        for (FileDocument *document : documents.all) {
            if (!document->isDirty()) { continue; }
            unsaved += (count++ > 0 ? ", " : "") + document->title();
        }
        if (count > 0) {
            warning(
                std::to_string(count) + " document(s) have edits that are not saved, and the game is cooked from the files: " +
                unsaved + ". Save All and cook again to have them in the game."
            );
        }
    }

    ExportSettings settings;
    settings.dataDirectory = projectPath / ".Panda" / "Cooked" / "Data";
    settings.reportFile = cookReportFile();
    settings.startWorld = startWorld;
    settings.appName = m_project.projectName();
    settings.modules = ProjectModules::enabledIds(m_documents.projectSettings().disabledModules);
    settings.sdk = findPandaSdk().value_or(path_t());
    settings.platform = exportPlatform();
    LOG_INFO_EDITOR("Cooking the data of the game to %s", settings.dataDirectory.string().c_str());

    GameExporter exporter;
    const ExportResult result = exporter.exportGame(settings, projectPath, *assetHandler);
    // The exporter logged its warnings as it met them: the output gets them here.
    for (const std::string &text : result.report.warnings) { m_cookMessages.push_back("warning: " + text); }
    if (!result.success) {
        error("The game was not cooked: " + result.errorMessage);
        return false;
    }
    const CookReport &report = result.report;
    const std::string summary = "The game is cooked: it starts in " + report.startWorld + "; " +
                                std::filesystem::path(report.pack).filename().string() + ", " +
                                CookReport::sizeText(report.packBytes) + " in " + std::to_string(report.packFiles) + " files.";
    LOG_INFO_EDITOR("%s", summary.c_str());
    m_cookMessages.push_back(summary);
    // What the project has and the game does not: said every time, so that a file the game was
    // meant to have is noticed here and not in the game.
    if (!report.unused.empty()) {
        const std::string head = std::to_string(report.unused.size()) + " asset(s) of the project (" +
                                 CookReport::sizeText(report.unusedBytes) +
                                 ") are not reached from the start world and were left out of the game";
        const std::string advice = "The whole list is in " + settings.reportFile.string() +
                                   ". An asset the game needs is named by a world of the game: in a field of a "
                                   "component or of a script.";
        std::string names;
        const size_t shown = std::min<size_t>(report.unused.size(), 5);
        for (size_t i = 0; i < shown; i++) { names += (i > 0 ? ", " : "") + report.unused[i].path; }
        if (report.unused.size() > shown) { names += ", …"; }
        LOG_WARN_EDITOR("Export: %s: %s. %s", head.c_str(), names.c_str(), advice.c_str());
        // The output shows a line as a line: the names go one under another.
        m_cookMessages.push_back("warning: " + head + ":");
        for (size_t i = 0; i < shown; i++) {
            m_cookMessages.push_back("    " + report.unused[i].path + "  (" + CookReport::sizeText(report.unused[i].bytes) + ")");
        }
        if (report.unused.size() > shown) {
            m_cookMessages.push_back("    … and " + std::to_string(report.unused.size() - shown) + " more");
        }
        m_cookMessages.push_back(
            "    The whole list: " + settings.reportFile.lexically_relative(projectPath).generic_string()
        );
        m_cookMessages.push_back(
            "    An asset the game needs is named by a world of the game: in a field of a component or of a script."
        );
    }
    return true;
}

ProjectBuilds::BuiltGame ProjectBuilds::builtGame() {
    if (!m_project.hasOpenedProject()) { return {}; }
    const BuildRequest request = this->request(BuildTargetKind::Export);
    BuiltGame game;
    game.product = ProjectBuilder::of(request.language).builtGame(request);
    std::error_code error;
    if (!std::filesystem::exists(game.product, error)) { return {}; }
    // An application of macOS is a bundle: the program is in it. One of iOS does not run here.
    const bool bundle = game.product.extension() == ".app";
    const path_t executable = bundle ? game.product / "Contents" / "MacOS" / request.name : game.product;
    if (std::filesystem::is_regular_file(executable, error)) { game.executable = executable; }
    return game;
}

bool ProjectBuilds::runBuiltGame() {
    const BuiltGame game = builtGame();
    if (game.executable.empty()) { return false; }
#if defined(PLATFORM_MACOS)
    // A bundle is started by the system: the game comes to the front as an application of its own.
    return SystemTools::openWithDefaultApplication(game.product);
#else
    return SystemTools::startDetached(game.executable, {});
#endif
}

path_t ProjectBuilds::cookReportFile() const {
    return m_project.getOpenedProjectPath() / ".Panda" / "Cooked" / "report.json";
}

bool ProjectBuilds::readCookReport(CookReport &report) const {
    std::ifstream file(cookReportFile());
    if (!file.is_open()) { return false; }
    Rain::JsonDecoder jsonDecoder;
    return jsonDecoder.decode(file, report);
}

} // namespace Panda
