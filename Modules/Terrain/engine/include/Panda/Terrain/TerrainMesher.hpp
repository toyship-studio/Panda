#pragma once

#include "Panda/Renderer/MeshData.hpp"
#include "Panda/Terrain/TerrainData.hpp"

#include <cstdint>

namespace Panda {

namespace TerrainMesher {

    // Mesh of a single chunk of the heightmap grid: vertices are in terrain local coordinates
    // (the entity transform moves the terrain as a whole). Layout — generalVertexLayout.
    MeshData buildChunkMesh(const TerrainData &data, uint32_t chunkX, uint32_t chunkZ);

} // namespace TerrainMesher

} // namespace Panda
