#include "Bamboo/TerrainAPI.hpp"
#include "Panda/OuterScriptHook.hpp"

#include <Panda/Terrain/TerrainScriptApi.hpp>

namespace Bamboo {

namespace TerrainAPI {

    namespace {

        // Terrain contribution table on the host — by name and version; nullptr — there is no
        // terrain in the engine (all calls return false). Lives while the contribution is loaded;
        // the script module is reloaded as a whole, the cache lasts for its lifetime.
        const Panda::Scripting::TerrainHostApi *table() {
            static const Panda::Scripting::TerrainHostApi *cached = nullptr;
            if (cached == nullptr && Panda::ExternalCalls::hostApiTable_Find != nullptr) {
                cached = static_cast<const Panda::Scripting::TerrainHostApi *>(Panda::ExternalCalls::hostApiTable_Find(
                    Panda::Scripting::TERRAIN_HOST_API_NAME, Panda::Scripting::TERRAIN_HOST_API_VERSION
                ));
            }
            return cached;
        }

    } // namespace

    bool getInfo(EntityHandle terrainEntity, Info &outInfo) {
        const Panda::Scripting::TerrainHostApi *api = table();
        if (api == nullptr) { return false; }
        return api->getInfo(terrainEntity.id, &outInfo.cellsX, &outInfo.cellsZ, &outInfo.cellSize) != 0;
    }

    bool sampleSurface(EntityHandle terrainEntity, float x, float z, float &outHeight, Vec3 &outNormal) {
        const Panda::Scripting::TerrainHostApi *api = table();
        if (api == nullptr) { return false; }
        float normal[3] = {0.f, 1.f, 0.f};
        const uint32_t ok = api->sampleSurface(terrainEntity.id, x, z, &outHeight, normal);
        outNormal = Vec3(normal[0], normal[1], normal[2]);
        return ok != 0;
    }

    bool raycast(
        EntityHandle terrainEntity,
        Vec3 origin,
        Vec3 direction,
        float maxDistance,
        Vec3 &outPoint,
        Vec3 &outNormal
    ) {
        const Panda::Scripting::TerrainHostApi *api = table();
        if (api == nullptr) { return false; }
        const float originArray[3] = {origin.x, origin.y, origin.z};
        const float directionArray[3] = {direction.x, direction.y, direction.z};
        float point[3] = {};
        float normal[3] = {};
        const uint32_t ok = api->raycast(terrainEntity.id, originArray, directionArray, maxDistance, point, normal);
        outPoint = Vec3(point[0], point[1], point[2]);
        outNormal = Vec3(normal[0], normal[1], normal[2]);
        return ok != 0;
    }

    bool setHeights(
        EntityHandle terrainEntity,
        uint32_t minX,
        uint32_t minZ,
        uint32_t maxX,
        uint32_t maxZ,
        std::span<const float> heights
    ) {
        const Panda::Scripting::TerrainHostApi *api = table();
        if (api == nullptr) { return false; }
        if (maxX < minX || maxZ < minZ) { return false; }
        const uint64_t count = static_cast<uint64_t>(maxX - minX + 1) * (maxZ - minZ + 1);
        if (heights.size() != count) { return false; }
        return api->setHeights(terrainEntity.id, minX, minZ, maxX, maxZ, heights.data()) != 0;
    }

    std::vector<float> getHeights(
        EntityHandle terrainEntity,
        uint32_t minX,
        uint32_t minZ,
        uint32_t maxX,
        uint32_t maxZ
    ) {
        const Panda::Scripting::TerrainHostApi *api = table();
        if (api == nullptr) { return {}; }
        if (maxX < minX || maxZ < minZ) { return {}; }
        const uint64_t count = static_cast<uint64_t>(maxX - minX + 1) * (maxZ - minZ + 1);
        std::vector<float> heights(count);
        if (api->getHeights(terrainEntity.id, minX, minZ, maxX, maxZ, heights.data(), static_cast<uint32_t>(heights.size())) == 0) {
            return {};
        }
        return heights;
    }

} // namespace TerrainAPI

} // namespace Bamboo
