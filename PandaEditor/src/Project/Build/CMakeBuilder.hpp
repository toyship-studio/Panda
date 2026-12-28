#pragma once

#include "Project/Build/ProjectBuilder.hpp"

namespace Panda {

// A project cmake builds: its scripts (Scripts/<Name>/CMakeLists.txt) and its game
// (Export/CMakeLists.txt), one project of cmake each. It is run from conventions and explicit
// arguments alone, without CMake*Presets.json: presets carried the paths of one machine and broke
// the project on another. The game is a project of an IDE — Xcode, Visual Studio — where the
// platform has one; the generator and the compilers of the settings are for the scripts.
class CMakeBuilder final : public ProjectBuilder {
public:
    path_t scriptsFolder(const BuildRequest &request) const override;
    std::vector<BuildStep> buildScripts(const BuildRequest &request) const override;
    std::vector<BuildStep> buildGame(const BuildRequest &request) const override;
    path_t builtGame(const BuildRequest &request) const override;
    std::string ide(ExportPlatform platform) const override;
    std::vector<BuildStep> openGame(const BuildRequest &request) const override;
};

} // namespace Panda
