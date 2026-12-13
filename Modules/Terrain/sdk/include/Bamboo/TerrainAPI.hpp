#pragma once

#include "Bamboo/Base.hpp"

#include <cstdint>
#include <vector>

namespace Bamboo {

// Terrain access for entities with a terrain component. All coordinates are WORLD-space (the
// engine converts to terrain-local internally). An edit remeshes the affected chunks and updates
// the physics (the heightfield shape, waking the bodies above) by itself.
namespace TerrainAPI {

    struct Info {
        uint32_t cellsX = 0;
        uint32_t cellsZ = 0;
        float cellSize = 1.f;
    };

    bool getInfo(EntityHandle terrainEntity, Info &outInfo);

    // Top surface under (x, z): world height and normal. False — outside the terrain.
    bool sampleSurface(EntityHandle terrainEntity, float x, float z, float &outHeight, Vec3 &outNormal);

    // Ray vs terrain surface. False — no hit within maxDistance.
    bool raycast(
        EntityHandle terrainEntity,
        Vec3 origin,
        Vec3 direction,
        float maxDistance,
        Vec3 &outPoint,
        Vec3 &outNormal
    );

    // Heights of an inclusive VERTEX rectangle [min..max], (z, x) order.
    bool setHeights(
        EntityHandle terrainEntity,
        uint32_t minX,
        uint32_t minZ,
        uint32_t maxX,
        uint32_t maxZ,
        const float *heights
    );
    bool getHeights(
        EntityHandle terrainEntity,
        uint32_t minX,
        uint32_t minZ,
        uint32_t maxX,
        uint32_t maxZ,
        std::vector<float> &outHeights
    );

} // namespace TerrainAPI

} // namespace Bamboo
