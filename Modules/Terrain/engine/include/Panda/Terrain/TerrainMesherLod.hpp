#pragma once

#include "Panda/Renderer/MeshData.hpp"
#include "Panda/Terrain/TerrainData.hpp"

#include <glm/glm.hpp>

#include <cstdint>

namespace Panda {

// Far LOD meshes of the terrain: the heightfield decimated to a grid step, with skirts along the
// perimeter (they cover the seams between levels).
namespace TerrainMesherLod {

    // Depth of the skirt going down along the mesh perimeter. The edge of the more detailed level
    // follows the actual heights, while the edge of the neighboring coarser one runs in straight
    // segments through every other node, so a T-junction remains between them. The skirt covers
    // it. A single constant for chunks and tiles: different depths would leave a gap at the
    // core → tier 1 transition.
    constexpr float SKIRT_DEPTH = 3.f;

    // Tile of an LOD ring: a region of chunks [x0, x0+w) × [z0, z0+d) as a single mesh; step —
    // the grid step in cells (must divide CHUNK_CELLS).
    MeshData buildRegionLod(
        const TerrainData &data,
        uint32_t chunkX0,
        uint32_t chunkZ0,
        uint32_t chunksW,
        uint32_t chunksD,
        uint32_t step
    );

    // The height of a far grid node (a data vertex, clamped at the boundary).
    float sampleFar(const TerrainData &data, int vertexX, int vertexZ);

} // namespace TerrainMesherLod

} // namespace Panda
