#pragma once

#include "Assets/AssetHandlerRuntime.hpp"

#include <Panda/GameLogic/World.hpp>
#include <Panda/Runtime/RuntimeManifest.hpp>
#include <Rain/Coders/BinaryDecoder.hpp>
#include <filesystem>

namespace Panda {

class RuntimeProjectLoader {
public:
    ~RuntimeProjectLoader(); // the engine reads the settings of the project from here no more

    static bool loadManifest(const path_t &runtimeDataPath, RuntimeManifest &manifest);

    bool load(
        const path_t &runtimeDataPath, const RuntimeManifest &manifest, AssetHandlerRuntime &assetHandler, World &world
    );
    bool loadWorldAsset(AssetId worldAssetId, AssetHandlerRuntime &assetHandler, World &world);
    const path_t &getRuntimeDataPath() const;

private:
    bool loadWorldFile(const path_t &worldPath, World &world);

    TypeContext m_projectSettings; // what the manifest says of the project (GameContext::getProjectSettings)
    path_t m_runtimeDataPath;
    Rain::BinaryDecoder m_binaryDecoder;
};

} // namespace Panda
