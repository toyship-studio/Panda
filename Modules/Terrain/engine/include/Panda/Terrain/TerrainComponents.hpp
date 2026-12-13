#pragma once

#include "Panda/Assets/Base/AssetRef.hpp"

namespace Panda {

// Scene wiring: a reference to the asset + overrides of the placement. The landscape data (heights,
// layers, FLORA) lives in the .terrain itself — it is edited in the asset tab (the document model).
struct TerrainComponent final {
    AssetRef<Asset> terrain;  // TerrainAsset (.terrain), empty = not assigned
    AssetRef<Asset> material; // empty = Terrain::Resources::material
    bool physicsEnabled = true; // static heightfield collider in Physics3D

    TerrainComponent() = default;
    TerrainComponent(const TerrainComponent &other) = default;
};

} // namespace Panda
