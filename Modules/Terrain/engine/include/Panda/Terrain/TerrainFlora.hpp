#pragma once

#include "Panda/Assets/Base/AssetRef.hpp"
#include "Panda/Assets/TextureAsset.hpp"
#include "Panda/Renderer/FloraCrown.hpp"
#include "Panda/Renderer/FloraLeafFall.hpp"
#include "Panda/Renderer/InstancedModel.hpp"
#include "Panda/Renderer/OcclusionVolume.hpp"
#include "Panda/Terrain/FloraDistances.hpp"
#include "Panda/Terrain/FloraSettings.hpp"
#include "Panda/Terrain/FloraPoints.hpp"
#include "Panda/Terrain/TerrainData.hpp"

#include <Miren/Base.hpp>
#include <glm/glm.hpp>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace Panda {

class FloraImposter;
class Renderer3D;
class RuntimeMesh;
class TerrainFarView;

// The far look of the terrain: the maps of the far grass (TerrainFarView; empty — nothing is
// baked or nothing grows) and the distances over which the ground crossfades into its far look —
// where the grass thins out. TerrainAsset::render puts this into the runtime slots of the
// terrain material.
struct FloraFarView {
    AssetRef<TextureAsset> above;
    AssetRef<TextureAsset> side;
    AssetRef<TextureAsset> extra;
    glm::vec4 uv = glm::vec4(1.f, 1.f, 0.f, 0.f); // UV of the splatmap → UV of the maps
    float fadeStart = 1000000.f;
    float fadeEnd = 2000000.f;
};

// Rendering of the terrain vegetation: a grid of blocks of BLOCK_SIZE × BLOCK_SIZE m. The grass
// of a block is a deterministic scattering of the layer (a jittered grid of cells + hash,
// probability = placement weight) or, for a layer placed by points, its points within the block;
// the trees of a block are the tree points within its area. What stands at a point is the model
// of the layer (InstancedModel): an imported mesh, or — for a tree layer — the meshes of a
// prefab.
//
// A draw is a stream of instances, and what a stream is cut by follows how thick the plants
// stand. Grass is thousands of plants per block: a block keeps a static stream per layer and is
// one draw of it — the block is the chunk. Trees are a few per block and of many kinds: a block
// keeps where they stand, and a pass draws the trees of a layer in its sight as ONE stream made
// for the frame — a draw per mesh of a kind of tree, not per block it stands in. The billboards
// of the far zone are thousands per superblock again: static streams. The leaves the trees near
// the camera drop (FloraLeafFall) are one more stream of the frame per kind that sheds now.
//
// It serializes nothing of its own. Lives inside TerrainAsset.
class TerrainFlora {
public:
    TerrainFlora();
    ~TerrainFlora();
    TerrainFlora(const TerrainFlora &) = delete;
    TerrainFlora &operator=(const TerrainFlora &) = delete;

    // The ranges of the world graphics — before each pass (farView / render / shadows read them).
    void setDistances(const FloraDistances &distances) {
        m_distances = distances;
    }

    // The far look for what the terrain holds now (the bake of its maps is driven from here).
    FloraFarView farView(const FloraSettings &settings, const TerrainData &data, const FloraPoints &grassPoints);

    // Full invalidation (resize/heightmap import/replacement of all points).
    void invalidate();
    // Regional invalidation from the brush (relief, soil, grass mask, points): only the blocks
    // covering the range of terrain grid VERTICES are rebuilt, and the far look of that ground.
    void invalidateRegion(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ, float cellSize);

    // Incrementally builds the missing blocks around the camera (with a per-frame budget), culls
    // by distance and frustum, submits the visible blocks with instanced draw calls. DEFAULT pass
    // only.
    void render(
        Renderer3D &renderer,
        const FloraSettings &settings,
        const TerrainData &data,
        const FloraPoints &trees,
        const FloraPoints &grassPoints,
        const glm::vec3 &localCameraPosition, // in terrain local space
        const glm::vec4 *frustumPlanes,       // 5 planes in terrain local space or nullptr
        glm::mat4 &transform
    );
    // Depth pass of a shadow cascade: trees, their billboards and the grass Mesh layers with
    // castShadows — over the already resident blocks, culling by the cascade frustum. Builds nothing.
    void renderShadowCasters(
        Renderer3D &renderer,
        const FloraSettings &settings,
        const glm::vec3 &localCameraPosition,
        const glm::vec4 *frustumPlanes,
        glm::mat4 &transform
    );

    // Tree crowns within a local AABB (occlusion volume): the crown ellipsoid is the upper 2/3
    // of the mesh AABB × the point's scale × the layer's canopyDensity; transform — into the world.
    void collectOccluders(
        const FloraSettings &settings,
        const TerrainData &data,
        const FloraPoints &trees,
        const glm::vec3 &localMin,
        const glm::vec3 &localMax,
        const glm::mat4 &transform,
        std::vector<Occluder> &out
    ) const;
    // The crown cache is stale (the trees were edited by the brush): it is reset once per stroke,
    // not per tick.
    void invalidateOccluders() {
        m_occluderCache.clear();
    }
    // Content version (++ on invalidate and on a change of the layer settings).
    uint64_t contentVersion() const {
        return m_version;
    }

    static constexpr float BLOCK_SIZE = FloraPoints::CELL_SIZE; // block = cell of the points
    static constexpr int FADE_BUCKETS = 16; // quanta of prefix thinning by the fade threshold
    // Billboards are collected on a COARSE grid (regular blocks live only up to the tree range).
    // A billboard is a quad — a stream of thousands costs the GPU nothing — while a draw costs
    // the same whatever it holds: the cell is as large as a rebuild after an edit of its trees
    // allows, so that a forest of many kinds is a few draws per kind. The cap of the zone —
    // FloraDistances::imposter.
    static constexpr float SUPER_BLOCK_SIZE = 1024.f;
    // The cell of the crown cache of the occlusion volume: a chunk of the volume reads the crowns
    // of the cells it touches, so the cell is of the order of a chunk.
    static constexpr float OCCLUDER_CELL_SIZE = 256.f;

    // Statistics of the last frame (summed over the terrains; read and zeroed by the editor).
    struct FrameStats {
        uint32_t visibleBlocks = 0;
        uint32_t instances = 0;
        uint32_t rebuilds = 0;
    };
    static FrameStats consumeFrameStats();

private:
    // Radius of the imposter zone: up to the edge of the world, but not farther than the cap
    // (FloraDistances::imposter).
    float imposterRange() const;

    // A buffer of mat4 instances (a grass Mesh layer, trees, the billboards of a superblock).
    struct MeshInstances {
        Miren::VertexBufferHandle buffer{MIREN_INVALID_HANDLE};
        uint32_t count = 0;
    };
    // Instances of one grass layer inside a block.
    struct GrassBlock {
        // Tuft: the tufts sorted by the fade threshold in descending order;
        // prefixCounts[k] = how many of the first instances have a threshold >= k/FADE_BUCKETS.
        // A far block draws only the surviving prefix.
        Miren::VertexBufferHandle tufts{MIREN_INVALID_HANDLE};
        uint16_t prefixCounts[FADE_BUCKETS + 1] = {};
        MeshInstances mesh; // the Mesh kind
    };
    struct Block {
        std::vector<GrassBlock> grass; // in sync with settings.grass
        // Where the trees of each layer stand (terrain local space); in sync with settings.trees.
        std::vector<std::vector<glm::mat4>> trees;
        uint64_t builtVersion = 0;        // 0 = not built; != m_version = stale
        // An edit under the brush: a rebuild is needed, but the contents are VALID and are drawn
        // until replaced (builtVersion must not be zeroed — the block would disappear from the
        // frame for the duration of the queue).
        bool dirty = false;
        uint32_t visibleStamp = 0; // the frame in which the block is already counted as visible
        float minY = 0.f;          // vertical AABB of the roots
        float maxY = 0.f;
    };
    // A superblock of the imposter zone: tree billboards over an area of SUPER_BLOCK_SIZE² (the
    // near ones are collapsed by the vertex shader by the threshold of the mesh zone).
    struct SuperBlock {
        std::vector<MeshInstances> trees; // in sync with settings.trees
        uint64_t builtVersion = 0;
        float minY = 0.f;
        float maxY = 0.f;
    };

    // What stands at the points of a layer, with what the blocks need of its box. A model
    // stands on its origin — the origin of an imported mesh, the root of a prefab (its colliders
    // are placed from the same point): what its author put below the origin is in the ground.
    struct LayerModel {
        InstancedModel model;  // empty — not assigned, still loading, or it draws nothing
        float height = 2.f;    // above the origin
        float depth = 0.f;     // below it
        float halfWidth = 1.f; // from the vertical through the origin
        FloraCrown crown;      // its foliage as a volume (the crowns of the Occlusion Volume)
        FloraLeafFall leafFall; // the leaves that crown drops, on their way down
    };
    struct GrassRender {
        // Tuft: the shape of a tuft (depends on brownian). One for the layer — a block is one
        // draw; the tufts differ by what the vertex shader gives each of them (turn, tilt,
        // tone, stiffness).
        std::unique_ptr<RuntimeMesh> tuft;
        float builtBrownian = -1.f;
        LayerModel model; // Mesh
    };
    // What the blocks were built for: a change of any field = a rebuild.
    struct GrassKey {
        uint32_t id = 0; // the scattering pattern and the points of the layer go by it
        uint32_t kind = 0;
        uint32_t placement = 0;
        uint32_t maskChannel = 0;
        uint64_t modelStamp = 0; // of the LOADED mesh: a block holds the streams of its model
        float density = 0.f;
        float spacing = 0.f;
        uint32_t soilLayer = 0;
        float minHeight = 0.f;
        float maxHeight = 0.f;
        float maxSlopeDeg = 0.f;
        float noiseCoverage = 0.f;
        float scaleMin = 0.f;
        float scaleMax = 0.f;
        bool enabled = false;

        bool operator==(const GrassKey &other) const;
    };
    struct TreeKey {
        uint32_t id = 0;
        uint64_t modelStamp = 0; // of the LOADED mesh or prefab: its places are baked into the matrices
        bool imposter = false;

        bool operator==(const TreeKey &other) const {
            return id == other.id && modelStamp == other.modelStamp && imposter == other.imposter;
        }
    };

    void ensureLayout();
    void ensureLayerResources(const FloraSettings &settings);
    void ensureGrid(const TerrainData &data);
    void syncKeys(const FloraSettings &settings);
    static void releaseInstances(MeshInstances &instances);
    void releaseBlock(Block &block);
    void releaseSuperBlock(SuperBlock &block);
    void releaseAllBlocks();
    void rebuildBlock(
        Block &block, uint32_t blockX, uint32_t blockZ, const FloraSettings &settings,
        const TerrainData &data, const FloraPoints &trees, const FloraPoints &grassPoints
    );
    void rebuildSuperBlock(
        SuperBlock &block, uint32_t superX, uint32_t superZ, const FloraSettings &settings,
        const TerrainData &data, const FloraPoints &trees
    );
    // Whether the plants of a layer in a block are in reach of the camera and in the frustum of
    // the pass: the box of the block is the ground of its plants, what a plant of the model has
    // above and below its origin and how far it reaches past the block to the sides — its width
    // and `margin` more (the leaves the wind takes from the crowns).
    bool blockInSight(
        const Block &block, int blockX, int blockZ, const LayerModel &layerModel, float scaleMax, float drawDistance,
        const glm::vec3 &localCameraPosition, const glm::vec4 *frustumPlanes, float margin = 0.f
    ) const;
    // The blocks of a grass Mesh layer in reach and in the frustum, a draw of the stream of
    // each — shared by the scene and the shadow depth pass: one and the same model in both.
    void submitGrassMeshBlocks(
        Renderer3D &renderer, size_t layerIndex, float drawDistance, float scaleMax,
        const glm::vec3 &localCameraPosition, const glm::vec4 *frustumPlanes, glm::mat4 &transform, bool countStats
    );
    // The tree meshes of a pass: the trees of the blocks in reach and in the frustum, those of a
    // layer as one stream of the frame per place of its model.
    void submitTrees(
        Renderer3D &renderer, const FloraSettings &settings, const glm::vec3 &localCameraPosition,
        const glm::vec4 *frustumPlanes, glm::mat4 &transform, bool countStats
    );
    void submitBillboards(
        Renderer3D &renderer, const TreeLayer &layer, size_t treeIndex, bool shadowPass,
        const glm::vec3 &localCameraPosition, const glm::vec4 *frustumPlanes, glm::mat4 &transform
    );
    void collectOccludersCell(
        const FloraSettings &settings, const TerrainData &data, const FloraPoints &trees,
        int cellX, int cellZ, std::vector<Occluder> &out
    ) const;
    FloraDistances m_distances;
    std::vector<Block> m_blocks; // z * m_blocksX + x
    uint32_t m_blocksX = 0;
    uint32_t m_blocksZ = 0;
    std::vector<SuperBlock> m_superBlocks; // z * m_superBlocksX + x (imposter zone)
    uint32_t m_superBlocksX = 0;
    uint32_t m_superBlocksZ = 0;
    uint32_t m_frameStamp = 0;
    uint64_t m_version = 1; // ++ on invalidate and on a change of the layer settings
    std::vector<GrassKey> m_builtGrass;
    std::vector<TreeKey> m_builtTrees;
    std::vector<GrassRender> m_grassRenders; // in sync with settings.grass
    std::vector<float> m_grassHeights;       // of the plants of each grass layer (farView)
    std::vector<LayerModel> m_treeModels;    // in sync with settings.trees
    std::vector<std::vector<glm::mat4>> m_treesInSight; // of a pass, per tree layer (submitTrees)
    // The trees of the scene pass whose falling leaves may be in sight, per tree layer; a layer
    // that sheds nothing at the year of the frame has none.
    std::vector<std::vector<glm::mat4>> m_treesShedding;
    bool m_treesCutReported = false;                    // the stream that did not fit was reported
    // Crowns for the occlusion volume per cell of OCCLUDER_CELL_SIZE (terrain local space,
    // lazily): the chunks of the volume collect the crowns dozens of times for one area. The
    // stamp is the content version and a hash of the crown settings of the layers.
    struct OccluderCacheEntry {
        uint64_t version = 0;
        uint64_t layersHash = 0;
        std::vector<Occluder> instances; // terrain local space: center, semi-axes without transform scale
    };
    mutable std::unordered_map<uint64_t, OccluderCacheEntry> m_occluderCache;
    std::unique_ptr<TerrainFarView> m_farView;           // the maps of the far grass (lazily)
    std::unique_ptr<FloraImposter> m_imposter;           // tree billboard atlases (lazily)
    Miren::VertexLayoutHandle m_vertexLayout{MIREN_INVALID_HANDLE};   // FloraVertex
    Miren::VertexLayoutHandle m_instanceLayout{MIREN_INVALID_HANDLE}; // 2×vec4 per Tuft tuft
};

} // namespace Panda
