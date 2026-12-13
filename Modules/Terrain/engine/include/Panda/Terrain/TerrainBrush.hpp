#pragma once

#include "Panda/Terrain/TerrainData.hpp"

#include <cstdint>

namespace Panda {

enum class TerrainBrushMode {
    Raise,   // raise/lower the surface (direction = subtract lowers)
    Flatten, // level to the height of the stroke's start point
    Smooth,  // smooth toward the average of the neighbors
    Paint,   // paint the vertices with a material layer (1..LAYER_COUNT)
};

// Rectangle of the affected grid VERTICES — for chunk invalidation and the undo snapshot of a stroke.
struct TerrainBrushRegion {
    bool touched = false;
    uint32_t minX = 0;
    uint32_t minZ = 0;
    uint32_t maxX = 0;
    uint32_t maxZ = 0;

    void extendVertex(uint32_t x, uint32_t z);
    void extendRegion(const TerrainBrushRegion &other);
};

// Relief brushes — paint-flow: applyTick is called every frame of a held stroke,
// the edit amount = strength × deltaTime × falloff (smoothstep toward the circle edge).
// A pure function over the data: applying to meshes/undo is up to the caller.
namespace TerrainBrush {

    // centerX/centerZ — the brush point in terrain local coordinates (meters);
    // targetHeight — the Flatten target (the height of the stroke's start point), ignored by the
    // other modes.
    TerrainBrushRegion applyTick(
        TerrainData &data,
        TerrainBrushMode mode,
        bool subtract,
        float centerX,
        float centerZ,
        float radius,
        float strength,
        float targetHeight,
        float deltaTime
    );

    // The painted flora brush: a continuous density of an RGBA mask channel (add/erase), paint-flow
    // strength × deltaTime × falloff — the soft edge of a stroke gives a natural thinning of plants.
    TerrainBrushRegion applyFloraPaint(
        TerrainData &data,
        float centerX,
        float centerZ,
        float radius,
        uint32_t channel,
        bool erase,
        float strength,
        float deltaTime
    );

    // Painting with a material layer — a soft brush: at a node of the layer grid the layer takes
    // strength × deltaTime × falloff of what the other layers hold, and they give way in their
    // proportions. The fractions left at the rim of a stroke are its smooth outline.
    TerrainBrushRegion applyPaint(
        TerrainData &data,
        float centerX,
        float centerZ,
        float radius,
        uint8_t layer,
        float strength,
        float deltaTime
    );

    const char *modeName(TerrainBrushMode mode);

} // namespace TerrainBrush

} // namespace Panda
