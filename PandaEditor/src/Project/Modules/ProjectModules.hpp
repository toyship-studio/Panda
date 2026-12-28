#pragma once

#include "Project/Settings/ProjectSettings.hpp"

#include <Panda/Packages/BuiltinModules.hpp>

#include <string>
#include <vector>

namespace Editor {
class EditorExtensions;
}

namespace Panda {

// The editor part of a module, for those that have one: its entry point (EditorPackageEntry.hpp).
// The table is written by PandaEditor/CMakeLists.txt; the modules themselves are builtinModules().
struct ModuleEditorPart final {
    const char *id; // of the module
    void (*entry)(Editor::EditorExtensions &);
};
const std::vector<ModuleEditorPart> &moduleEditorParts();

// The module set of the project (context/plugins.md, "Decisions"): modules are part of the
// distribution, enabling is per project. Every module is on unless its id is in
// "disabledModules" of project.json (ProjectSettings::disabledModules — `disabled` below). A
// module needs its dependencies (module.json): with a dependency disabled or missing from the
// distribution the module is disabled too, with a warning. The set is the truth both for what the
// editor registers and for a game: the cook writes it into the data of the game
// (RuntimeManifest::modules), and its runtime registers it.
class ProjectModules final {
public:
    static bool isEnabled(const std::vector<std::string> &disabled, const std::string &id);
    // The enabled modules of the table with their dependencies satisfied, dependencies first.
    static std::vector<const BuiltinModule *> resolve(const std::vector<std::string> &disabled);
    // Engine parts of the enabled modules on project open (before the asset registry and the world).
    // Returns the number of new contributions (the live world gets pools for the new types —
    // World::prepareComponentTypes on the caller's side). Contributions are not unloaded: a module
    // that is disabled in the opened project but already registered is flagged with a warning.
    static int load(const std::vector<std::string> &disabled);
    // Editor parts of the same set — once there is a host for the parts (the editor coordinator).
    static int loadEditorParts(const std::vector<std::string> &disabled);
    // The ids of the enabled modules, dependencies first: for the data of a game.
    static std::vector<std::string> enabledIds(const std::vector<std::string> &disabled);
    // True when the set differs from the set registered in this session: a module
    // switched on that is not registered, or switched off but registered. Modules are linked
    // statically and contributions are never unloaded, so the change needs a restart of the editor.
    static bool restartNeeded(const std::vector<std::string> &disabled);
    // True when the set has a module this session has not registered yet: it loads when
    // the project opens, without a restart.
    static bool loadNeeded(const std::vector<std::string> &disabled);
};

} // namespace Panda
