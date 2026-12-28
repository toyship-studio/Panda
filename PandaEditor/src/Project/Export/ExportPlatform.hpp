#pragma once

#include <vector>

namespace Panda {

// What a game is exported for.
enum class ExportPlatform { MacOS, IOSSimulator, IOSDevice, Windows, Linux };

// The platforms a game can be made for on this machine, its own first: a Mac makes those of
// Apple, Windows and Linux the one of their own.
const std::vector<ExportPlatform> &exportPlatforms();
const char *exportPlatformTitle(ExportPlatform platform); // as the editor shows it: "iOS Simulator"
// As files name it: the libraries of the engine in the PandaSDK (lib/ios-simulator), the build
// folder of a game (Export/build/ios-simulator-debug), the session of a project.
const char *exportPlatformName(ExportPlatform platform);

} // namespace Panda
