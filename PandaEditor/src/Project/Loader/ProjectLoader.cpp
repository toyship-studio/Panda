#include "ProjectLoader.hpp"
#include "Panda/Serialization/SettingsMapper.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/Assets/StaticResources.hpp"
#include "Project/Assets/ShaderCook.hpp"
#include "Project/Modules/ProjectModules.hpp"
#include "Project/System/JsonFiles.hpp"
#include "Project/System/PandaSdkLocator.hpp"
#include "Project/System/ProjectLanguages.hpp"
#include "Project/System/SystemTools.hpp"
#include "AssetHandlerEditor.hpp"

#include <Foundation/PlatformDetection.hpp>

#include <Panda/Renderer/ShaderFeatures.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <regex>
#include <sstream>

namespace Panda {

namespace {

    // The editor's own files: the user data directory (not the application bundle, which an
    // update replaces). Empty — the environment has no home: the settings live in memory only.
    path_t editorDataDirectory() {
        path_t directory = SystemTools::userDataDirectory();
        if (directory.empty()) { return {}; }
        std::error_code errorCode;
        std::filesystem::create_directories(directory, errorCode);
        return errorCode ? path_t() : directory;
    }

    path_t projectDataDirectory(const path_t &projectPath) {
        path_t directory = projectPath / ".Panda";
        std::error_code errorCode;
        std::filesystem::create_directories(directory, errorCode);
        return directory;
    }

} // namespace

ProjectLoader::ProjectLoader(FileDocuments &documents, ProjectLoaderOutput *output)
    : m_documents(documents)
    , m_output(output)
    , m_session()
    , m_assetHandler(nullptr) {
    GameContext::setScriptEngine(&m_scriptEngine);
    // The worlds keep the values the next build of the scripts may have fields for.
    m_scriptEngine.setOutdated([this] { return isScriptsChangedOnDisk() || isScriptsBuildBehind(); });
    m_assetHandler = AssetHandlerEditor::current();
    StaticResources::initStaticResources();
}

ProjectLoader::~ProjectLoader() {
    // The editor is gone by now: nothing is written (saveOnExit did it) and nobody is told.
    m_documents.releaseProject();
    releaseScriptsAndAssets();
    Panda::StaticResources::deinitStaticResources();
    GameContext::setScriptEngine(nullptr);
}

std::string ProjectLoader::loadInitialData(bool openLastProject, const path_t &project) {
    const path_t directory = editorDataDirectory();
    if (directory.empty()) { LOG_WARN("There is no user data directory: the settings of the editor are not kept."); }
    m_documents.editorSettingsFile().open(directory.empty() ? path_t() : directory / "settings.json");
    if (!directory.empty() && !readJsonFile(directory / "session.json", m_session)) {
        m_session = EditorSession();
    }
    std::string problem;
    if (!project.empty()) {
        openProject(project, &problem);
    } else if (openLastProject && m_session.hasOpenedProject && !m_session.recentProjects.empty()) {
        openProject(m_session.recentProjects.front().path, &problem);
    }
    return problem;
}

void ProjectLoader::saveOnExit() {
    saveSession();
    m_documents.editorSettingsFile().saveUnasked();
    saveProject();
}

void ProjectLoader::saveSession() {
    const path_t directory = editorDataDirectory();
    if (directory.empty()) { return; }
    m_session.hasOpenedProject = hasOpenedProject();
    // Several instances share the file (one project per window): the recent projects another
    // instance has written since this one read the session are kept, after this instance's own.
    EditorSession onDisk;
    if (readJsonFile(directory / "session.json", onDisk)) {
        for (const RecentProject &project : onDisk.recentProjects) {
            auto &recent = m_session.recentProjects;
            const bool forgotten =
                std::find(m_forgottenProjects.begin(), m_forgottenProjects.end(), project) != m_forgottenProjects.end();
            if (!forgotten && std::find(recent.begin(), recent.end(), project) == recent.end()) { recent.push_back(project); }
        }
    }
    std::string error;
    if (!writeJsonFile(directory / "session.json", m_session, &error)) {
        LOG_ERROR("The session of the editor is not saved: %s.", error.c_str());
    }
}

void ProjectLoader::saveWindowState(LastOpenedProjectWindowState state) {
    m_session.windowState = state;
}

void ProjectLoader::saveDockLayout(DockLayoutState state) {
    m_session.dockLayout = std::move(state);
}

const DockLayoutState &ProjectLoader::getDockLayout() {
    return m_session.dockLayout;
}

std::string ProjectLoader::readName(const path_t &folder, std::string *problem) {
    const path_t file = folder / ".Panda" / "project.json";
    std::string name;
    std::string why;
    std::error_code error;
    if (!std::filesystem::is_directory(folder, error)) {
        why = "There is no project at " + folder.string() + ".";
    } else if (!std::filesystem::is_regular_file(file, error)) {
        why = folder.string() + " is not a project: it has no .Panda/project.json.";
    } else {
        // Read the way the document of the file reads it, into a store of its own.
        TypeContext settings;
        std::ifstream stream(file);
        Rain::JsonDecoder decoder;
        if (!SettingsMapper::load(SettingsScope::Project, settings, decoder, stream)) {
            why = folder.string() + ": .Panda/project.json is not valid JSON.";
        } else {
            name = settings.get<ProjectSettings>().name;
            if (name.empty()) {
                why = folder.string() + ": .Panda/project.json does not name the project. Add \"name\": the name of its folder in Scripts.";
            }
        }
    }
    if (problem != nullptr) { *problem = std::move(why); }
    return name;
}

bool ProjectLoader::openProject(const path_t &path, std::string *problem) {
    {
        std::string why;
        if (readName(path, &why).empty()) {
            LOG_ERROR_EDITOR("%s", why.c_str());
            if (problem != nullptr) { *problem = std::move(why); }
            return false;
        }
    }
    // Another project was open: it goes whole, its scripts too. The start screen is not shown in
    // between — the panels are updated by loaderDidLoadProject of the new project.
    if (hasOpenedProject()) { releaseOpenedProject(); }
    // project.json of the project (a document: its "name" is projectName()) and its session.
    m_documents.openProject(path);
    if (!readJsonFile(projectDataDirectory(path) / "session.json", m_projectSession)) {
        // No session yet: the project is new, or new to this machine. Its start world is what there is to see.
        m_projectSession = ProjectSession();
        m_projectSession.activeWorld = m_documents.projectSettings().startWorld;
        m_projectSession.worlds.emplace_back().path = m_projectSession.activeWorld;
    }
    // The module set of the project (ProjectModules): the contributions are needed before the asset
    // registry and the worlds. Engine parts are not unloaded — the modules of the previous project
    // stay, new ones are added; the live worlds get pools for the new component types.
    if (ProjectModules::load(m_documents.projectSettings().disabledModules) > 0) {
        m_documents.prepareComponentTypes();
        // The sections of the new modules were read as foreign values: they get their types now.
        SettingsMapper::adoptForeign(SettingsScope::Project, m_documents.projectSettingsFile().settings());
        SettingsMapper::adoptForeign(SettingsScope::Editor, m_documents.editorSettingsFile().settings());
    }
    applyShaderFeatures();
    // First switch the asset registry and the scripts to the new project, then notify the UI:
    // loaderDidLoadProject rescans the asset panels — they must already see the NEW registry.
    finalizeOpenedProject();
    // The scene shaders of the engine for the project's shader features (the project shaders
    // compile for them as they load).
    ShaderCook::cookAndReloadSceneShaders(path);
    m_output->loaderDidLoadProject(projectName(), path);
    LOG_INFO("Opened the project at %s.", path.string().c_str());
    m_documents.openWorlds(m_projectSession);
    return true;
}

namespace {

    // .Panda/scripts-manifest.json — an export of the script build's reflection for external
    // tools (AI agent, code editor): class names, fields, their types and fieldId —
    // without reading C++ and computing the FNV hash by hand. Written on every (re)load of
    // the scripts; the engine does NOT read it — the file is outbound only.
    struct ScriptFieldManifestDto : public Rain::Codable {
        uint32_t fieldId = 0;
        std::string name;
        std::string type; // what one value of the field is
        bool list = false; // the field is a list: its "value" in a world is an array of them
        // The kind of the assets a reference names ("texture", "mesh", "audio" — the name an
        // asset kind is registered by); empty for a number and for an entity. An "asset" field
        // is of a kind a module brings: the kind is all that tells such fields apart.
        std::string kind;

        RAIN_FIELDS_BEGIN(ScriptFieldManifestDto)
        RAIN_FIELD(fieldId)
        RAIN_FIELD(name)
        RAIN_FIELD(type)
        RAIN_FIELD(list)
        RAIN_FIELD(kind)
        RAIN_FIELDS_END
    };

    struct ScriptClassManifestDto : public Rain::Codable {
        std::string name;
        // The key name = scriptFields, as in .world (and "fields" is reserved by Rain).
        std::vector<ScriptFieldManifestDto> scriptFields;

        RAIN_FIELDS_BEGIN(ScriptClassManifestDto)
        RAIN_FIELD(name)
        RAIN_FIELD(scriptFields)
        RAIN_FIELDS_END
    };

    struct ScriptsManifestDto : public Rain::Codable {
        std::vector<ScriptClassManifestDto> scripts;

        RAIN_FIELDS_BEGIN(ScriptsManifestDto)
        RAIN_FIELD(scripts)
        RAIN_FIELDS_END
    };

    // The kind of the assets a field refers to; empty — it refers to none.
    std::string scriptFieldAssetKind(const Panda::ScriptFieldManifest &field) {
        switch (field.type) {
            case Scripting::ScriptFieldType::TEXTURE: return "texture";
            case Scripting::ScriptFieldType::MATERIAL: return "material";
            case Scripting::ScriptFieldType::WORLD: return "world";
            case Scripting::ScriptFieldType::FONT: return "font";
            case Scripting::ScriptFieldType::MESH: return "mesh";
            case Scripting::ScriptFieldType::ASSET: return field.kind;
            default: return {};
        }
    }

    const char *scriptFieldTypeName(Scripting::ScriptFieldType type) {
        switch (type) {
            case Scripting::ScriptFieldType::INTEGER: return "integer";
            case Scripting::ScriptFieldType::FLOAT: return "float";
            case Scripting::ScriptFieldType::ENTITY: return "entity";
            case Scripting::ScriptFieldType::TEXTURE: return "texture";
            case Scripting::ScriptFieldType::MATERIAL: return "material";
            case Scripting::ScriptFieldType::WORLD: return "world";
            case Scripting::ScriptFieldType::FONT: return "font";
            case Scripting::ScriptFieldType::MESH: return "mesh";
            case Scripting::ScriptFieldType::ASSET: return "asset";
            case Scripting::ScriptFieldType::UNKNOWN: break;
        }
        return "unknown";
    }

    void writeScriptsManifest(const path_t &path, const Panda::ScriptBundleManifest &manifest) {
        ScriptsManifestDto dto;
        dto.scripts.reserve(manifest.classes.size());
        for (const auto &scriptClass : manifest.classes) {
            ScriptClassManifestDto &classDto = dto.scripts.emplace_back();
            classDto.name = scriptClass.name;
            for (const auto &field : scriptClass.fields) {
                classDto.scriptFields.push_back(
                    {{}, field.handle, field.name, scriptFieldTypeName(field.type), field.list, scriptFieldAssetKind(field)}
                );
            }
        }
        std::string error;
        if (!writeJsonFile(path, dto, &error)) { LOG_ERROR("The scripts manifest is not written: %s.", error.c_str()); }
    }

} // namespace

ScriptEngineConfig ProjectLoader::makeScriptsConfig() {
    return {
        projectPath() / "Scripts" / projectName() / "bin",
        projectName(),
        projectPath() / ".Panda" / "ScriptCache"
    };
}

path_t ProjectLoader::scriptsLibraryPath() {
    return hasOpenedProject() ? ScriptEngine::libraryFilePath(makeScriptsConfig()) : path_t();
}

bool ProjectLoader::isScriptsChangedOnDisk() {
    if (!hasOpenedProject()) { return false; }
    std::error_code errorCode;
    const auto diskTime =
        std::filesystem::last_write_time(ScriptEngine::libraryFilePath(makeScriptsConfig()), errorCode);
    if (errorCode) { return false; } // no library — nothing to load
    // The library exists but is not loaded (it was absent at startup) — there is something to pick up.
    if (!m_scriptEngine.isLoaded()) { return true; }
    return diskTime != m_scriptsDllTime; // another build, a newer one or one put back
}

bool ProjectLoader::isScriptsBuildBehind() {
    if (!hasOpenedProject()) { return false; }
    std::error_code errorCode;
    const auto built = std::filesystem::last_write_time(ScriptEngine::libraryFilePath(makeScriptsConfig()), errorCode);
    if (errorCode) { return false; }
    const path_t root = projectPath() / "Scripts" / projectName();
    const auto newer = [&built](const path_t &file) {
        std::error_code error;
        const auto written = std::filesystem::last_write_time(file, error);
        return !error && written > built;
    };
    if (newer(root / "CMakeLists.txt")) { return true; }
    // The files a build compiles — the sources of the language of the project: another file
    // there (a note) would ask for a build that links nothing new, at every Play.
    const ProjectLanguage *language = ProjectLanguages::find(m_documents.projectSettings().language);
    if (!language) { return false; } // the SDK of this editor does not build the project at all
    // What a build of the language reads besides them: the manifest of a crate.
    for (std::string file : language->buildFiles) {
        static const std::string placeholder = "___PROJECTNAME___";
        for (size_t at = file.find(placeholder); at != std::string::npos; at = file.find(placeholder, at)) {
            file.replace(at, placeholder.size(), projectName());
            at += projectName().size();
        }
        if (newer(projectPath() / file)) { return true; }
    }
    const std::vector<std::string> &sources = language->extensions;
    for (std::filesystem::recursive_directory_iterator it(root / "src", errorCode), end; !errorCode && it != end;
         it.increment(errorCode)) {
        const bool source = std::find(sources.begin(), sources.end(), it->path().extension().string()) != sources.end();
        if (source && it->is_regular_file(errorCode) && newer(it->path())) { return true; }
    }
    // The SDK they are built against changed since — another editor: an update, a build of the
    // engine. Its library of the script API and the headers of that API (Bamboo). The embedded SDK
    // keeps the times of what did not change (cmake/sync_panda_sdk.cmake): only a real change says so.
    if (const std::optional<path_t> config = findPandaSdkConfigDirectory()) {
        const path_t sdk = config->parent_path().parent_path().parent_path();
#if defined(PLATFORM_WINDOWS)
        const auto library = [&sdk](const char *name) { return sdk / "lib" / "windows" / (std::string(name) + ".lib"); };
#elif defined(PLATFORM_MACOS)
        const auto library = [&sdk](const char *name) { return sdk / "lib" / "macos" / ("lib" + std::string(name) + ".a"); };
#else
        const auto library = [&sdk](const char *name) { return sdk / "lib" / "linux" / ("lib" + std::string(name) + ".a"); };
#endif
        if (newer(library("PandaSDK"))) { return true; }
        // A project in another language is built against more of the SDK: the C form of the API
        // (its headers and libraries), the modules of the languages, the folder of its language.
        std::vector<path_t> folders = {sdk / "include" / "Bamboo"};
        if (language->id != ProjectLanguages::DEFAULT) {
            folders.insert(
                folders.end(),
                {sdk / "include" / "CBamboo", sdk / "include" / "CPandaUI", sdk / "bindings", language->folder}
            );
            if (newer(library("CBamboo")) || newer(library("CPandaUI"))) { return true; }
        }
        for (const path_t &folder : folders) {
            for (std::filesystem::recursive_directory_iterator it(folder, errorCode), end; !errorCode && it != end;
                 it.increment(errorCode)) {
                if (it->is_regular_file(errorCode) && newer(it->path())) { return true; }
            }
        }
    }
    return false;
}

namespace {

    // The classes the sources of a script project declare → the file of each: found the way the
    // language of the project says (the expression of its language.json — REGISTER_SCRIPT(Name)
    // in C++). The build folders and what an IDE keeps next to the sources are not sources.
    std::unordered_map<std::string, path_t> readScriptSources(const path_t &scriptsFolder, const ProjectLanguage &language) {
        std::unordered_map<std::string, path_t> sources;
        std::error_code error;
        if (language.scriptClass.empty() || !std::filesystem::is_directory(scriptsFolder, error)) { return sources; }
        std::regex declaration;
        try {
            declaration = std::regex(language.scriptClass, std::regex::ECMAScript | std::regex::optimize);
        } catch (const std::regex_error &problem) {
            LOG_WARN_EDITOR(
                "The scripts of the project are not found in its sources: \"scriptClass\" of %s is no regular expression (%s).",
                (language.folder / "language.json").string().c_str(),
                problem.what()
            );
            return sources;
        }
        constexpr uintmax_t MAX_SOURCE_SIZE = 2 * 1024 * 1024;
        for (auto it = std::filesystem::recursive_directory_iterator(scriptsFolder, error);
             !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
            const std::string name = it->path().filename().string();
            if (it->is_directory(error)) {
                if (name == "bin" || name == "build" || name == "target" || name.rfind("cmake-build", 0) == 0 ||
                    name.rfind('.', 0) == 0) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            const std::string extension = it->path().extension().string();
            if (std::find(language.extensions.begin(), language.extensions.end(), extension) == language.extensions.end()) {
                continue;
            }
            if (it->file_size(error) > MAX_SOURCE_SIZE) { continue; }
            std::ifstream file(it->path(), std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            for (std::sregex_iterator match(text.begin(), text.end(), declaration), none; match != none; ++match) {
                // The engine knows a class by its bare name; the first file that declares it stands.
                if (match->size() > 1 && (*match)[1].matched) { sources.emplace((*match)[1].str(), it->path()); }
            }
        }
        return sources;
    }

} // namespace

path_t ProjectLoader::scriptSource(const std::string &className) {
    if (!hasOpenedProject()) { return {}; }
    if (!m_scriptSourcesRead) {
        const ProjectLanguage *language = ProjectLanguages::find(m_documents.projectSettings().language);
        m_scriptSources = language ? readScriptSources(projectPath() / "Scripts", *language)
                                   : std::unordered_map<std::string, path_t>();
        m_scriptSourcesRead = true;
    }
    const auto found = m_scriptSources.find(className);
    return found == m_scriptSources.end() ? path_t() : found->second;
}

void ProjectLoader::reloadScriptsDll() {
    m_scriptSourcesRead = false; // a build was made: the sources may have changed with it
    const ScriptEngineConfig config = makeScriptsConfig();
    {
        // A project whose scripts were never built is not broken: there is nothing to load yet,
        // and Play builds them. A library deleted since it was loaded stays in use.
        std::error_code errorCode;
        if (!std::filesystem::exists(ScriptEngine::libraryFilePath(config), errorCode)) {
            if (!m_scriptEngine.isLoaded()) {
                LOG_INFO_EDITOR("The scripts of the project are not built yet: Play builds them.");
            }
            return;
        }
    }
    // New game code comes into the process: the unsaved edits are kept aside first, in case it crashes.
    m_documents.backUp();
    m_scriptEngine.reload(config);
    {
        // Even on failure: do not hammer the same broken library with every Reload.
        std::error_code errorCode;
        const auto diskTime =
            std::filesystem::last_write_time(ScriptEngine::libraryFilePath(config), errorCode);
        if (!errorCode) { m_scriptsDllTime = diskTime; }
    }
    if (m_scriptEngine.isLoaded()) {
        m_documents.updateScriptFields();
        writeScriptsManifest(projectPath() / ".Panda" / "scripts-manifest.json", m_scriptEngine.getManifest());
        LOG_INFO_EDITOR("Scripts loaded.");
    } else {
        LOG_ERROR_EDITOR("The scripts could not be loaded: build them in the CMake panel and reload.");
    }
    m_output->loaderDidReloadScripts();
}

bool ProjectLoader::hasOpenedProject() {
    return !projectPath().empty();
}

const path_t &ProjectLoader::getOpenedProjectPath() {
    return projectPath();
}

bool ProjectLoader::createProject(
    const std::string &name, const path_t &path, const std::string &language, std::string *problem
) {
    return m_projectCreator.createProject(name, path, language, problem) && openProject(path, problem);
}

void ProjectLoader::appendRecentProject() {
    if (projectPath().empty()) { return; }
    RecentProject recentProject;
    recentProject.path = projectPath().generic_string();
    recentProject.name = projectName();
    // Opened again, it is a recent project again.
    m_forgottenProjects.erase(
        std::remove(m_forgottenProjects.begin(), m_forgottenProjects.end(), recentProject), m_forgottenProjects.end()
    );
    auto &recentList = m_session.recentProjects;
    auto existing = std::find(recentList.begin(), recentList.end(), recentProject);
    if (existing != recentList.end()) {
        // Move existing recent project to last
        std::rotate(recentList.begin(), existing, existing + 1);
        return;
    }
    recentList.insert(recentList.begin(), recentProject);
}

void ProjectLoader::finalizeOpenedProject() {
    m_assetHandler->openProject(projectPath());
    // A project in a language this editor cannot build opens all the same — its worlds and
    // assets are edited as any — and says what is missing before the first build does.
    const std::string &languageId = m_documents.projectSettings().language;
    if (const ProjectLanguage *language = ProjectLanguages::find(languageId); !language) {
        LOG_WARN_EDITOR(
            "The project is written in \"%s\", and the PandaSDK of this editor is not packaged for that language: its "
            "scripts cannot be built here.",
            languageId.c_str()
        );
    } else if (!language->tool.empty() && !SystemTools::findExecutable(language->tool)) {
        LOG_WARN_EDITOR("The project is written in %s: %s", language->title.c_str(), language->toolHint.c_str());
    }
    reloadScriptsDll();
    appendRecentProject();
    saveSession();
}

const std::vector<RecentProject> &ProjectLoader::getRecentProjectsList() {
    return m_session.recentProjects;
}

void ProjectLoader::releaseOpenedProject() {
    m_scriptSourcesRead = false;
    m_scriptSources.clear();
    saveProject();
    m_output->loaderWillCloseProject();
    m_documents.closeProject();
    releaseScriptsAndAssets();
}

void ProjectLoader::releaseScriptsAndAssets() {
    // The scripts are of the project as its worlds are: a library that stayed would meet the
    // worlds of the next project, which know nothing of its classes.
    m_scriptEngine.terminate();
    m_scriptsDllTime = {};
    m_assetHandler->closeProject();
}

void ProjectLoader::closeProject() {
    releaseOpenedProject();
    m_projectSession = ProjectSession();
    saveSession();
    m_output->loaderDidLoadCloseProject();
}

void ProjectLoader::removeRecentProject(int index) {
    auto &recent = m_session.recentProjects;
    if (index < 0 || index >= static_cast<int>(recent.size())) { return; }
    m_forgottenProjects.push_back(recent[static_cast<size_t>(index)]);
    recent.erase(std::next(recent.begin(), index));
}

LastOpenedProjectWindowState ProjectLoader::getLastWindowState() {
    return m_session.windowState;
}

void ProjectLoader::saveProject() {
    if (!hasOpenedProject()) { return; }
    // project.json is not written here: the file is the user's, and the editor writes it on Save
    // only — an edit of the settings has asked about itself before a project closes. A write
    // nobody asked for would put into the file what the editor holds and the file does not: the
    // defaults of a key the file lacks, the sections of modules in the order the editor knows.
    ProjectSession session = m_documents.session(); // the open worlds
    session.exportTarget = m_projectSession.exportTarget;
    session.exportConfiguration = m_projectSession.exportConfiguration;
    session.contentBrowserFolder = m_projectSession.contentBrowserFolder;
    session.playStartWorld = m_projectSession.playStartWorld;
    m_projectSession = std::move(session);
    const path_t sessionPath = projectDataDirectory(projectPath()) / "session.json";
    std::string error;
    if (!writeJsonFile(sessionPath, m_projectSession, &error)) {
        LOG_ERROR("The session of the project is not saved: %s.", error.c_str());
    }
}

void ProjectLoader::applyProjectSettings() {
    // The file opened with a name; one taken out of it leaves the scripts and the game unnamed.
    if (hasOpenedProject() && projectName().empty()) {
        LOG_ERROR_EDITOR(".Panda/project.json does not name the project any more: put \"name\" back, the scripts and the export need it.");
    }
    // A changed set of shader features recompiles the shaders of the project for it.
    if (hasOpenedProject() && applyShaderFeatures()) {
        ShaderCook::cookAndReloadSceneShaders(projectPath());
        m_assetHandler->reloadLoadedShaders();
    }
}

bool ProjectLoader::applyShaderFeatures() {
    std::string unknown;
    const ShaderFeatureSet features = ShaderFeatureSet::fromNames(m_documents.projectSettings().shaderFeatures, &unknown);
    if (!unknown.empty()) {
        LOG_WARN_EDITOR("Project settings: unknown shader features are ignored: %s", unknown.c_str());
    }
    const bool changed = features != ShaderFeatures::enabled();
    ShaderFeatures::setEnabled(features);
    return changed;
}

} // namespace Panda
