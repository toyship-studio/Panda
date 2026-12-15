#include "Panda/Terrain/TerrainCopies.hpp"

#include "Panda/Terrain/TerrainAsset.hpp"
#include "Panda/Terrain/TerrainComponents.hpp"

#include <Panda/Assets/WorldAsset.hpp>
#include <Panda/Extensions/ComponentTypes.hpp>
#include <Panda/Extensions/Extensions.hpp>
#include <Panda/GameLogic/GameContext.hpp>
#include <Panda/GameLogic/World.hpp>
#include <Panda/Renderer/InstancedModel.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace Panda {

namespace TerrainCopies {

    namespace {

        // A layer whose world gives its copies something, with what it gives.
        struct Layer {
            uint32_t id = 0;
            std::vector<ComponentTypeRegistry::CopyPart> parts;
        };

        // What is placed for a terrain entity, and what it was placed for.
        struct Placed {
            UUID owner = 0;
            AssetId assetId = 0;
            const TerrainAsset *asset = nullptr;
            Pose pose;                // of the terrain in the world
            uint64_t layersStamp = 0; // layersStampOf
            uint64_t treesSerial = 0; // TerrainAsset::treesSerial
            std::vector<Layer> layers;
            bool seen = false;
        };

        struct State {
            std::vector<Placed> terrains;
        };

        const ComponentTypeRegistry &registry() {
            return GameContext::getExtensions().components;
        }

        uint64_t keyOf(uint32_t layer, int cellX, int cellZ) {
            return (static_cast<uint64_t>(layer) << 32) | (static_cast<uint64_t>(static_cast<uint16_t>(cellZ)) << 16) |
                   static_cast<uint64_t>(static_cast<uint16_t>(cellX));
        }

        // The layers as their copies see them: which are on, and the worlds they are of — the
        // same world loaded again is another one.
        uint64_t layersStampOf(const FloraSettings &flora) {
            uint64_t stamp = 1469598103934665603ull;
            const auto mix = [&stamp](uint64_t value) { stamp = (stamp ^ value) * 1099511628211ull; };
            for (const TreeLayer &layer : flora.trees) {
                if (!layer.enabled || layer.world.getId() == 0) { continue; }
                mix(layer.id);
                mix(InstancedModel::stampOfWorld(layer.world));
            }
            return stamp;
        }

        std::vector<Layer> layersOf(World &world, const FloraSettings &flora) {
            std::vector<Layer> layers;
            for (const TreeLayer &tree : flora.trees) {
                if (!tree.enabled || tree.world.getId() == 0) { continue; }
                WorldAsset *placed = tree.world.as<WorldAsset>().get();
                if (placed == nullptr) { continue; }
                Entity root = placed->root();
                if (!root.isValid()) { continue; }
                Layer layer{tree.id, registry().copyParts(world, root)};
                if (!layer.parts.empty()) { layers.push_back(std::move(layer)); }
            }
            return layers;
        }

        void cellsOf(const TerrainAsset &asset, int &outCellsX, int &outCellsZ) {
            const TerrainData &data = asset.getData();
            outCellsX = std::max(static_cast<int>(std::ceil(static_cast<float>(data.cellsX) * data.cellSize / COPY_CELL)), 1);
            outCellsZ = std::max(static_cast<int>(std::ceil(static_cast<float>(data.cellsZ) * data.cellSize / COPY_CELL)), 1);
        }

        // The groups of the cells [cellX0, cellX1] × [cellZ0, cellZ1], placed again: what they
        // held goes, the trees that stand in them now are placed. A tree stands as the flora
        // draws it: its root on the relief, turned around the vertical, of its size.
        void placeCells(World &world, const Placed &placed, const TerrainAsset &asset, int cellX0, int cellZ0, int cellX1, int cellZ1) {
            const TerrainData &data = asset.getData();
            const FloraPoints &trees = asset.getPoints(FloraList::Trees);
            std::vector<std::vector<Pose>> poses(placed.layers.size());
            for (int cellZ = cellZ0; cellZ <= cellZ1; cellZ++) {
                for (int cellX = cellX0; cellX <= cellX1; cellX++) {
                    for (size_t i = 0; i < placed.layers.size(); i++) {
                        registry().clearCopies(world, placed.owner, keyOf(placed.layers[i].id, cellX, cellZ));
                        poses[i].clear();
                    }
                    const float x0 = static_cast<float>(cellX) * COPY_CELL;
                    const float z0 = static_cast<float>(cellZ) * COPY_CELL;
                    trees.forEachIn(x0, z0, x0 + COPY_CELL, z0 + COPY_CELL, [&](const FloraPoint &tree) {
                        for (size_t i = 0; i < placed.layers.size(); i++) {
                            if (placed.layers[i].id != tree.layer) { continue; }
                            float height;
                            glm::vec3 normal;
                            if (!data.sampleSurface(tree.x, tree.z, height, normal)) { return; }
                            Pose local;
                            local.position = glm::vec3(tree.x, height, tree.z);
                            local.rotation = glm::angleAxis(tree.yaw, glm::vec3(0.f, 1.f, 0.f));
                            local.scale = glm::vec3(tree.scale);
                            poses[i].push_back(placed.pose * local);
                            return;
                        }
                    });
                    for (size_t i = 0; i < placed.layers.size(); i++) {
                        registry().placeCopies(
                            world, placed.owner, keyOf(placed.layers[i].id, cellX, cellZ), placed.layers[i].parts,
                            poses[i].data(), static_cast<uint32_t>(poses[i].size())
                        );
                    }
                }
            }
        }

        void placeAll(World &world, const Placed &placed, const TerrainAsset &asset) {
            if (placed.layers.empty()) { return; }
            int cellsX, cellsZ;
            cellsOf(asset, cellsX, cellsZ);
            placeCells(world, placed, asset, 0, 0, cellsX - 1, cellsZ - 1);
        }

        // The regions of an edit (terrain local space, m): the groups of the cells they reach.
        void placeRegions(World &world, const Placed &placed, const TerrainAsset &asset, const std::vector<glm::vec4> &regions) {
            if (placed.layers.empty()) { return; }
            int cellsX, cellsZ;
            cellsOf(asset, cellsX, cellsZ);
            const auto cellOf = [](float meters, int cells) {
                return std::clamp(static_cast<int>(std::floor(meters / COPY_CELL)), 0, cells - 1);
            };
            for (const glm::vec4 &region : regions) {
                placeCells(
                    world, placed, asset, cellOf(region.x, cellsX), cellOf(region.y, cellsZ), cellOf(region.z, cellsX),
                    cellOf(region.w, cellsZ)
                );
            }
        }

        void clearPlaced(World &world, const Placed &placed) {
            if (placed.asset != nullptr) { registry().clearCopies(world, placed.owner, CopyGroup::EVERY_GROUP); }
        }

        void reset(World &world) {
            State *state = world.findContext<State>();
            if (state == nullptr) { return; }
            for (const Placed &placed : state->terrains) {
                clearPlaced(world, placed);
            }
            state->terrains.clear();
        }

    } // namespace

    void sync(World &world) {
        State &state = world.context<State>();
        for (Placed &placed : state.terrains) {
            placed.seen = false;
        }
        auto view = world.getAllEntitiesWith<IdComponent, TerrainComponent>();
        for (auto handle : view) {
            if (!world.isValidEntt(handle)) { continue; }
            const AssetRef<TerrainAsset> terrain = view.get<TerrainComponent>(handle).terrain.as<TerrainAsset>();
            const TerrainAsset *asset = terrain.get();
            if (asset == nullptr) { continue; }
            const UUID owner = view.get<IdComponent>(handle).id;
            auto found = std::find_if(state.terrains.begin(), state.terrains.end(), [owner](const Placed &placed) {
                return placed.owner == owner;
            });
            if (found == state.terrains.end()) {
                state.terrains.emplace_back();
                found = std::prev(state.terrains.end());
                found->owner = owner;
            }
            Placed &placed = *found;
            placed.seen = true;
            const TransformComponent transform = world.entity(handle).calculateWorldSpaceTransform();
            Pose pose;
            pose.position = transform.getPosition();
            pose.rotation = transform.getRotation();
            pose.scale = transform.getScale();
            const uint64_t layersStamp = layersStampOf(asset->getFloraSettings());
            if (placed.asset != asset || placed.assetId != terrain.getId() || placed.layersStamp != layersStamp ||
                pose != placed.pose) {
                clearPlaced(world, placed);
                placed.asset = asset;
                placed.assetId = terrain.getId();
                placed.pose = pose;
                placed.layersStamp = layersStamp;
                placed.treesSerial = asset->treesSerial();
                placed.layers = layersOf(world, asset->getFloraSettings());
                placeAll(world, placed, *asset);
                continue;
            }
            if (placed.treesSerial == asset->treesSerial()) { continue; }
            std::vector<glm::vec4> regions;
            const bool regional = asset->treeChangesSince(placed.treesSerial, regions);
            placed.treesSerial = asset->treesSerial();
            if (regional) {
                placeRegions(world, placed, *asset, regions);
            } else {
                registry().clearCopies(world, placed.owner, CopyGroup::EVERY_GROUP);
                placeAll(world, placed, *asset);
            }
        }
        // The terrains that are gone: deleted, without their asset, of another kind now.
        for (auto it = state.terrains.begin(); it != state.terrains.end();) {
            if (it->seen) {
                ++it;
                continue;
            }
            clearPlaced(world, *it);
            it = state.terrains.erase(it);
        }
    }

    void start(World &world) {
        reset(world); // placed while the world did not run: without what a running world wants
        sync(world);
    }

    void stop(World &world) {
        reset(world);
        world.eraseContext<State>();
    }

    void entityRemoved(World &world, Entity entity) {
        State *state = world.findContext<State>();
        if (state == nullptr) { return; }
        const UUID owner = entity.getId();
        for (auto it = state->terrains.begin(); it != state->terrains.end(); ++it) {
            if (it->owner != owner) { continue; }
            clearPlaced(world, *it);
            state->terrains.erase(it);
            return;
        }
    }

} // namespace TerrainCopies

} // namespace Panda
