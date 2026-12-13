#pragma once

#include "Panda/Terrain/TerrainAsset.hpp"
#include "Panda/WorldCommands/Impl/EditAssetCommands.hpp" // withinMergeWindow
#include "Panda/WorldCommands/WorldCommand.hpp"

#include <chrono>
#include <cstdint>
#include <vector>

// Terrain undo commands (the world history stack): strokes of the height/layer and flora mask
// brushes; edits of the vegetation settings and of the points of the plants (the terrain
// document).
namespace Panda {

// One stroke of the terrain brush: before/after of the heights or of the material layers of the
// rectangle of affected vertices (the range is inclusive; the arrays of what the stroke did not
// change are empty; the layers are LAYER_COUNT shares per vertex). Applying writes the vertices
// into the asset: heights remesh their chunks, layers go to the splatmap.
class UpdateTerrainCommand : public WorldCommand {
public:
    UpdateTerrainCommand(
        AssetId terrainId,
        uint32_t minX,
        uint32_t minZ,
        uint32_t maxX,
        uint32_t maxZ,
        std::vector<float> beforeHeights,
        std::vector<float> afterHeights,
        std::vector<uint8_t> beforeLayers,
        std::vector<uint8_t> afterLayers
    )
        : m_terrainId(terrainId)
        , m_minX(minX)
        , m_minZ(minZ)
        , m_maxX(maxX)
        , m_maxZ(maxZ)
        , m_before(std::move(beforeHeights))
        , m_after(std::move(afterHeights))
        , m_beforeLayers(std::move(beforeLayers))
        , m_afterLayers(std::move(afterLayers)) {}

    bool execute() override {
        return apply(m_after, m_afterLayers);
    }

    bool undo() override {
        return apply(m_before, m_beforeLayers);
    }

private:
    bool apply(const std::vector<float> &heights, const std::vector<uint8_t> &layers) {
        AssetRef<TerrainAsset> terrain{m_terrainId};
        TerrainAsset *asset = terrain.get();
        if (asset == nullptr) { return false; }
        TerrainData &data = asset->getData();
        if (m_maxX > data.cellsX || m_maxZ > data.cellsZ) { return false; }
        size_t index = 0;
        for (uint32_t z = m_minZ; z <= m_maxZ; z++) {
            for (uint32_t x = m_minX; x <= m_maxX; x++) {
                if (!heights.empty()) { data.setHeightAt(x, z, heights[index]); }
                if (!layers.empty()) { data.setLayerSharesAt(x, z, &layers[index * TerrainData::LAYER_COUNT]); }
                index++;
            }
        }
        if (!heights.empty()) { asset->markVerticesDirty(m_minX, m_minZ, m_maxX, m_maxZ); }
        if (!layers.empty()) { asset->markLayersDirty(m_minX, m_minZ, m_maxX, m_maxZ); }
#ifdef PND_EDITOR
        asset->setChanged(true); // .terrain is written on Save, like materials
#endif
        return true;
    }

    AssetId m_terrainId;
    uint32_t m_minX;
    uint32_t m_minZ;
    uint32_t m_maxX;
    uint32_t m_maxZ;
    std::vector<float> m_before;
    std::vector<float> m_after;
    std::vector<uint8_t> m_beforeLayers;
    std::vector<uint8_t> m_afterLayers;
};

// A stroke of the flora brush: before/after of one painted mask channel of the rectangle of
// affected vertices. Neither the geometry nor the splatmap is touched — applying only reseeds
// the blocks.
class UpdateTerrainFloraCommand : public WorldCommand {
public:
    UpdateTerrainFloraCommand(
        AssetId terrainId,
        uint32_t channel,
        uint32_t minX,
        uint32_t minZ,
        uint32_t maxX,
        uint32_t maxZ,
        std::vector<uint8_t> beforeMask,
        std::vector<uint8_t> afterMask
    )
        : m_terrainId(terrainId)
        , m_channel(channel)
        , m_minX(minX)
        , m_minZ(minZ)
        , m_maxX(maxX)
        , m_maxZ(maxZ)
        , m_before(std::move(beforeMask))
        , m_after(std::move(afterMask)) {}

    bool execute() override {
        return apply(m_after);
    }

    bool undo() override {
        return apply(m_before);
    }

private:
    bool apply(const std::vector<uint8_t> &mask) {
        AssetRef<TerrainAsset> terrain{m_terrainId};
        TerrainAsset *asset = terrain.get();
        if (asset == nullptr) { return false; }
        TerrainData &data = asset->getData();
        if (m_maxX > data.cellsX || m_maxZ > data.cellsZ) { return false; }
        size_t index = 0;
        for (uint32_t z = m_minZ; z <= m_maxZ; z++) {
            for (uint32_t x = m_minX; x <= m_maxX; x++) {
                data.setFloraMaskAt(x, z, m_channel, mask[index]);
                index++;
            }
        }
        asset->markFloraMaskDirty(m_minX, m_minZ, m_maxX, m_maxZ);
        return true;
    }

    AssetId m_terrainId;
    uint32_t m_channel;
    uint32_t m_minX;
    uint32_t m_minZ;
    uint32_t m_maxX;
    uint32_t m_maxZ;
    std::vector<uint8_t> m_before;
    std::vector<uint8_t> m_after;
};

// An edit of the terrain's vegetation settings (before/after as a whole: the form sends the
// entire FloraSettings). Series of ticks are merged by a window; discrete edits (Add/Delete Layer)
// are separated by a window pause or by undo. Deleting a layer carries its points with it
// (removedTrees, removedGrass — of the list the layer was in): undo brings back both the layer
// and its plants in one step.
class EditTerrainFloraCommand : public WorldCommand {
public:
    EditTerrainFloraCommand(
        AssetId terrainId, FloraSettings before, FloraSettings after, std::vector<FloraPoint> removedTrees = {},
        std::vector<FloraPoint> removedGrass = {}
    )
        : m_terrainId(terrainId)
        , m_before(std::move(before))
        , m_after(std::move(after))
        , m_removedTrees(std::move(removedTrees))
        , m_removedGrass(std::move(removedGrass))
        , m_lastEdit(std::chrono::steady_clock::now()) {}

    bool execute() override {
        AssetRef<TerrainAsset> terrain{m_terrainId};
        TerrainAsset *asset = terrain.get();
        if (asset == nullptr) { return false; }
        asset->setFloraSettings(m_after); // sets changed
        if (!m_removedTrees.empty()) { asset->applyPointEdit(FloraList::Trees, m_removedTrees, {}); }
        if (!m_removedGrass.empty()) { asset->applyPointEdit(FloraList::Grass, m_removedGrass, {}); }
        return true;
    }
    bool undo() override {
        AssetRef<TerrainAsset> terrain{m_terrainId};
        TerrainAsset *asset = terrain.get();
        if (asset == nullptr) { return false; }
        asset->setFloraSettings(m_before);
        if (!m_removedTrees.empty()) { asset->applyPointEdit(FloraList::Trees, {}, m_removedTrees); }
        if (!m_removedGrass.empty()) { asset->applyPointEdit(FloraList::Grass, {}, m_removedGrass); }
        return true;
    }
    bool canMerge(WorldCommand &command) override {
        auto *other = dynamic_cast<EditTerrainFloraCommand *>(&command);
        return other && !m_sealed && other->m_terrainId == m_terrainId && !carriesPoints() &&
               !other->carriesPoints() && withinMergeWindow(m_lastEdit);
    }
    void merge(WorldCommand &command) override {
        m_after = static_cast<EditTerrainFloraCommand &>(command).m_after;
        m_lastEdit = std::chrono::steady_clock::now();
    }
    void seal() override {
        m_sealed = true;
    }

private:
    bool carriesPoints() const {
        return !m_removedTrees.empty() || !m_removedGrass.empty();
    }

    AssetId m_terrainId;
    FloraSettings m_before;
    FloraSettings m_after;
    std::vector<FloraPoint> m_removedTrees;
    std::vector<FloraPoint> m_removedGrass;
    std::chrono::steady_clock::time_point m_lastEdit;
    bool m_sealed = false;
};

// An edit of the points of one list of the terrain's vegetation: a stroke of the Trees brush or
// of the Grass brush on a layer placed by points, mass planting by rules, clearing of a layer.
// Stores a delta (removed + planted points), not a copy of the whole list.
class EditTerrainPointsCommand : public WorldCommand {
public:
    EditTerrainPointsCommand(
        AssetId terrainId, FloraList list, std::vector<FloraPoint> removed, std::vector<FloraPoint> added
    )
        : m_terrainId(terrainId)
        , m_list(list)
        , m_removed(std::move(removed))
        , m_added(std::move(added)) {}

    bool execute() override {
        return apply(m_removed, m_added);
    }
    bool undo() override {
        return apply(m_added, m_removed);
    }

private:
    bool apply(const std::vector<FloraPoint> &removed, const std::vector<FloraPoint> &added) {
        AssetRef<TerrainAsset> terrain{m_terrainId};
        TerrainAsset *asset = terrain.get();
        if (asset == nullptr) { return false; }
        asset->applyPointEdit(m_list, removed, added);
        return true;
    }

    AssetId m_terrainId;
    FloraList m_list;
    std::vector<FloraPoint> m_removed;
    std::vector<FloraPoint> m_added;
};

} // namespace Panda
