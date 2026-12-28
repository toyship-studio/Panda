#include "Project/Build/SwiftBuilder.hpp"

#include "Project/System/ProjectLanguages.hpp"
#include "Project/System/SystemTools.hpp"

#include <Panda/ScriptEngine/ScriptEngine.hpp>

#include <filesystem>
#include <memory>

namespace Panda {

namespace {

    bool isXcodeBuild(ExportPlatform platform) {
        return platform != ExportPlatform::Windows && platform != ExportPlatform::Linux;
    }

    // What a package a project depends on brings to run: its resources and its libraries.
    bool isNeededToRun(const path_t &product) {
        for (const char *extension : {".bundle", ".resources", ".framework", ".dylib", ".so", ".dll"}) {
            if (product.extension() == extension) { return true; }
        }
        return false;
    }

    // `swift build` of one product, `more` being arguments of its own; `scratch` is its build folder.
    // What is made — `file`, as swift names it — is put to `into`, with what its packages bring next
    // to it.
    std::vector<BuildStep> buildProduct(
        const BuildRequest &request,
        const path_t &scratch,
        const std::string &product,
        const std::string &file,
        const path_t &into,
        const std::vector<std::string> &more = {}
    ) {
        const std::optional<path_t> swift = request.tool();
        if (!swift) { return {BuildSteps::failure(request.language->toolHint)}; }
        std::vector<std::string> arguments = {
            "build",
            "--package-path",
            request.project.string(),
            "-c",
            request.config == BuildConfig::Debug ? "debug" : "release",
            "--product",
            product
        };
        arguments.insert(arguments.end(), more.begin(), more.end());

        const BuildStamp stamp(request);
        std::vector<BuildStep> steps = stamp.removeStale(scratch);
        // Where swift puts what it builds, as it says itself. A product of before goes: swift does
        // not know that a library of the PandaSDK it is linked with has changed.
        const auto products = std::make_shared<path_t>();
        std::vector<std::string> question = arguments;
        question.push_back("--show-bin-path");
        steps.push_back([swift = *swift, question, products, file](BuildRun &run) {
            std::vector<std::string> lines;
            const bool answered = SystemTools::runCommand(
                swift, question, {}, [&lines](std::string_view line) { lines.emplace_back(line); }, &run.cancelRequested
            );
            if (!answered || lines.empty()) {
                for (std::string &line : lines) { run.say(std::move(line)); }
                return false;
            }
            *products = lines.back();
            std::error_code error;
            std::filesystem::remove(*products / file, error);
            return true;
        });
        steps.push_back(BuildSteps::command(*swift, arguments));
        steps.push_back(stamp.writeTo(scratch));
        steps.push_back([products, file, into](BuildRun &run) {
            std::error_code error;
            for (const auto &entry : std::filesystem::directory_iterator(*products, error)) {
                const path_t name = entry.path().filename();
                if (name == file || !isNeededToRun(name)) { continue; }
                if (!BuildSteps::copy(entry.path(), into.parent_path() / name)(run)) { return false; }
            }
            return BuildSteps::copy(*products / file, into)(run);
        });
        return steps;
    }

} // namespace

/* ------------------------------ The scripts ------------------------------ */

path_t SwiftBuilder::scriptsFolder(const BuildRequest &request) const {
    return request.project / ".build"; // the one swift takes by itself: a shell and an editor of code share it
}

std::vector<BuildStep> SwiftBuilder::buildScripts(const BuildRequest &request) const {
    static constexpr const char *PRODUCT = "ScriptLibrary";
    const path_t file = ScriptEngine::libraryFilePath({{}, PRODUCT, {}}).filename();
    const path_t library =
        ScriptEngine::libraryFilePath({request.project / "Scripts" / request.name / "bin", request.name, {}});
    return buildProduct(request, scriptsFolder(request), PRODUCT, file.string(), library);
}

/* ------------------------------ The game ------------------------------ */

std::vector<BuildStep> SwiftBuilder::buildGame(const BuildRequest &request) const {
    const path_t folder = request.gameFolder();
    if (!isXcodeBuild(request.platform)) {
        const bool windows = request.platform == ExportPlatform::Windows;
        const path_t scratch = folder / ".build";
        std::vector<std::string> more = {"--scratch-path", scratch.string()};
        if (!windows) { more.emplace_back("--static-swift-stdlib"); } // a game brings what it needs of Swift
        std::vector<BuildStep> steps =
            buildProduct(request, scratch, "Game", windows ? "Game.exe" : "Game", builtGame(request), more);
        steps.push_back(BuildSteps::copy(request.project / ".Panda" / "Cooked" / "Data", folder / "Data"));
        return steps;
    }
    const BuildStamp stamp(request);
    std::vector<BuildStep> steps = stamp.removeStale(folder);
    const char *destination = request.platform == ExportPlatform::IOSSimulator ? "generic/platform=iOS Simulator"
                              : request.platform == ExportPlatform::IOSDevice  ? "generic/platform=iOS"
                                                                               : "generic/platform=macOS";
    // Whether the plugins and the macros of a package may run is a question of the window of Xcode:
    // here it would fail the build. `swift build` runs them without one too.
    std::vector<std::string> arguments = {
        "build",
        "-project",
        (request.project / (request.name + ".xcodeproj")).string(),
        "-scheme",
        "Game",
        "-configuration",
        request.gameConfiguration(),
        "-destination",
        destination,
        "-derivedDataPath",
        folder.string(),
        "-skipPackagePluginValidation",
        "-skipMacroValidation"
    };
    // A game for a device gets its profile from Apple as Xcode would.
    if (request.platform == ExportPlatform::IOSDevice) { arguments.emplace_back("-allowProvisioningUpdates"); }
    steps.push_back(BuildSteps::command("/usr/bin/xcodebuild", std::move(arguments)));
    steps.push_back(stamp.writeTo(folder));
    return steps;
}

path_t SwiftBuilder::builtGame(const BuildRequest &request) const {
    const path_t folder = request.gameFolder();
    switch (request.platform) {
        case ExportPlatform::Windows: return folder / (request.name + ".exe");
        case ExportPlatform::Linux: return folder / request.name;
        default: return folder / "Build" / "Products" / request.xcodeProduct();
    }
}

std::string SwiftBuilder::ide(ExportPlatform platform) const {
    return isXcodeBuild(platform) ? "Xcode" : "";
}

std::vector<BuildStep> SwiftBuilder::openGame(const BuildRequest &request) const {
    return {BuildSteps::open(request.project / (request.name + ".xcodeproj"))};
}

} // namespace Panda
