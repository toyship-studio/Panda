#include "Project/Build/ProjectBuilder.hpp"

#include "Project/Build/CMakeBuilder.hpp"
#include "Project/Build/SwiftBuilder.hpp"
#include "Project/System/ProjectLanguages.hpp"
#include "Project/System/SystemTools.hpp"

#include <Panda/Base/Version.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <utility>

namespace Panda {

const ProjectBuilder &ProjectBuilder::of(const ProjectLanguage *language) {
    static const CMakeBuilder s_cmake;
    static const SwiftBuilder s_swift;
    if (language != nullptr && language->build == "swift") { return s_swift; }
    return s_cmake;
}

std::optional<path_t> BuildRequest::tool() const {
    return SystemTools::findExecutable(toolchain.commandOf(language->tool));
}

path_t BuildRequest::gameFolder() const {
    return project / "Export" / "build" /
           (std::string(exportPlatformName(platform)) + (config == BuildConfig::Debug ? "-debug" : "-release"));
}

const char *BuildRequest::gameConfiguration() const {
    return config == BuildConfig::Debug ? "Debug" : "Release";
}

path_t BuildRequest::xcodeProduct() const {
    const char *sdk = platform == ExportPlatform::IOSSimulator ? "-iphonesimulator"
                      : platform == ExportPlatform::IOSDevice  ? "-iphoneos"
                                                               : "";
    return path_t(std::string(gameConfiguration()) + sdk) / (name + ".app");
}

/* ------------------------------ BuildStamp ------------------------------ */

namespace {

    constexpr const char *STAMP_FILE = "panda-build.txt";

    std::string readStamp(const path_t &folder) {
        std::ifstream file(folder / STAMP_FILE);
        return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    }

    // One name for a folder, whatever links led to it.
    std::string placeOf(const path_t &folder) {
        std::error_code error;
        return std::filesystem::weakly_canonical(folder, error).string();
    }

} // namespace

BuildStamp::BuildStamp(const BuildRequest &request) {
    const EditorToolchainSettings &toolchain = request.toolchain;
    const std::string tool = request.language != nullptr ? toolchain.commandOf(request.language->tool) : std::string();
    // An editor is updated in place: the SDK of the new one is where the one of the old was, and
    // its files may be older than what was compiled with the old one.
    m_text = std::string(PLACE) + "=" + placeOf(request.project) + "\neditor=" + ENGINE_VERSION + "." +
             std::to_string(ENGINE_BUILD_NUMBER) + "\nPandaSDK=" + placeOf(request.sdk) +
             "\ntoolchain=" + toolchain.cmake + ";" + toolchain.generator + ";" + toolchain.cCompiler + ";" +
             toolchain.cxxCompiler + ";" + tool + "\n";
}

std::string BuildStamp::changeIn(const path_t &folder) const {
    const std::string written = readStamp(folder);
    if (written.empty()) { return {}; }
    std::istringstream now(m_text), then(written);
    std::string line, former;
    while (std::getline(now, line)) {
        std::getline(then, former);
        if (line != former) { return line.substr(0, line.find('=')); }
        former.clear();
    }
    return {};
}

bool BuildStamp::isIn(const path_t &folder) const {
    return readStamp(folder) == m_text;
}

std::vector<BuildStep> BuildStamp::removeStale(const path_t &folder) const {
    const std::string changed = changeIn(folder);
    if (changed.empty()) { return {}; }
    return {BuildSteps::removeFolder(folder, "The " + changed + " changed: the build folder is made again.")};
}

BuildStep BuildStamp::writeTo(path_t folder) const {
    return [file = std::move(folder) / STAMP_FILE, text = m_text](BuildRun &) {
        std::ofstream(file, std::ios::trunc) << text;
        return true;
    };
}

} // namespace Panda
