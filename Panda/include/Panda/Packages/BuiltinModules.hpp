#pragma once

#include <string>
#include <vector>

namespace Panda {

class Extensions;

// A module of the engine (context/plugins.md) and what a program has to know of it. The table is
// written by the build (cmake/modules.cmake) into the library PandaModules, which the editor and
// the runtime link: each of them has every module and registers those the project has enabled.
struct BuiltinModule final {
    const char *id;
    const char *name; // what a person reads: "Physics"
    const char *version;
    void (*engine)(Extensions &);          // its entry point (PackageEntry.hpp)
    std::vector<std::string> dependencies; // ids of the modules it needs (module.json)
    std::vector<std::string> resources;    // its folders of the static resources: "terrain-shaders"
};

const std::vector<BuiltinModule> &builtinModules(); // dependencies first

} // namespace Panda
