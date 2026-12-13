#include "Panda/Terrain/TerrainMesherLod.hpp"
#include "Panda/Terrain/TerrainResources.hpp"
#include "Panda/Terrain/TerrainVertex.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Panda {

namespace TerrainMesherLod {

    namespace {

        // Triangulator of a heightfield grid with skirts: a rectangular grid cellsGX×cellsGZ, the
        // heights come as a ready padded lattice ((cellsGX+3)×(cellsGZ+3), a margin of ±1 node for
        // the normals).
        MeshData triangulateGrid(
            const TerrainData &data,
            float originX,
            float originZ,
            float stepMeters,
            uint32_t cellsGX,
            uint32_t cellsGZ,
            const float *paddedHeights
        ) {
            const uint32_t pointsX = cellsGX + 1;
            const uint32_t pointsZ = cellsGZ + 1;
            const uint32_t paddedX = pointsX + 2;
            auto height = [&](int gx, int gz) {
                return paddedHeights[static_cast<size_t>(gz + 1) * paddedX + (gx + 1)];
            };
            const float cellSize = data.cellSize;
            auto makeVertex = [&](const glm::vec3 &position, const glm::vec3 &normal) {
                return TerrainVertex(position, normal, data.splatUV(position.x / cellSize, position.z / cellSize));
            };

            std::vector<TerrainVertex> vertices;
            std::vector<uint32_t> indices;
            vertices.reserve(static_cast<size_t>(pointsX) * pointsZ * 2);
            auto addTriangle = [&](uint32_t a, uint32_t b, uint32_t c) {
                indices.emplace_back(a);
                indices.emplace_back(b);
                indices.emplace_back(c);
            };

            // The top grid: the vertex of a node is its index (winding as in the chunk mesher:
            // the front face is up).
            for (uint32_t gz = 0; gz < pointsZ; gz++) {
                for (uint32_t gx = 0; gx < pointsX; gx++) {
                    const int x = static_cast<int>(gx);
                    const int z = static_cast<int>(gz);
                    const glm::vec3 normal = glm::normalize(glm::vec3(
                        (height(x - 1, z) - height(x + 1, z)) / (2.f * stepMeters), 1.f,
                        (height(x, z - 1) - height(x, z + 1)) / (2.f * stepMeters)
                    ));
                    vertices.emplace_back(makeVertex(
                        glm::vec3(originX + gx * stepMeters, height(x, z), originZ + gz * stepMeters), normal
                    ));
                }
            }
            for (uint32_t gz = 0; gz < cellsGZ; gz++) {
                for (uint32_t gx = 0; gx < cellsGX; gx++) {
                    const uint32_t v00 = gz * pointsX + gx;
                    const uint32_t v01 = (gz + 1) * pointsX + gx;
                    const uint32_t v10 = gz * pointsX + gx + 1;
                    const uint32_t v11 = (gz + 1) * pointsX + gx + 1;
                    addTriangle(v00, v01, v11);
                    addTriangle(v11, v10, v00);
                }
            }

            // Skirts along the perimeter: a ribbon going down, DOUBLE-SIDED. A one-sided ribbon
            // covers only half of the T-junctions: its face looks inside its own mesh, so with
            // MIREN_STATE_CULL_FACE only the skirt of the mesh nearer to the camera is visible. It
            // hangs down from its edge and covers the hole only when the near edge is HIGHER than
            // the far one; where the far edge is higher, the hole lies above the edge of the near
            // one, and only the skirt of the far mesh could cover it — but that one is culled. This
            // caused hairline gaps of 1–2 pixels at the seams. Flipping the winding would only swap
            // the halves, so the ribbon is drawn from both sides (the same vertices, +6 indices).
            auto addSkirt = [&](uint32_t a, uint32_t b, const glm::vec3 &outNormal) {
                const glm::vec3 drop(0.f, SKIRT_DEPTH, 0.f);
                const glm::vec3 positionA = vertices[a].pos; // by value: the vector grows below
                const glm::vec3 positionB = vertices[b].pos;
                const uint32_t topA = static_cast<uint32_t>(vertices.size());
                vertices.emplace_back(makeVertex(positionA, outNormal));
                vertices.emplace_back(makeVertex(positionB, outNormal));
                vertices.emplace_back(makeVertex(positionA - drop, outNormal));
                vertices.emplace_back(makeVertex(positionB - drop, outNormal));
                const uint32_t topB = topA + 1;
                const uint32_t bottomA = topA + 2;
                const uint32_t bottomB = topA + 3;
                addTriangle(topA, bottomB, bottomA);
                addTriangle(topA, topB, bottomB);
                addTriangle(topA, bottomA, bottomB); // the back side of the same quads
                addTriangle(topA, bottomB, topB);
            };
            const auto node = [&](uint32_t gx, uint32_t gz) { return gz * pointsX + gx; };
            for (uint32_t gx = 0; gx < cellsGX; gx++) {
                addSkirt(node(gx + 1, 0), node(gx, 0), glm::vec3(0.f, 0.f, -1.f)); // north edge
                addSkirt(node(gx, cellsGZ), node(gx + 1, cellsGZ), glm::vec3(0.f, 0.f, 1.f)); // south
            }
            for (uint32_t gz = 0; gz < cellsGZ; gz++) {
                addSkirt(node(0, gz), node(0, gz + 1), glm::vec3(-1.f, 0.f, 0.f)); // west edge
                addSkirt(node(cellsGX, gz + 1), node(cellsGX, gz), glm::vec3(1.f, 0.f, 0.f)); // east
            }

            const uint32_t vertexBufferSize = static_cast<uint32_t>(vertices.size() * sizeof(TerrainVertex));
            Foundation::Memory vertexMemory = Foundation::Memory::copying(vertices.data(), vertexBufferSize);
            Foundation::Memory indexMemory =
                Foundation::Memory::copying(indices.data(), indices.size() * sizeof(uint32_t));
            return MeshData(
                Terrain::Resources::vertexLayout, vertexMemory, vertexBufferSize, indexMemory,
                static_cast<uint32_t>(indices.size())
            );
        }

    } // namespace

    float sampleFar(const TerrainData &data, int vertexX, int vertexZ) {
        const uint32_t x = static_cast<uint32_t>(std::clamp(vertexX, 0, static_cast<int>(data.cellsX)));
        const uint32_t z = static_cast<uint32_t>(std::clamp(vertexZ, 0, static_cast<int>(data.cellsZ)));
        return data.heightAt(x, z);
    }

    MeshData buildRegionLod(
        const TerrainData &data,
        uint32_t chunkX0,
        uint32_t chunkZ0,
        uint32_t chunksW,
        uint32_t chunksD,
        uint32_t step
    ) {
        const float chunkMeters = TerrainData::CHUNK_CELLS * data.cellSize;
        const uint32_t stepCells = std::max(1u, step);
        const uint32_t cellsGX = chunksW * TerrainData::CHUNK_CELLS / stepCells;
        const uint32_t cellsGZ = chunksD * TerrainData::CHUNK_CELLS / stepCells;
        const int baseVertexX = static_cast<int>(chunkX0 * TerrainData::CHUNK_CELLS);
        const int baseVertexZ = static_cast<int>(chunkZ0 * TerrainData::CHUNK_CELLS);
        // The padded lattice of heights: a margin of one node around the grid for the normals.
        const uint32_t paddedX = cellsGX + 3;
        const uint32_t paddedZ = cellsGZ + 3;
        std::vector<float> heights(static_cast<size_t>(paddedX) * paddedZ);
        for (int gz = -1; gz <= static_cast<int>(cellsGZ) + 1; gz++) {
            for (int gx = -1; gx <= static_cast<int>(cellsGX) + 1; gx++) {
                heights[static_cast<size_t>(gz + 1) * paddedX + (gx + 1)] = sampleFar(
                    data, baseVertexX + gx * static_cast<int>(stepCells), baseVertexZ + gz * static_cast<int>(stepCells)
                );
            }
        }
        return triangulateGrid(
            data, chunkX0 * chunkMeters, chunkZ0 * chunkMeters, stepCells * data.cellSize, cellsGX, cellsGZ,
            heights.data()
        );
    }

} // namespace TerrainMesherLod

} // namespace Panda
