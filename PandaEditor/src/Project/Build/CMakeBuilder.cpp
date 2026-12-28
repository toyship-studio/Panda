#include "Project/Build/CMakeBuilder.hpp"

#include "Project/System/ProjectLanguages.hpp"
#include "Project/System/SystemTools.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <iterator>
#include <thread>

namespace Panda {

namespace {

    // cmake and what it is given of the toolchain: programs are resolved to files here, for a cmake
    // run by an application does not see the PATH of the user's shell.
    struct Toolchain {
        path_t cmake;
        std::vector<std::string> arguments;
        std::string problem; // what is not on this machine
    };

    std::string find(Toolchain &toolchain, const std::string &command) {
        const std::optional<path_t> file = SystemTools::findExecutable(command);
        if (!file) { toolchain.problem = "\"" + command + "\" was not found (Settings, Editor, Toolchain)"; }
        return file ? file->string() : std::string();
    }

    // The cmake, and the program of the language: its language.cmake takes it by PANDA_<PROGRAM>.
    Toolchain findToolchain(const BuildRequest &request) {
        Toolchain toolchain;
        const std::string &cmake = request.toolchain.cmake;
        if (!cmake.empty()) {
            toolchain.cmake = find(toolchain, cmake);
        } else if (const std::optional<path_t> found = SystemTools::findCMakeExecutable()) {
            toolchain.cmake = *found;
        } else {
            toolchain.problem = "cmake was not found: bundled, the SDK's or in PATH";
        }
        const ProjectLanguage &language = *request.language;
        if (language.tool.empty()) { return toolchain; }
        if (const std::optional<path_t> tool = request.tool()) {
            std::string variable = language.tool;
            std::transform(variable.begin(), variable.end(), variable.begin(), [](unsigned char c) {
                return std::toupper(c);
            });
            toolchain.arguments.push_back("-DPANDA_" + variable + "=" + tool->string());
        } else {
            toolchain.problem = language.toolHint;
        }
        return toolchain;
    }

    Toolchain findScriptsToolchain(const BuildRequest &request) {
        Toolchain toolchain = findToolchain(request);
        const EditorToolchainSettings &settings = request.toolchain;
        std::vector<std::string> &arguments = toolchain.arguments;
        if (!settings.generator.empty()) { arguments.insert(arguments.end(), {"-G", settings.generator}); }
        if (settings.generator.find("Ninja") != std::string::npos) {
            arguments.push_back("-DCMAKE_MAKE_PROGRAM=" + find(toolchain, "ninja"));
        }
        if (!settings.cCompiler.empty()) {
            arguments.push_back("-DCMAKE_C_COMPILER=" + find(toolchain, settings.cCompiler));
        }
        if (!settings.cxxCompiler.empty()) {
            arguments.push_back("-DCMAKE_CXX_COMPILER=" + find(toolchain, settings.cxxCompiler));
        }
        return toolchain;
    }

    BuildStep configure(
        const Toolchain &toolchain,
        const path_t &source,
        const path_t &folder,
        const std::vector<std::string> &arguments
    ) {
        std::vector<std::string> all = {"-S", source.string(), "-B", folder.string()};
        all.insert(all.end(), arguments.begin(), arguments.end());
        all.insert(all.end(), toolchain.arguments.begin(), toolchain.arguments.end());
        return BuildSteps::command(toolchain.cmake, std::move(all));
    }

    BuildStep build(
        const Toolchain &toolchain,
        const path_t &folder,
        const std::string &configuration,
        const std::vector<std::string> &arguments = {}
    ) {
        const unsigned jobs = std::max(1u, std::thread::hardware_concurrency());
        std::vector<std::string> all = {
            "--build", folder.string(), "--config", configuration, "-j", std::to_string(jobs)
        };
        all.insert(all.end(), arguments.begin(), arguments.end());
        return BuildSteps::command(toolchain.cmake, std::move(all));
    }

    std::vector<std::string> gameArguments(const BuildRequest &request) {
        switch (request.platform) {
            case ExportPlatform::MacOS: return {"-G", "Xcode"};
            case ExportPlatform::IOSSimulator:
                return {
                    "-G",
                    "Xcode",
                    "-DCMAKE_SYSTEM_NAME=iOS",
                    "-DCMAKE_OSX_SYSROOT=iphonesimulator",
                    "-DCMAKE_OSX_ARCHITECTURES=arm64"
                };
            case ExportPlatform::IOSDevice:
                return {
                    "-G",
                    "Xcode",
                    "-DCMAKE_SYSTEM_NAME=iOS",
                    "-DCMAKE_OSX_SYSROOT=iphoneos",
                    "-DCMAKE_OSX_ARCHITECTURES=arm64"
                };
            case ExportPlatform::Windows: return {"-A", "x64"}; // no -G: cmake takes the newest Visual Studio installed
            case ExportPlatform::Linux:
                return {"-G", "Unix Makefiles", std::string("-DCMAKE_BUILD_TYPE=") + request.gameConfiguration()};
        }
        return {};
    }

    // The project of the game is configured before every build: an IDE lists the sources of a
    // project as it was generated, and a project generated again in the middle of its own build is
    // not read again by that build. What was chosen in Xcode lives in this folder
    // (panda_keep_xcode_choice), so it is not thrown away for another editor or toolchain: it is
    // built from nothing. A folder made for another place cmake does not go on with.
    std::vector<BuildStep> configureGame(const BuildRequest &request, const Toolchain &toolchain) {
        const path_t folder = request.gameFolder();
        const BuildStamp stamp(request);
        const std::string changed = stamp.changeIn(folder);
        const bool moved = changed == BuildStamp::PLACE;
        std::vector<BuildStep> steps;
        if (moved) { steps = stamp.removeStale(folder); }
        steps.push_back(configure(toolchain, request.project / "Export", folder, gameArguments(request)));
        if (!changed.empty() && !moved) {
            steps.push_back(build(toolchain, folder, request.gameConfiguration(), {"--target", "clean"}));
        }
        steps.push_back(stamp.writeTo(folder));
        return steps;
    }

} // namespace

/* ------------------------------ The scripts ------------------------------ */

path_t CMakeBuilder::scriptsFolder(const BuildRequest &request) const {
    // The folders an IDE of cmake takes by itself: one build tree for it and for the editor.
    return request.project / "Scripts" / request.name /
           (request.config == BuildConfig::Debug ? "cmake-build-debug" : "cmake-build-release");
}

std::vector<BuildStep> CMakeBuilder::buildScripts(const BuildRequest &request) const {
    const Toolchain toolchain = findScriptsToolchain(request);
    if (!toolchain.problem.empty()) { return {BuildSteps::failure(toolchain.problem)}; }
    const path_t folder = scriptsFolder(request);
    const std::string configuration = request.config == BuildConfig::Debug ? "Debug" : "RelWithDebInfo";
    const BuildStamp stamp(request);
    std::vector<BuildStep> steps;
    // A tree that is made is configured again by its own build when its files ask for it.
    if (!stamp.isIn(folder)) {
        steps = stamp.removeStale(folder);
        steps.push_back(configure(
            toolchain,
            request.project / "Scripts" / request.name,
            folder,
            {"-DCMAKE_BUILD_TYPE=" + configuration, "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"}
        ));
        steps.push_back(stamp.writeTo(folder));
    }
    steps.push_back(build(toolchain, folder, configuration));
    return steps;
}

/* ------------------------------ The game ------------------------------ */

std::vector<BuildStep> CMakeBuilder::buildGame(const BuildRequest &request) const {
    const Toolchain toolchain = findToolchain(request);
    if (!toolchain.problem.empty()) { return {BuildSteps::failure(toolchain.problem)}; }
    std::vector<BuildStep> steps = configureGame(request, toolchain);
    // A game for a device gets its profile from Apple as Xcode would.
    std::vector<std::string> arguments;
    if (request.platform == ExportPlatform::IOSDevice) { arguments = {"--", "-allowProvisioningUpdates"}; }
    steps.push_back(build(toolchain, request.gameFolder(), request.gameConfiguration(), arguments));
    return steps;
}

path_t CMakeBuilder::builtGame(const BuildRequest &request) const {
    const path_t folder = request.gameFolder();
    switch (request.platform) {
        case ExportPlatform::Windows: return folder / request.gameConfiguration() / (request.name + ".exe");
        case ExportPlatform::Linux: return folder / request.name;
        default: return folder / request.xcodeProduct();
    }
}

std::string CMakeBuilder::ide(ExportPlatform platform) const {
    switch (platform) {
        case ExportPlatform::Windows: return "Visual Studio";
        case ExportPlatform::Linux: return {}; // makefiles
        default: return "Xcode";
    }
}

std::vector<BuildStep> CMakeBuilder::openGame(const BuildRequest &request) const {
    const Toolchain toolchain = findToolchain(request);
    if (!toolchain.problem.empty()) { return {BuildSteps::failure(toolchain.problem)}; }
    std::vector<BuildStep> steps = configureGame(request, toolchain);
    steps.push_back([folder = request.gameFolder()](BuildRun &run) {
        std::error_code error;
        for (const auto &entry : std::filesystem::directory_iterator(folder, error)) {
            const std::string extension = entry.path().extension().string();
            if (extension == ".xcodeproj" || extension == ".sln" || extension == ".slnx") {
                return BuildSteps::open(entry.path())(run);
            }
        }
        run.say("error: cmake made no project in " + folder.string());
        return false;
    });
    return steps;
}

} // namespace Panda
