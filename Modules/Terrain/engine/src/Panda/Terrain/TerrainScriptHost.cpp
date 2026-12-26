#include "Panda/Terrain/TerrainScriptHost.hpp"
#include "Panda/Terrain/TerrainComponents.hpp"
#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/GameLogic/World.hpp"
#include "Panda/ScriptEngine/InnerScriptHook.hpp" // resolveScriptEntity
#include "Panda/Terrain/TerrainAsset.hpp"
#include "Panda/Terrain/TerrainPhysics.hpp"
#include "Panda/Terrain/TerrainScriptApi.hpp"

#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>

namespace Panda {

namespace Terrain {

    namespace {

        // The entity of a handle that has a terrain; invalid — there is none, and the log says so.
        Entity terrainEntity(Handle entityHandle) {
            return resolveScriptEntity(entityHandle, entt::type_hash<TerrainComponent>::value());
        }

        // Terrain asset of the entity; the terrain→world and world→terrain matrices.
        static TerrainAsset *resolveTerrain(
            Entity entity, glm::mat4 *outTransform, glm::mat4 *outInverse, AssetId *outId = nullptr
        ) {
            if (!entity.isValid()) { return nullptr; }
            AssetRef<TerrainAsset> terrain =
                entity.getComponent<TerrainComponent>().terrain.as<TerrainAsset>();
            TerrainAsset *asset = terrain.get();
            if (asset == nullptr) { return nullptr; }
            if (outId != nullptr) { *outId = terrain.getId(); }
            const glm::mat4 transform = entity.calculateWorldSpaceTransform().getLocalTransform();
            if (outTransform != nullptr) { *outTransform = transform; }
            if (outInverse != nullptr) { *outInverse = glm::inverse(transform); }
            return asset;
        }

        uint32_t sampleSurface(Handle entityHandle, float x, float z, float *outHeight, float *outNormal3) {
            Entity entity = terrainEntity(entityHandle);
            glm::mat4 transform, inverse;
            TerrainAsset *asset = resolveTerrain(entity, &transform, &inverse);
            if (asset == nullptr) { return 0; }
            const glm::vec3 local = glm::vec3(inverse * glm::vec4(x, 0.f, z, 1.f));
            float height;
            glm::vec3 normal;
            if (!asset->getData().sampleSurface(local.x, local.z, height, normal)) { return 0; }
            const glm::vec3 worldPoint = glm::vec3(transform * glm::vec4(local.x, height, local.z, 1.f));
            const glm::vec3 worldNormal =
                glm::normalize(glm::vec3(transform * glm::vec4(normal, 0.f)));
            if (outHeight != nullptr) { *outHeight = worldPoint.y; }
            if (outNormal3 != nullptr) {
                outNormal3[0] = worldNormal.x;
                outNormal3[1] = worldNormal.y;
                outNormal3[2] = worldNormal.z;
            }
            return 1;
        }

        uint32_t raycast(
            Handle entityHandle, const float *origin3, const float *direction3, float maxDistance,
            float *outPoint3, float *outNormal3
        ) {
            Entity entity = terrainEntity(entityHandle);
            glm::mat4 transform, inverse;
            TerrainAsset *asset = resolveTerrain(entity, &transform, &inverse);
            if (asset == nullptr || origin3 == nullptr || direction3 == nullptr) { return 0; }
            const glm::vec3 localOrigin =
                glm::vec3(inverse * glm::vec4(origin3[0], origin3[1], origin3[2], 1.f));
            const glm::vec3 localDir = glm::normalize(
                glm::vec3(inverse * glm::vec4(direction3[0], direction3[1], direction3[2], 0.f))
            );
            glm::vec3 point, normal;
            if (!asset->getData().raycast(localOrigin, localDir, maxDistance, point, normal)) { return 0; }
            const glm::vec3 worldPoint = glm::vec3(transform * glm::vec4(point, 1.f));
            const glm::vec3 worldNormal = glm::normalize(glm::vec3(transform * glm::vec4(normal, 0.f)));
            if (outPoint3 != nullptr) {
                outPoint3[0] = worldPoint.x;
                outPoint3[1] = worldPoint.y;
                outPoint3[2] = worldPoint.z;
            }
            if (outNormal3 != nullptr) {
                outNormal3[0] = worldNormal.x;
                outNormal3[1] = worldNormal.y;
                outNormal3[2] = worldNormal.z;
            }
            return 1;
        }

        uint32_t getInfo(Handle entityHandle, uint32_t *outCellsX, uint32_t *outCellsZ, float *outCellSize) {
            TerrainAsset *asset = resolveTerrain(terrainEntity(entityHandle), nullptr, nullptr);
            if (asset == nullptr) { return 0; }
            const TerrainData &data = asset->getData();
            if (outCellsX != nullptr) { *outCellsX = data.cellsX; }
            if (outCellsZ != nullptr) { *outCellsZ = data.cellsZ; }
            if (outCellSize != nullptr) { *outCellSize = data.cellSize; }
            return 1;
        }

        uint32_t setHeights(
            Handle entityHandle, uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ,
            const float *heights
        ) {
            Entity entity = terrainEntity(entityHandle);
            AssetId assetId = 0;
            TerrainAsset *asset = resolveTerrain(entity, nullptr, nullptr, &assetId);
            if (asset == nullptr || heights == nullptr) { return 0; }
            TerrainData &data = asset->getData();
            if (maxX < minX || maxZ < minZ || maxX > data.cellsX || maxZ > data.cellsZ) { return 0; }
            size_t index = 0;
            for (uint32_t z = minZ; z <= maxZ; z++) {
                for (uint32_t x = minX; x <= maxX; x++) {
                    data.setHeightAt(x, z, heights[index++]);
                }
            }
            // Runtime mutation of the asset: the meshes and the physics are updated, but the dirty
            // flag is NOT set — the game's edits live in memory and are not offered for saving
            // (the same policy as for materials: the authored truth is the file, dirty is set only
            // by the editor tools).
            asset->markVerticesDirty(minX, minZ, maxX, maxZ);
            GameContext::markRuntimeMutatedAsset(assetId); // editor Stop rolls back to the file
            World *world = GameContext::getRunningWorld();
            if (world != nullptr) {
                TerrainPhysics::heightsUpdated(*world, entity, minX, minZ, maxX, maxZ);
            }
            return 1;
        }

        uint32_t getHeights(
            Handle entityHandle, uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ,
            float *outHeights, uint32_t capacity
        ) {
            Entity entity = terrainEntity(entityHandle);
            TerrainAsset *asset = resolveTerrain(entity, nullptr, nullptr);
            if (asset == nullptr || outHeights == nullptr) { return 0; }
            const TerrainData &data = asset->getData();
            if (maxX < minX || maxZ < minZ || maxX > data.cellsX || maxZ > data.cellsZ) { return 0; }
            const uint64_t count = static_cast<uint64_t>(maxX - minX + 1) * (maxZ - minZ + 1);
            if (count > capacity) { return 0; }
            size_t index = 0;
            for (uint32_t z = minZ; z <= maxZ; z++) {
                for (uint32_t x = minX; x <= maxX; x++) {
                    outHeights[index++] = data.heightAt(x, z);
                }
            }
            return 1;
        }

        const Scripting::TerrainHostApi s_table{
            .version = Scripting::TERRAIN_HOST_API_VERSION,
            .sampleSurface = sampleSurface,
            .raycast = raycast,
            .getInfo = getInfo,
            .setHeights = setHeights,
            .getHeights = getHeights,
        };

    } // namespace

    ScriptHostApiTable scriptHostApiTable() {
        return {Scripting::TERRAIN_HOST_API_NAME, Scripting::TERRAIN_HOST_API_VERSION, &s_table};
    }

} // namespace Terrain

} // namespace Panda
