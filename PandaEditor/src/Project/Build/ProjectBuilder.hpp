#pragma once

#include "Project/Build/BuildSteps.hpp"
#include "Project/Export/ExportPlatform.hpp"
#include "Project/Settings/EditorSettings.hpp"

#include <Panda/Assets/Base/Path.hpp>

#include <optional>
#include <string>
#include <vector>

namespace Panda {

struct ProjectLanguage;

enum class BuildConfig { Debug, Release };

// What is built, and with what: the project as its files name it and the tools of this machine.
struct BuildRequest final {
    path_t project;
    std::string name;                          // of the scripts, of their library, of the game: "name" of project.json
    const ProjectLanguage *language = nullptr; // nullptr — not one of the SDK of this editor
    path_t sdk;                                // the PandaSDK of this editor; empty — it has none
    EditorToolchainSettings toolchain;
    BuildConfig config = BuildConfig::Debug;
    ExportPlatform platform = ExportPlatform::MacOS; // of the game

    // The program of the language (ProjectLanguage::tool) on this machine; nothing — it is not there.
    std::optional<path_t> tool() const;
    path_t gameFolder() const;             // Export/build/macos-release
    const char *gameConfiguration() const; // "Debug", "Release"
    // An application of Apple among the products of Xcode: Release-iphoneos/<Name>.app.
    path_t xcodeProduct() const;
};

// How the code of a project becomes the library of its scripts and a game. A builder is a build
// system: cmake, or the tools of Swift. It says the steps, ProjectBuilds runs them.
class ProjectBuilder {
public:
    // The builder of the language: "build" of its language.json.
    static const ProjectBuilder &of(const ProjectLanguage *language);
    virtual ~ProjectBuilder() = default;

    // The library the editor loads: Scripts/<Name>/bin.
    virtual path_t scriptsFolder(const BuildRequest &request) const = 0; // where it is built
    virtual std::vector<BuildStep> buildScripts(const BuildRequest &request) const = 0;

    // The game, of its cooked data (GameExporter), in the game folder of the request.
    virtual std::vector<BuildStep> buildGame(const BuildRequest &request) const = 0;
    virtual path_t builtGame(const BuildRequest &request) const = 0; // what that makes: an .app, an .exe

    // The IDE a game is worked on in: "Xcode"; empty — none for the platform.
    virtual std::string ide(ExportPlatform platform) const = 0;
    virtual std::vector<BuildStep> openGame(const BuildRequest &request) const = 0; // its project there
};

// What a build folder was made with, kept in a file of it. A folder that was made for another
// place, or with another editor, SDK or toolchain, is not one a build goes on with: no build
// system sees all of these changes, and some of them mix the two.
class BuildStamp final {
public:
    explicit BuildStamp(const BuildRequest &request);

    // What is not as the folder was made: "toolchain"; empty — nothing, or the folder has no stamp:
    // it is new, or another program made it with the files of the project (an IDE).
    std::string changeIn(const path_t &folder) const;
    bool isIn(const path_t &folder) const; // the folder was made with exactly this
    // A folder that was made with something else goes.
    std::vector<BuildStep> removeStale(const path_t &folder) const;
    BuildStep writeTo(path_t folder) const; // the folder is made

    static constexpr const char *PLACE = "project folder"; // a change: the project was moved or copied

private:
    std::string m_text; // a line for each: "toolchain=…"
};

} // namespace Panda
