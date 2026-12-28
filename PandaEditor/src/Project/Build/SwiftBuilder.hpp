#pragma once

#include "Project/Build/ProjectBuilder.hpp"

namespace Panda {

// A project the tools of Swift build. It is a package (Package.swift) with a product for each:
// `ScriptLibrary`, the library the editor loads, and `Game`. `swift build` makes both; an
// application of macOS or iOS is made by Xcode, of the project of the game in the folder of the
// project: <Name>.xcodeproj, its scheme Game.
class SwiftBuilder final : public ProjectBuilder {
public:
    path_t scriptsFolder(const BuildRequest &request) const override;
    std::vector<BuildStep> buildScripts(const BuildRequest &request) const override;
    std::vector<BuildStep> buildGame(const BuildRequest &request) const override;
    path_t builtGame(const BuildRequest &request) const override;
    std::string ide(ExportPlatform platform) const override;
    std::vector<BuildStep> openGame(const BuildRequest &request) const override;
};

} // namespace Panda
