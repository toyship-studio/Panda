#include "Panda/Terrain/TerrainExtensions.hpp"
#include "Panda/Terrain/TerrainAsset.hpp"
#include <cstring>
#include "Panda/Assets/Base/AssetHandler.hpp"
#include "Panda/Assets/StaticResources.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/Renderer/Renderer3D.hpp"
#include "Panda/Renderer/SceneSeason.hpp"
#include "Panda/Terrain/TerrainFarView.hpp"
#include "Panda/Terrain/TerrainFlora.hpp"
#include "Panda/Terrain/TerrainMesher.hpp"
#include "Panda/Terrain/TerrainMesherLod.hpp"
#include "Panda/Terrain/TerrainResources.hpp"

#include "FloraPlacementMath.hpp"

#include <Foundation/Logger.hpp>
#include <algorithm>

namespace Panda {

TerrainAsset::TerrainAsset(TerrainData data, FloraSettings flora, FloraPoints trees, FloraPoints grassPoints)
    : Asset(Terrain::ASSET_TYPE)
    , m_data(std::move(data))
    , m_floraSettings(std::move(flora))
    , m_trees(std::move(trees))
    , m_grassPoints(std::move(grassPoints)) {
    recomputeHeightBounds();
    resetMeshes();
}

TerrainAsset::~TerrainAsset() {
    setPhysicsCache(nullptr, nullptr, 0);
}

void TerrainAsset::recomputeHeightBounds() {
    m_minHeight = 0.f;
    m_maxHeight = 0.f;
    if (!m_data.isValid()) { return; }
    float minHeight = TerrainData::decodeHeight(m_data.heights[0]);
    float maxHeight = minHeight;
    for (uint16_t raw : m_data.heights) {
        const float height = TerrainData::decodeHeight(raw);
        minHeight = std::min(minHeight, height);
        maxHeight = std::max(maxHeight, height);
    }
    m_minHeight = minHeight;
    m_maxHeight = maxHeight;
}

void TerrainAsset::resetMeshes() {
    m_lodGrid.reset(
        m_data.isValid() ? m_data.chunksX() : 0, m_data.isValid() ? m_data.chunksZ() : 0
    );
    m_splatmapDirty = true;
    m_splatDirtyMinX = 0;
    m_splatDirtyMinZ = 0;
    m_splatDirtyMaxX = m_data.cellsX;
    m_splatDirtyMaxZ = m_data.cellsZ;
}

TerrainLodGrid::Mesher TerrainAsset::makeMesher() {
    return {
        [this](uint32_t chunkX, uint32_t chunkZ) {
            return TerrainMesher::buildChunkMesh(m_data, chunkX, chunkZ);
        },
        [this](uint32_t columnX0, uint32_t columnZ0, uint32_t columnsW, uint32_t columnsD,
               uint32_t step) {
            return TerrainMesherLod::buildRegionLod(
                m_data, columnX0, columnZ0, columnsW, columnsD, step
            );
        },
    };
}

TerrainLodGrid::Mesher TerrainAsset::makeSnapshotMesher() const {
    auto snapshot = std::make_shared<TerrainData>(m_data);
    return {
        [snapshot](uint32_t chunkX, uint32_t chunkZ) {
            return TerrainMesher::buildChunkMesh(*snapshot, chunkX, chunkZ);
        },
        [snapshot](uint32_t columnX0, uint32_t columnZ0, uint32_t columnsW, uint32_t columnsD,
                   uint32_t step) {
            return TerrainMesherLod::buildRegionLod(
                *snapshot, columnX0, columnZ0, columnsW, columnsD, step
            );
        },
    };
}

void TerrainAsset::markAllDirty() {
    m_dataVersion++;
    resetMeshes();
    if (m_flora) { m_flora->invalidate(); }
    noteAllTreesChanged();
}

void TerrainAsset::markFloraMaskDirty(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ) {
    if (!m_data.isValid()) { return; }
    if (m_flora) { m_flora->invalidateRegion(minX, minZ, maxX, maxZ, m_data.cellSize); }
#ifdef PND_EDITOR
    setChanged(true);
#endif
}

void TerrainAsset::plantPoint(FloraList list, const FloraPoint &point) {
    points(list).add(point);
    invalidateFloraAround({point});
    if (list == FloraList::Trees) { noteTreesChangedAround({point}); }
#ifdef PND_EDITOR
    setChanged(true);
#endif
}

size_t TerrainAsset::erasePoints(
    FloraList list, float x, float z, float radius, uint32_t layer, std::vector<FloraPoint> &outRemoved
) {
    const size_t before = outRemoved.size();
    const size_t removed = points(list).removeInRadius(x, z, radius, layer, &outRemoved);
    if (removed == 0) { return 0; }
    const std::vector<FloraPoint> erased(outRemoved.begin() + before, outRemoved.end());
    invalidateFloraAround(erased);
    if (list == FloraList::Trees) { noteTreesChangedAround(erased); }
#ifdef PND_EDITOR
    setChanged(true);
#endif
    return removed;
}

void TerrainAsset::commitPointEdits(FloraList list) {
    // The grass has nothing derived from its points as a whole: its blocks and its far look
    // follow every edit.
    if (list != FloraList::Trees) { return; }
    m_treesVersion++;
    if (m_flora) { m_flora->invalidateOccluders(); }
}

void TerrainAsset::applyPointEdit(
    FloraList list, const std::vector<FloraPoint> &removed, const std::vector<FloraPoint> &added
) {
    FloraPoints &store = points(list);
    for (const FloraPoint &point : removed) { store.remove(point); }
    for (const FloraPoint &point : added) { store.add(point); }
    // A mass edit (planting by rules, undo) covers the whole map — a point-by-point
    // traversal of thousands of points costs more than a full invalidation.
    constexpr size_t REGION_LIMIT = 256;
    if (removed.size() + added.size() > REGION_LIMIT) {
        if (m_flora) { m_flora->invalidate(); }
        if (list == FloraList::Trees) { noteAllTreesChanged(); }
    } else {
        invalidateFloraAround(removed);
        invalidateFloraAround(added);
        if (list == FloraList::Trees) {
            noteTreesChangedAround(removed);
            noteTreesChangedAround(added);
        }
    }
    commitPointEdits(list);
#ifdef PND_EDITOR
    setChanged(true);
#endif
}

void TerrainAsset::invalidateFloraAround(const std::vector<FloraPoint> &points) {
    if (!m_flora || points.empty() || !m_data.isValid()) { return; }
    float minX = points.front().x, maxX = minX;
    float minZ = points.front().z, maxZ = minZ;
    for (const FloraPoint &point : points) {
        minX = std::min(minX, point.x);
        maxX = std::max(maxX, point.x);
        minZ = std::min(minZ, point.z);
        maxZ = std::max(maxZ, point.z);
    }
    const auto toVertex = [this](float meters, uint32_t cells) {
        return static_cast<uint32_t>(std::clamp(meters / m_data.cellSize, 0.f, static_cast<float>(cells)));
    };
    m_flora->invalidateRegion(
        toVertex(minX, m_data.cellsX), toVertex(minZ, m_data.cellsZ), toVertex(maxX, m_data.cellsX) + 1,
        toVertex(maxZ, m_data.cellsZ) + 1, m_data.cellSize
    );
}

void TerrainAsset::noteTreesChanged(const glm::vec4 &region) {
    // As many as the edits of a few frames: a reader further behind places everything again.
    constexpr size_t KEPT = 64;
    m_treesSerial++;
    if (m_treeChanges.size() == KEPT) { m_treeChanges.erase(m_treeChanges.begin()); }
    m_treeChanges.push_back({m_treesSerial, region});
}

void TerrainAsset::noteTreesChangedAround(const std::vector<FloraPoint> &points) {
    if (points.empty()) { return; }
    glm::vec4 region(points.front().x, points.front().z, points.front().x, points.front().z);
    for (const FloraPoint &point : points) {
        region = glm::vec4(
            std::min(region.x, point.x), std::min(region.y, point.z), std::max(region.z, point.x),
            std::max(region.w, point.z)
        );
    }
    noteTreesChanged(region);
}

void TerrainAsset::noteAllTreesChanged() {
    m_treesSerial++;
    m_treesWholeSerial = m_treesSerial;
    m_treeChanges.clear();
}

bool TerrainAsset::treeChangesSince(uint64_t serial, std::vector<glm::vec4> &outRegions) const {
    if (serial < m_treesWholeSerial) { return false; }
    // The changes are numbered one by one: a gap before the oldest kept one is a change lost.
    if (!m_treeChanges.empty() && m_treeChanges.front().serial > serial + 1) { return false; }
    for (const TreeChange &change : m_treeChanges) {
        if (change.serial > serial) { outRegions.push_back(change.region); }
    }
    return true;
}

void TerrainAsset::convertFloraMaskChannel(uint32_t channel, GrassPlacement from, GrassPlacement to) {
    if (!m_data.isValid()) { return; }
    if (channel >= TerrainData::FLORA_MASK_CHANNELS || from == to) { return; }
    if (to == GrassPlacement::Procedural) { return; } // the channel is not read — left untouched
    const size_t floraCount = static_cast<size_t>(m_data.floraCountX()) * m_data.floraCountZ();
    for (size_t i = 0; i < floraCount; i++) {
        uint8_t &value = m_data.floraMask[i * TerrainData::FLORA_MASK_CHANNELS + channel];
        if (to == GrassPlacement::Combined) {
            // The Painted pattern becomes an "addition" on top of the procedural one; a clean input
            // is neutral.
            value = from == GrassPlacement::Painted ? static_cast<uint8_t>(128 + value / 2) : 128;
        } else { // to == Painted
            value = from == GrassPlacement::Combined
                        ? static_cast<uint8_t>(std::clamp((static_cast<int>(value) - 128) * 2, 0, 255))
                        : 0; // from Procedural — a clean canvas
        }
    }
    markFloraMaskDirty(0, 0, m_data.cellsX, m_data.cellsZ);
}

void TerrainAsset::markLayersDirty(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ) {
    if (!m_data.isValid()) { return; }
    // The grass scattering reads the shares of the soil: only the blocks covered by the stroke
    // are re-scattered. Between the nodes a share is their mix — the stroke reaches a node step
    // around itself.
    if (m_flora) {
        const uint32_t reach = 1u << m_data.layerShift;
        m_flora->invalidateRegion(
            minX > reach ? minX - reach : 0, minZ > reach ? minZ - reach : 0, std::min(maxX + reach, m_data.cellsX),
            std::min(maxZ + reach, m_data.cellsZ), m_data.cellSize
        );
    }
    if (m_splatmapDirty) {
        m_splatDirtyMinX = std::min(m_splatDirtyMinX, minX);
        m_splatDirtyMinZ = std::min(m_splatDirtyMinZ, minZ);
        m_splatDirtyMaxX = std::max(m_splatDirtyMaxX, maxX);
        m_splatDirtyMaxZ = std::max(m_splatDirtyMaxZ, maxZ);
    } else {
        m_splatmapDirty = true;
        m_splatDirtyMinX = minX;
        m_splatDirtyMinZ = minZ;
        m_splatDirtyMaxX = maxX;
        m_splatDirtyMaxZ = maxZ;
    }
}

void TerrainAsset::ensureSplatmap() {
    if (!m_data.isValid()) { return; }
    // The splatmap is the layer data as it is: a texel per node of the LAYER grid (not of the
    // vertex one), the shares of the four layers as RGBA. The vertex UV is recomputed by the
    // mesher.
    const uint32_t width = m_data.layerCountX();
    const uint32_t height = m_data.layerCountZ();
    static_assert(TerrainData::LAYER_COUNT == 4, "the splatmap is the layer shares as they are: RGBA");
    TextureAsset *splatmap = m_splatmap.get();
    const bool sizeChanged = m_splatmapWidth != width || m_splatmapHeight != height;
    if (!m_splatmapDirty && !sizeChanged && splatmap != nullptr) { return; }
    if (splatmap == nullptr || sizeChanged) {
        Miren::TextureCreate create;
        create.m_data = Foundation::Memory::copying(m_data.layers.data(), m_data.layers.size());
        create.m_width = static_cast<uint16_t>(width);
        create.m_height = static_cast<uint16_t>(height);
        create.m_format = Miren::TextureFormat::RGBA8;
        create.m_minFiltering = Miren::LINEAR_MIPMAP_LINEAR;
        create.m_magFiltering = Miren::LINEAR;
        create.m_wrap = Miren::CLAMP;
        uint8_t mips = 0;
        while ((std::max(width, height) >> (mips + 1)) > 0) { mips++; }
        create.m_numMips = mips; // the mips are the shares of the distance
        if (splatmap == nullptr) {
            m_splatmap = GameContext::getAssetHandler()->createRuntimeAsset<TextureAsset>(create);
        } else {
            splatmap->create(create); // resize: a new GPU texture under the same asset
        }
        m_splatmapWidth = width;
        m_splatmapHeight = height;
    } else {
        // An edit: its rectangle (the dirty range arrives in vertex coordinates), and the mips
        // after it.
        const uint32_t mapMinX = m_splatDirtyMinX >> m_data.layerShift;
        const uint32_t mapMinZ = m_splatDirtyMinZ >> m_data.layerShift;
        const uint32_t mapMaxX = std::min(m_splatDirtyMaxX >> m_data.layerShift, width - 1);
        const uint32_t mapMaxZ = std::min(m_splatDirtyMaxZ >> m_data.layerShift, height - 1);
        if (mapMinX <= mapMaxX && mapMinZ <= mapMaxZ) {
            const uint32_t columns = mapMaxX - mapMinX + 1;
            const uint32_t rows = mapMaxZ - mapMinZ + 1;
            Foundation::Memory part = Foundation::Memory::alloc(static_cast<size_t>(columns) * rows * 4);
            uint8_t *target = static_cast<uint8_t *>(part.data);
            for (uint32_t row = 0; row < rows; row++) {
                std::copy_n(
                    &m_data.layers[(static_cast<size_t>(mapMinZ + row) * width + mapMinX) * 4],
                    static_cast<size_t>(columns) * 4, target + static_cast<size_t>(row) * columns * 4
                );
            }
            splatmap->updateRegion(
                static_cast<uint16_t>(mapMinX), static_cast<uint16_t>(mapMinZ), static_cast<uint16_t>(columns),
                static_cast<uint16_t>(rows), part
            );
            splatmap->generateMips();
        }
    }
    m_splatmapDirty = false;
}

void TerrainAsset::markVerticesDirty(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ) {
    if (!m_data.isValid()) { return; }
    m_dataVersion++;
    // The flora roots sit on the relief: only the blocks covered by the edit are re-scattered.
    if (m_flora) { m_flora->invalidateRegion(minX, minZ, maxX, maxZ, m_data.cellSize); }
    // A root reads the heights of the vertices around it: the cells next to the edit count too.
    noteTreesChanged(glm::vec4(
        (static_cast<float>(minX) - 1.f) * m_data.cellSize, (static_cast<float>(minZ) - 1.f) * m_data.cellSize,
        (static_cast<float>(maxX) + 1.f) * m_data.cellSize, (static_cast<float>(maxZ) + 1.f) * m_data.cellSize
    ));
    // A vertex height affects the normals of the neighboring vertices — the range is expanded by 1.
    minX = minX > 0 ? minX - 1 : 0;
    minZ = minZ > 0 ? minZ - 1 : 0;
    maxX = std::min(maxX + 1, m_data.cellsX);
    maxZ = std::min(maxZ + 1, m_data.cellsZ);
    // The vertical range of the frustum test is expanded by the actual heights of the edit.
    for (uint32_t z = minZ; z <= maxZ; z++) {
        for (uint32_t x = minX; x <= maxX; x++) {
            const float height = m_data.heightAt(x, z);
            m_minHeight = std::min(m_minHeight, height);
            m_maxHeight = std::max(m_maxHeight, height);
        }
    }
    // Chunk cx contains vertices [cx*CHUNK, cx*CHUNK + CHUNK] — a boundary vertex is in two chunks.
    const uint32_t chunkCells = TerrainData::CHUNK_CELLS;
    const uint32_t minChunkX = minX >= chunkCells ? (minX - 1) / chunkCells : 0;
    const uint32_t minChunkZ = minZ >= chunkCells ? (minZ - 1) / chunkCells : 0;
    const uint32_t maxChunkX = std::min(maxX / chunkCells, m_data.chunksX() - 1);
    const uint32_t maxChunkZ = std::min(maxZ / chunkCells, m_data.chunksZ() - 1);
    m_lodGrid.markChunkRangeDirty(minChunkX, minChunkZ, maxChunkX, maxChunkZ);
}

void TerrainAsset::resize(uint32_t cellsX, uint32_t cellsZ) {
    if (!m_data.isValid()) { return; }
    if (cellsX == 0 || cellsZ == 0) { return; }
    // An asset larger than the limit would fail validation on the next load and become
    // unreadable (the terrain and the flora disappear as a whole), so it is clamped here instead
    // of silently saving a broken size.
    if (cellsX > TerrainData::MAX_CELLS || cellsZ > TerrainData::MAX_CELLS) {
        LOG_ERROR(
            "TERRAIN: requested size %ux%u exceeds limit %u, clamped",
            cellsX, cellsZ, TerrainData::MAX_CELLS
        );
        LOG_ERROR_EDITOR(
            "Terrain: size %ux%u exceeds the limit %u — clamped (increase cellSize)",
            cellsX, cellsZ, TerrainData::MAX_CELLS
        );
        cellsX = std::min(cellsX, TerrainData::MAX_CELLS);
        cellsZ = std::min(cellsZ, TerrainData::MAX_CELLS);
    }
    if (cellsX == m_data.cellsX && cellsZ == m_data.cellsZ) { return; }
    TerrainData resized;
    resized.cellsX = cellsX;
    resized.cellsZ = cellsZ;
    resized.cellSize = m_data.cellSize;
    resized.layerShift = m_data.layerShift;
    resized.floraShift = m_data.floraShift;
    resized.heights.assign(
        static_cast<size_t>(cellsX + 1) * (cellsZ + 1), TerrainData::encodeHeight(0.f)
    );
    resized.layers.assign(
        static_cast<size_t>(resized.layerCountX()) * resized.layerCountZ() * TerrainData::LAYER_COUNT, 0
    );
    resized.floraMask.assign(
        static_cast<size_t>(resized.floraCountX()) * resized.floraCountZ() *
            TerrainData::FLORA_MASK_CHANNELS,
        0
    );
    for (uint32_t z = 0; z <= cellsZ; z++) {
        for (uint32_t x = 0; x <= cellsX; x++) {
            // The added area is the edge vertices stretched outward (at a flat edge = a plane
            // without a cliff).
            const uint32_t sourceX = std::min(x, m_data.cellsX);
            const uint32_t sourceZ = std::min(z, m_data.cellsZ);
            resized.setHeightAt(x, z, m_data.heightAt(sourceX, sourceZ));
            resized.setLayerSharesAt(x, z, m_data.layerSharesAt(sourceX, sourceZ));
            // Painted flora is not stretched over the added area: painting is an exact intent, it
            // is copied only in the intersection with the old grid (the new ground is clean).
            if (x <= m_data.cellsX && z <= m_data.cellsZ) {
                for (uint32_t c = 0; c < TerrainData::FLORA_MASK_CHANNELS; c++) {
                    resized.setFloraMaskAt(x, z, c, m_data.floraMaskAt(x, z, c));
                }
            }
        }
    }
    m_data = std::move(resized);
    // The plants beyond the new map boundary are cut off together with the ground.
    const float extentX = static_cast<float>(m_data.cellsX) * m_data.cellSize;
    const float extentZ = static_cast<float>(m_data.cellsZ) * m_data.cellSize;
    m_trees.clip(extentX, extentZ);
    m_grassPoints.clip(extentX, extentZ);
    recomputeHeightBounds();
    m_dataVersion++;
    resetMeshes();
    if (m_flora) { m_flora->invalidate(); }
    noteAllTreesChanged();
    commitPointEdits(FloraList::Trees);
#ifdef PND_EDITOR
    setChanged(true);
#endif
}

void TerrainAsset::applyHeightmap(
    const float *samples01, uint32_t width, uint32_t height, float heightScale
) {
    if (!m_data.isValid()) { return; }
    if (samples01 == nullptr || width < 2 || height < 2) { return; }
    for (uint32_t z = 0; z <= m_data.cellsZ; z++) {
        for (uint32_t x = 0; x <= m_data.cellsX; x++) {
            // Bilinear sample of the image at the vertex position (the grids do not have to match).
            const float u = static_cast<float>(x) / m_data.cellsX * (width - 1);
            const float v = static_cast<float>(z) / m_data.cellsZ * (height - 1);
            const uint32_t u0 = std::min(static_cast<uint32_t>(u), width - 2);
            const uint32_t v0 = std::min(static_cast<uint32_t>(v), height - 2);
            const float fu = u - u0;
            const float fv = v - v0;
            const float top = samples01[static_cast<size_t>(v0) * width + u0] * (1.f - fu) +
                              samples01[static_cast<size_t>(v0) * width + u0 + 1] * fu;
            const float bottom = samples01[static_cast<size_t>(v0 + 1) * width + u0] * (1.f - fu) +
                                 samples01[static_cast<size_t>(v0 + 1) * width + u0 + 1] * fu;
            m_data.setHeightAt(x, z, (top * (1.f - fv) + bottom * fv) * heightScale);
        }
    }
    recomputeHeightBounds();
    markAllDirty(); // full rebuild by a background wave
#ifdef PND_EDITOR
    setChanged(true);
#endif
}

TerrainLodGrid::FrameParams TerrainAsset::makeLodFrameParams(
    const glm::vec3 &localCameraPosition,
    const glm::vec4 *frustumPlanes,
    const TerrainLodGrid::Settings &lodSettings
) const {
    TerrainLodGrid::FrameParams params;
    params.localCameraPosition = localCameraPosition;
    params.frustumPlanes = frustumPlanes;
    params.settings = lodSettings;
    params.columnsX = m_data.chunksX();
    params.columnsZ = m_data.chunksZ();
    params.columnMeters = TerrainData::CHUNK_CELLS * m_data.cellSize;
    // The vertical extent is the actual height range (an unlimited ±1e6 broke the test:
    // with a tilted camera the support vertex along Y outweighed any X/Z — everything was always
    // "visible"). The downward margin is for the skirts of the LOD tiles.
    params.maxY = m_maxHeight;
    params.minY = m_minHeight - 4.f;
    return params;
}

void TerrainAsset::updateLod(
    const glm::vec3 &localCameraPosition,
    const glm::vec4 *frustumPlanes,
    const TerrainLodGrid::Settings &lodSettings
) {
    ensureSplatmap();
    const TerrainLodGrid::FrameParams params =
        makeLodFrameParams(localCameraPosition, frustumPlanes, lodSettings);
    m_lodGrid.update(params, makeMesher(), [this] { return makeSnapshotMesher(); });
}

void TerrainAsset::collectRenderMeshes(
    const glm::vec3 &localCameraPosition,
    const glm::vec4 *frustumPlanes,
    const TerrainLodGrid::Settings &lodSettings,
    std::vector<const RuntimeMesh *> &outMeshes
) const {
    m_lodGrid.collect(
        makeLodFrameParams(localCameraPosition, frustumPlanes, lodSettings), outMeshes
    );
}

namespace {

    // A terrain owns the season of the whole field: its blades, its meshes and its far
    // colors. Change their light together, without rebuilding blocks or baking maps.
    Color grassSeasonTint(const MaterialAsset &material) {
        const Vec4 season = material.getVec4FieldValue("grassSeason");
        if (!(season.x < season.y && season.y <= season.z && season.z < season.w)) { return {}; }
        const float year = SceneSeason::yearPhase();
        const float green = glm::smoothstep(season.x, season.y, year) - glm::smoothstep(season.z, season.w, year);
        Color tint = material.getVec4FieldValue("dryGrassColor");
        tint.a = glm::clamp(tint.a, 0.f, 1.f) * (1.f - green);
        return tint;
    }

} // namespace

int TerrainAsset::render(
    Renderer3D &renderer,
    UUID entityId,
    glm::mat4 transform,
    const TerrainLodGrid::Settings &lodSettings,
    const FloraDistances &floraDistances,
    const glm::vec3 &cameraPosition,
    const glm::mat4 &viewProj,
    const AssetRef<Asset> &materialOverride
) {
    if (!m_data.isValid()) { return 0; }
    // The selection outline (GEOMETRY_ONLY) does not draw the terrain: the silhouette of the
    // whole map is the edge of the world and does not read as a selection.
    if (renderer.getMode() == RenderingMode::GEOMETRY_ONLY) { return 0; }
    AssetRef<MaterialAsset> material = materialOverride.as<MaterialAsset>();
    if (!material.get()) { material = Terrain::Resources::material; }
    const glm::vec3 localCamera =
        glm::vec3(glm::inverse(transform) * glm::vec4(cameraPosition, 1.f));
    glm::vec4 frustum[5];
    TerrainLodGrid::extractFrustumPlanes(viewProj * transform, frustum);
    m_renderMeshes.clear();
    // Only the scene pass moves the pyramid — it goes first in the frame. The cascade depth passes
    // and IDS traverse the already prepared state with their own frustum: the set of meshes is the
    // same as in the scene (otherwise the surface shadows itself at the LOD seams), and the
    // builds/releases happen exactly once per frame.
    if (renderer.getMode() == RenderingMode::DEFAULT) {
        updateLod(localCamera, frustum, lodSettings);
    }
    collectRenderMeshes(localCamera, frustum, lodSettings, m_renderMeshes);
    // The far look: past the zone where the grass thins out the ground takes the colors of the
    // grass that grows on it (TerrainFarView) — the disappearance of the grass does not change
    // the tone of the field. Everything is runtime material slots (a custom shader without a
    // slot simply does not declare it — the setter is silent).
    if (!m_flora) { m_flora = std::make_unique<TerrainFlora>(); }
    m_flora->setDistances(floraDistances); // the far look, rendering and shadows read the world distances
    Color grassTint;
    if (renderer.getMode() == RenderingMode::DEFAULT) {
        grassTint = grassSeasonTint(*material.get());
        const FloraFarView farView = m_flora->farView(m_floraSettings, m_data, m_grassPoints);
        // No maps — no grass in the distance: a texture of zero shares stands in.
        const AssetRef<Asset> none = StaticResources::transparentTexture.asBaseAsset();
        material->setRuntimeField("splatmap", m_splatmap.asBaseAsset());
        material->setRuntimeField("farAbove", farView.above.get() ? farView.above.asBaseAsset() : none);
        material->setRuntimeField("farSide", farView.side.get() ? farView.side.asBaseAsset() : none);
        material->setRuntimeField("farExtra", farView.extra.get() ? farView.extra.asBaseAsset() : none);
        material->setRuntimeField(
            "farFade", Vec4(farView.fadeStart, farView.fadeEnd, TerrainFarView::GRAIN_METERS, grassTint.a)
        );
        material->setRuntimeField("farMapUV", Vec4(farView.uv.x, farView.uv.y, farView.uv.z, farView.uv.w));
    }
    int submits = 0;
    for (const RuntimeMesh *chunkMesh : m_renderMeshes) {
        renderer.submit(entityId, transform, *chunkMesh, material);
        submits++;
    }
    if (renderer.getMode() == RenderingMode::SHADOW_DEPTH) {
        // Cascade depth pass: the flora trees (resident blocks of this frame's scene) —
        // culling by the cascade frustum, LOD by the camera.
        m_flora->renderShadowCasters(renderer, m_floraSettings, localCamera, frustum, transform);
        return submits;
    }
    // Flora — after the terrain meshes of the same frame (the splatmap is already baked).
    m_flora->render(
        renderer, m_floraSettings, m_data, m_trees, m_grassPoints, grassTint, localCamera, frustum, transform
    );
    return submits;
}

} // namespace Panda

namespace Panda {

void TerrainAsset::collectOccluders(
    const glm::mat4 &transform, const glm::vec3 &minWorld, const glm::vec3 &maxWorld,
    std::vector<Occluder> &out
) const {
    if (!m_flora) { return; }
    // World AABB of the window → terrain local AABB (by the eight corners).
    const glm::mat4 inverse = glm::inverse(transform);
    glm::vec3 localMin(1.e30f);
    glm::vec3 localMax(-1.e30f);
    for (int corner = 0; corner < 8; corner++) {
        const glm::vec3 world(
            (corner & 1) ? maxWorld.x : minWorld.x, (corner & 2) ? maxWorld.y : minWorld.y,
            (corner & 4) ? maxWorld.z : minWorld.z
        );
        const glm::vec3 local = glm::vec3(inverse * glm::vec4(world, 1.f));
        localMin = glm::min(localMin, local);
        localMax = glm::max(localMax, local);
    }
    m_flora->collectOccluders(m_floraSettings, m_data, m_trees, localMin, localMax, transform, out);
}

uint64_t TerrainAsset::occluderVersion() const {
    uint64_t version = (m_flora ? m_flora->contentVersion() : 0ull) ^ (m_treesVersion << 32);
    for (const TreeLayer &layer : m_floraSettings.trees) {
        uint32_t densityBits = 0;
        static_assert(sizeof(densityBits) == sizeof(layer.canopyDensity));
        std::memcpy(&densityBits, &layer.canopyDensity, sizeof(densityBits));
        version = (version ^ densityBits) * 1099511628211ull;
        version = (version ^ static_cast<uint64_t>(layer.enabled ? 1u : 0u)) * 1099511628211ull;
        version = (version ^ static_cast<uint64_t>(layer.id)) * 1099511628211ull;
        version = (version ^ static_cast<uint64_t>(layer.mesh.getId())) * 1099511628211ull;
    }
    return version;
}

} // namespace Panda
