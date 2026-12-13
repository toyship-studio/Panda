#pragma once

#include "Panda/Assets/Base/Asset.hpp"

namespace Panda {

class Extensions;

namespace Terrain {

    // Module passport from module.json (via the build) — for PackageLoader::loadStatic of the hosts
    // that link the terrain statically.
    extern const char *const MODULE_ID;
    extern const char *const MODULE_VERSION;

    // The terrain asset kind: the id is persisted in .pmeta and the runtime registry — do not
    // change.
    inline const AssetType ASSET_TYPE{9};

    // Contributions of the terrain to the engine registries: the terrain component type, the
    // .terrain asset kind (one format for the editor and the runtime) and a world system (the
    // terrains' frame, crowns for the occlusion volume, static physics bodies). The terrain is an
    // in-tree plugin (context/plugins.md, stage 0): called by the application at startup, before
    // the first world.
    void registerExtensions(Extensions &extensions);

} // namespace Terrain

} // namespace Panda
