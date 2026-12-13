#pragma once

#include "Panda/ScriptEngine/ABI/ScriptManifest.hpp"

#include <cstdint>

// Terrain function table for scripts — a named contribution table (ScriptHostApi::
// hostApiTable_Find("terrain", TERRAIN_HOST_API_VERSION)); the SDK side is Bamboo::TerrainAPI.
// Entities with a terrain component. All coordinates are WORLD coordinates (the conversion to
// terrain local space is done by the engine; for a rotated terrain "height" is along its local
// vertical). The calls return 0 on failure. An edit remeshes the affected chunks itself and
// updates the physics (the heightfield shape + wake-up).
namespace Panda::Scripting {

constexpr const char *TERRAIN_HOST_API_NAME = "terrain";
constexpr uint32_t TERRAIN_HOST_API_VERSION = 2;

using TerrainSampleSurfaceFn =
    uint32_t (*)(Handle entityHandle, float x, float z, float *outHeight, float *outNormal3);
using TerrainRaycastFn = uint32_t (*)(
    Handle entityHandle, const float *origin3, const float *direction3, float maxDistance,
    float *outPoint3, float *outNormal3
);
using TerrainGetInfoFn =
    uint32_t (*)(Handle entityHandle, uint32_t *outCellsX, uint32_t *outCellsZ, float *outCellSize);
// Rectangle of VERTEX heights [min..max] inclusive, order (z, x).
using TerrainSetHeightsFn = uint32_t (*)(
    Handle entityHandle, uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ,
    const float *heights
);
using TerrainGetHeightsFn = uint32_t (*)(
    Handle entityHandle, uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ,
    float *outHeights, uint32_t capacity
);

struct TerrainHostApi final {
    uint32_t version = TERRAIN_HOST_API_VERSION;
    TerrainSampleSurfaceFn sampleSurface = nullptr;
    TerrainRaycastFn raycast = nullptr;
    TerrainGetInfoFn getInfo = nullptr;
    TerrainSetHeightsFn setHeights = nullptr;
    TerrainGetHeightsFn getHeights = nullptr;
};

} // namespace Panda::Scripting
