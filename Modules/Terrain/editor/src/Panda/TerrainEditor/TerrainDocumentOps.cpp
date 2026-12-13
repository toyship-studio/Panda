#include "Panda/TerrainEditor/TerrainDocumentOps.hpp"

#include <PandaEditorKit/EditorHost.hpp>

#include <Foundation/Foundation.hpp>
#include <Panda/Assets/Base/AssetImporterBase.hpp>
#include <Panda/Terrain/TerrainAsset.hpp>
#include <Panda/Terrain/TerrainCommands.hpp>
#include <Panda/WorldCommands/CommandHistory.hpp>

#include <algorithm>
#include <vector>

namespace TerrainEditor {

using Editor::editorHost;

namespace {

    void rebuild(const TerrainFormHost &host) {
        if (host.rebuild) { host.rebuild(); }
    }

} // namespace

void editFlora(const TerrainFormHost &host, Panda::AssetId assetId, const Panda::FloraSettings &flora) {
    Panda::AssetRef<Panda::TerrainAsset> terrain{assetId};
    Panda::TerrainAsset *asset = terrain.get();
    if (!asset) { return; }
    // The points of the layers that are no longer in a list.
    const auto orphans = [&](Panda::FloraList list, const auto &before, const auto &after) {
        std::vector<Panda::FloraPoint> orphaned;
        for (const auto &layer : before) {
            const bool kept = std::any_of(after.begin(), after.end(), [&](const auto &other) { return other.id == layer.id; });
            if (kept) { continue; }
            asset->getPoints(list).forEach([&](const Panda::FloraPoint &point) {
                if (point.layer == layer.id) { orphaned.push_back(point); }
            });
        }
        return orphaned;
    };
    const Panda::FloraSettings &current = asset->getFloraSettings();
    // A series of gesture ticks merges into one step (canMerge); execute applies it (sets changed).
    Panda::EditTerrainFloraCommand command(
        assetId, current, flora, orphans(Panda::FloraList::Trees, current.trees, flora.trees),
        orphans(Panda::FloraList::Grass, current.grass, flora.grass)
    );
    editorHost().assetUndoStack(assetId).execute(command);
}

void scatterTrees(
    const TerrainFormHost &host, Panda::AssetId assetId, uint32_t treeLayerId, const Panda::TreeScatterRules &rules,
    bool replaceExisting
) {
    Panda::AssetRef<Panda::TerrainAsset> terrain{assetId};
    Panda::TerrainAsset *asset = terrain.get();
    if (!asset) { return; }
    const Panda::TreeLayer *layer = nullptr;
    for (const Panda::TreeLayer &candidate : asset->getFloraSettings().trees) {
        if (candidate.id == treeLayerId) { layer = &candidate; }
    }
    if (layer == nullptr) { return; }
    // Distance is kept from the trees that will stay standing: on replace — those of other layers.
    Panda::FloraPoints occupied;
    std::vector<Panda::FloraPoint> removed;
    asset->getPoints(Panda::FloraList::Trees).forEach([&](const Panda::FloraPoint &tree) {
        if (replaceExisting && tree.layer == treeLayerId) {
            removed.push_back(tree);
        } else {
            occupied.add(tree);
        }
    });
    std::vector<Panda::FloraPoint> added =
        Panda::TerrainTreeScatter::scatter(asset->getData(), *layer, rules, occupied);
    LOG_INFO_EDITOR("Scattered the trees of %s: %zu added, %zu removed.", layer->name.c_str(), added.size(), removed.size());
    Panda::EditTerrainPointsCommand command(assetId, Panda::FloraList::Trees, std::move(removed), std::move(added));
    editorHost().assetUndoStack(assetId).execute(command);
    rebuild(host); // the layer's tree counter in the form
}

void clearPoints(const TerrainFormHost &host, Panda::AssetId assetId, Panda::FloraList list, uint32_t layerId) {
    Panda::AssetRef<Panda::TerrainAsset> terrain{assetId};
    Panda::TerrainAsset *asset = terrain.get();
    if (!asset) { return; }
    std::vector<Panda::FloraPoint> removed;
    asset->getPoints(list).forEach([&](const Panda::FloraPoint &point) {
        if (point.layer == layerId) { removed.push_back(point); }
    });
    if (removed.empty()) { return; }
    Panda::EditTerrainPointsCommand command(assetId, list, std::move(removed), {});
    editorHost().assetUndoStack(assetId).execute(command);
    rebuild(host);
}

void resizeTerrain(const TerrainFormHost &host, Panda::AssetId assetId, uint32_t cellsX, uint32_t cellsZ) {
    Panda::AssetRef<Panda::TerrainAsset> terrain{assetId};
    if (!terrain.get()) { return; }
    terrain->resize(cellsX, cellsZ);
    editorHost().clearAssetUndoStack(assetId);
    editorHost().refreshFromWorld(); // meshes will rebuild lazily; the panels need a refresh
    rebuild(host); // the Size row of the form
}

void importHeightmap(
    const TerrainFormHost &host, Panda::AssetId assetId, const std::string &imagePath, float heightScale
) {
    Panda::AssetRef<Panda::TerrainAsset> terrain{assetId};
    if (!terrain.get()) { return; }
    const Panda::path_t path(imagePath);
    std::vector<float> samples;
    uint32_t width = 0;
    uint32_t height = 0;
    if (!Panda::AssetImporterBase::loadHeightmapSamples(path, samples, width, height)) {
        LOG_ERROR_EDITOR("The heightmap %s could not be imported: the image cannot be read.", imagePath.c_str());
        return;
    }
    terrain->applyHeightmap(samples.data(), width, height, heightScale);
    editorHost().clearAssetUndoStack(assetId);
    LOG_INFO_EDITOR("Imported the heightmap %s (%ux%u).", path.filename().string().c_str(), width, height);
    editorHost().refreshFromWorld();
    rebuild(host);
}

void convertFloraMask(
    const TerrainFormHost &host, Panda::AssetId assetId, uint32_t channel, uint32_t fromPlacement,
    uint32_t toPlacement
) {
    Panda::AssetRef<Panda::TerrainAsset> terrain{assetId};
    if (!terrain.get()) { return; }
    terrain->convertFloraMaskChannel(
        channel, static_cast<Panda::GrassPlacement>(fromPlacement), static_cast<Panda::GrassPlacement>(toPlacement)
    );
    editorHost().clearAssetUndoStack(assetId);
}

} // namespace TerrainEditor
