#include "Panda/Terrain/TerrainSystem.hpp"

#include <Panda/GameLogic/GameContext.hpp>
#include "Panda/Terrain/TerrainLodSettings.hpp"
#include "Panda/Terrain/TerrainComponents.hpp"
#include "Panda/GameLogic/World.hpp"
#include "Panda/Renderer/Renderer3D.hpp"
#include "Panda/Terrain/TerrainAsset.hpp"
#include "Panda/Terrain/FloraDistances.hpp"
#include "Panda/Terrain/TerrainCopies.hpp"
#include "Panda/Terrain/TerrainPhysics.hpp"

#include <Foundation/Profile.hpp>

namespace Panda::Terrain {

namespace {

    void submit(World &world, Renderer3D &renderer, const glm::vec3 &cameraPosition, const glm::mat4 &viewProj) {
        PANDA_PROFILE_SCOPE_N("World: terrain");
        // A world that does not run has no update: its copies follow the terrain here.
        if (renderer.getMode() == RenderingMode::DEFAULT) { TerrainCopies::sync(world); }
        TypeContext &project = GameContext::getProjectSettings();
        const FloraDistances &flora = project.get<FloraDistances>();
        const TerrainLodSettings &lodSettings = project.get<TerrainLodSettings>();
        int submits = 0;
        auto view = world.getAllEntitiesWith<IdComponent, TerrainComponent, TransformComponent>();
        for (auto entityHandle : view) {
            if (!world.isValidEntt(entityHandle)) { continue; }
            auto &terrainComponent = view.get<TerrainComponent>(entityHandle);
            // .get() filters out both an unloaded asset and a reference of a foreign type
            // (dynamic_cast).
            AssetRef<TerrainAsset> terrain = terrainComponent.terrain.as<TerrainAsset>();
            if (!terrain.get()) { continue; }
            submits += terrain->render(
                renderer, view.get<IdComponent>(entityHandle).id,
                world.getWorldSpaceTransformMatrix(world.entity(entityHandle)), lodSettings, flora,
                cameraPosition, viewProj, terrainComponent.material
            );
        }
        PANDA_PROFILE_PLOT("World terrain submits", submits);
    }

    // Crowns of the flora trees of all terrains within the world AABB.
    void collectOccluders(World &world, const glm::vec3 &minWorld, const glm::vec3 &maxWorld, std::vector<Occluder> &out) {
        auto view = world.getAllEntitiesWith<TerrainComponent, TransformComponent>();
        for (auto entityHandle : view) {
            if (!world.isValidEntt(entityHandle)) { continue; }
            auto &terrainComponent = view.get<TerrainComponent>(entityHandle);
            AssetRef<TerrainAsset> terrain = terrainComponent.terrain.as<TerrainAsset>();
            if (!terrain.get()) { continue; }
            terrain->collectOccluders(
                world.getWorldSpaceTransformMatrix(world.entity(entityHandle)), minWorld, maxWorld, out
            );
        }
    }

    // Version of the crown source (the scattering + the layer crown densities of each terrain).
    // 0 — the world has no terrain with flora: nothing of this system occludes.
    uint64_t occluderVersion(World &world) {
        uint64_t version = 1469598103934665603ull;
        bool any = false;
        auto view = world.getAllEntitiesWith<TerrainComponent, TransformComponent>();
        for (auto entityHandle : view) {
            if (!world.isValidEntt(entityHandle)) { continue; }
            auto &terrainComponent = view.get<TerrainComponent>(entityHandle);
            AssetRef<TerrainAsset> terrain = terrainComponent.terrain.as<TerrainAsset>();
            if (!terrain.get()) { continue; }
            version = (version ^ terrain->occluderVersion()) * 1099511628211ull;
            version = (version ^ static_cast<uint64_t>(entityHandle)) * 1099511628211ull;
            any = true;
        }
        return !any ? 0 : version != 0 ? version : 1;
    }

    // The copies of the trees of a running world follow the terrain whether it is drawn or not:
    // what collides does not wait for a picture.
    void update(World &world, double) {
        TerrainCopies::sync(world);
    }

    void start(World &world) {
        TerrainPhysics::start(world);
        TerrainCopies::start(world);
    }

    void stop(World &world) {
        TerrainCopies::stop(world);
        TerrainPhysics::stop(world);
    }

    void entityRemoved(World &world, Entity entity) {
        TerrainCopies::entityRemoved(world, entity);
        TerrainPhysics::entityRemoved(world, entity);
    }

} // namespace

WorldSystem worldSystem() {
    WorldSystem system;
    system.name = "terrain";
    system.update = update;
    system.submit = submit;
    system.collectOccluders = collectOccluders;
    system.occluderVersion = occluderVersion;
    // The terrain bodies and the colliders of its trees live in the 3D world of the physics
    // system: they are created after it starts and destroyed before it stops (the stop hooks run
    // in the reverse order).
    system.after = {"physics"};
    system.start = start;
    system.stop = stop;
    system.entityRemoved = entityRemoved;
    system.entityRestored = TerrainPhysics::entityRestored;
    system.transformChanged = TerrainPhysics::transformChanged;
    return system;
}

} // namespace Panda::Terrain
