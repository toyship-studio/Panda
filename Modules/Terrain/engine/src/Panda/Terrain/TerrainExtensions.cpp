#include "Panda/Terrain/TerrainExtensions.hpp"

#include <Panda/Runtime/GameFiles.hpp>
#include "Panda/Terrain/TerrainLodSettings.hpp"
#include "Panda/Terrain/TerrainComponents.hpp"
#include "Panda/Assets/Base/AssetRefImpl.hpp"
#include "Panda/Extensions/Extensions.hpp"
#include "Panda/GameLogic/Entity.hpp"
#include "Panda/GameLogic/World.hpp"
#include "Panda/Terrain/TerrainDtos.hpp"
#include "Panda/Terrain/FloraDistances.hpp"
#include "Panda/Terrain/TerrainAsset.hpp"
#include "Panda/Terrain/TerrainResources.hpp"
#include "Panda/Terrain/TerrainScriptHost.hpp"
#include "Panda/Terrain/TerrainSerialization.hpp"
#include "Panda/Terrain/TerrainSystem.hpp"

#include <Fern/Files/AtomicWrite.hpp>

#include <istream>
#include <memory>
#include <sstream>

namespace Panda {

template class AssetRef<TerrainAsset>;

namespace Terrain {

    namespace {

        // --- Components.

        void encodeTerrainComponent(Rain::Encoder &encoder, Entity entity) {
            TerrainComponent &terrain = entity.getComponent<TerrainComponent>();
            TerrainComponentDto dto;
            dto.terrain = terrain.terrain.getId();
            dto.material = terrain.material.getId();
            dto.physicsEnabled = terrain.physicsEnabled;
            encoder.encode("terrainComponent", dto);
        }
        void decodeTerrainComponent(Rain::Decoder &decoder, Entity entity) {
            TerrainComponentDto dto;
            if (!decoder.decode("terrainComponent", dto)) { return; }
            TerrainComponent &terrain = entity.addComponent<TerrainComponent>();
            terrain.terrain = AssetRef<Asset>(dto.terrain);
            terrain.material = AssetRef<Asset>(dto.material);
            terrain.physicsEnabled = dto.physicsEnabled;
        }

        // --- .terrain assets.

        Asset *loadTerrain(Foundation::AllocatorI *allocator, const path_t &path) {
            const std::unique_ptr<std::istream> file = GameFiles::open(path); // of the project, or of the pack of a game
            if (!file || !TerrainSerialization::readHeader(*file)) { return nullptr; }
            TerrainData data;
            FloraSettings flora;
            FloraPoints trees;
            FloraPoints grassPoints;
            if (!TerrainSerialization::readPayload(*file, data, flora, trees, grassPoints)) { return nullptr; }
            return F_NEW(allocator, TerrainAsset)(
                std::move(data), std::move(flora), std::move(trees), std::move(grassPoints)
            );
        }
        // What a terrain names: the meshes and the materials of its vegetation.
        void encodeTerrainReferences(const path_t &path, Rain::Encoder &references) {
            const std::unique_ptr<std::istream> file = GameFiles::open(path);
            if (!file || !TerrainSerialization::readHeader(*file)) { return; }
            TerrainData data;
            FloraSettings flora;
            FloraPoints trees;
            FloraPoints grassPoints;
            if (!TerrainSerialization::readPayload(*file, data, flora, trees, grassPoints)) { return; }
            TerrainSerialization::encodeFloraReferences(flora, references);
        }
        Asset *placeholderTerrain(Foundation::AllocatorI *allocator) {
            return F_NEW(allocator, TerrainAsset)(TerrainData{});
        }
        bool saveTerrain(Asset &asset, const path_t &path) {
            auto &terrain = static_cast<TerrainAsset &>(asset);
            std::ostringstream bytes;
            TerrainSerialization::write(
                bytes, terrain.getData(), terrain.getFloraSettings(), terrain.getPoints(FloraList::Trees),
                terrain.getPoints(FloraList::Grass)
            );
            return Fern::writeFileAtomically(path, bytes.view());
        }

    } // namespace

    void registerExtensions(Extensions &extensions) {
        extensions.components.add(
            componentType<TerrainComponent>("terrainComponent", encodeTerrainComponent, decodeTerrainComponent)
        );
        AssetKind kind;
        kind.name = "terrain";
        kind.type = ASSET_TYPE;
        kind.displayName = "Terrain";
        kind.folder = "Terrains";
        kind.extensions = {".terrain"};
        kind.load = loadTerrain;
        kind.placeholder = placeholderTerrain;
        kind.save = saveTerrain;
        kind.encodeReferences = encodeTerrainReferences;
        extensions.assetKinds.add(std::move(kind));
        extensions.worldSystems.add(worldSystem());
        // Settings of the project: how far the terrain and the flora are drawn — what a frame may
        // cost, the same for every terrain of the game (the export gives them to the game).
        extensions.settings.add(settingsType<TerrainLodSettings>(SettingsScope::Project, "terrain"));
        extensions.settings.add(settingsType<FloraDistances>(SettingsScope::Project, "flora"));
        extensions.resourceProviders.add(Resources::provider());
        extensions.scriptHostApis.add(scriptHostApiTable());
    }

} // namespace Terrain

} // namespace Panda
