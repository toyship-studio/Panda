#include "Panda/TerrainEditor/TerrainEditorExtensions.hpp"

#include "Panda/TerrainEditor/TerrainEditorForm.hpp"
#include "Panda/TerrainEditor/TerrainIcons.hpp"
#include "Panda/TerrainEditor/TerrainTool.hpp"

#include <PandaEditorKit/ComponentCommands.hpp>
#include <PandaEditorKit/EditorExtensions.hpp>
#include <PandaEditorKit/EditorHost.hpp>
#include <PandaEditorKit/SettingsCommands.hpp>
#include <PandaEditorKit/Widgets/FormWidgets.hpp>
#include <PandaEditorKit/Widgets/Typography.hpp>

#include <Fern/Files/AtomicWrite.hpp>
#include <Foundation/Foundation.hpp>
#include <Miren/Miren.hpp>
#include <Panda/Assets/MaterialAsset.hpp>
#include <Panda/GameLogic/World.hpp>
#include <Panda/Terrain/FloraDistances.hpp>
#include <Panda/Terrain/FloraSettings.hpp>
#include <Panda/Terrain/TerrainComponents.hpp>
#include <Panda/Terrain/TerrainData.hpp>
#include <Panda/Terrain/TerrainFlora.hpp>
#include <Panda/Terrain/TerrainLodSettings.hpp>
#include <Panda/Terrain/TerrainResources.hpp>
#include <Panda/Terrain/TerrainSerialization.hpp>
#include <Panda/Terrain/FloraPoints.hpp>
#include <Panda/Terrain/TerrainVertex.hpp>

#include <sstream>
#include <memory>
#include <unordered_set>

namespace TerrainEditor {

using namespace Editor;
using namespace PandaUI;

namespace {

    Panda::TerrainTool *s_tool = nullptr; // the viewport tool — owned by the editor registry

    // ---- The inspector section of the terrain: what the WORLD says of it — which terrain, with
    // which material, with physics or without. The land itself (the heights, the ground, the
    // vegetation, the brushes) is the .terrain file and is edited in its tab; it opens as every
    // asset a field names does, by a double click on the field.

    void buildTerrainComponentSection(CollapsibleSection &section, const ComponentInspectorContext &context) {
        using Component = Panda::TerrainComponent;
        Panda::Entity primary = context.entities.front();
        auto data = std::make_shared<Component>(primary.getComponent<Component>());
        Panda::World *world = &context.world;
        const std::vector<Panda::Entity> entities = context.entities;
        auto emit = [world, entities, data] { commitComponent<Component>(*world, entities, *data); };
        addAssetRow(section, "Terrain", "terrain", static_cast<uint32_t>(data->terrain.getId()), [data, emit](uint32_t id) {
            data->terrain = assetRefOf(id);
            emit();
        }, "terrain");
        // An empty material = the module's built-in terrain material (the sky pattern).
        addAssetRow(section, "Material", "material", static_cast<uint32_t>(data->material.getId()), [data, emit](uint32_t id) {
            data->material = assetRefOf(id);
            emit();
        }, "material");
        addToggleRow(section, "Physics", data->physicsEnabled, [data, emit](bool on) {
            data->physicsEnabled = on;
            emit();
        }, "physicsEnabled");
    }

    // ---- Settings sections: the module's sections of the project settings ("terrain" and "flora"
    // of project.json, GameContext::getProjectSettings) — how far the terrain and the flora are
    // drawn, meters: what a frame may cost, the same for every terrain of the game. An edit is a
    // step of the history of the project settings and waits for Save, as every one there does.

    template<typename T, typename Field>
    std::shared_ptr<PropertyRow> addDistanceRow(
        CollapsibleSection &section, const char *title, float min, float max, const T &value, Field field
    ) {
        return addNumberRow(section, title, min, max, value.*field, [field](float v) {
            editSettings<T>(Panda::SettingsScope::Project, [field, v](T &settings) { settings.*field = v; });
        });
    }

    template<typename T, typename Field>
    void addWidthRow(CollapsibleSection &section, const char *title, const T &value, Field field) {
        addIntegerRow(section, title, 0, 256, value.*field, [field](int v) {
            editSettings<T>(Panda::SettingsScope::Project, [field, v](T &settings) { settings.*field = v; });
        });
    }

    void buildTerrainSettings(CollapsibleSection &section, Panda::TypeContext &store) {
        using Lod = Panda::TerrainLodSettings;
        const Lod &lod = store.get<Lod>();
        addDistanceRow(section, "LOD 1 Distance", 8.f, 4096.f, lod, &Lod::lod1);
        addDistanceRow(section, "LOD 2 Distance", 8.f, 8192.f, lod, &Lod::lod2);
        addDistanceRow(section, "Draw Distance", 0.f, 16384.f, lod, &Lod::drawDistance)
            ->setHelp("How far from the camera the terrain is drawn, m; 0 — all of it");
        // Width of the LOD grid rings (tiles): rings 2–4 — from the nearest to the farthest.
        addWidthRow(section, "Ring 2 Width", lod, &Lod::ring2Width);
        addWidthRow(section, "Ring 3 Width", lod, &Lod::ring3Width);
        addWidthRow(section, "Ring 4 Width", lod, &Lod::ring4Width);
    }

    void buildFloraSettings(CollapsibleSection &section, Panda::TypeContext &store) {
        using Flora = Panda::FloraDistances;
        const Flora &flora = store.get<Flora>();
        addDistanceRow(section, "Grass Distance", 10.f, 1000.f, flora, &Flora::grass);
        addDistanceRow(section, "Grass Dissolve", 0.f, 1000.f, flora, &Flora::grassDissolve)
            ->setHelp("Where the grass meshes have dissolved, m; 0 — at the grass distance");
        addDistanceRow(section, "Tree Distance", 10.f, 4000.f, flora, &Flora::tree);
        addDistanceRow(section, "Imposter Distance", 0.f, 16000.f, flora, &Flora::imposter);
    }

    // ---- "New Terrain": an empty terrain is created flat (no noise, no generation).

    Panda::path_t createTerrain(const Panda::path_t &directory) {
        const Panda::path_t path = uniqueAssetPath(directory, "Terrain", ".terrain");
        // cellSize 2: a height detail of 1 m is excessive for the relief, while memory grows
        // quadratically — the same meters with a grid four times smaller.
        std::ostringstream bytes;
        Panda::TerrainSerialization::write(
            bytes, Panda::TerrainData::makeFlat(128, 128, 2.f), Panda::FloraSettings{}, Panda::FloraPoints{},
            Panda::FloraPoints{}
        );
        std::string error;
        if (!Fern::writeFileAtomically(path, bytes.view(), &error)) {
            LOG_ERROR_EDITOR("The terrain is not made: %s.", error.c_str());
            return {};
        }
        return path;
    }

    // ---- Per-frame flora statistics (visible blocks, plant instances, reseeds).
    void collectFloraStatistics(uint32_t *values) {
        const Panda::TerrainFlora::FrameStats stats = Panda::TerrainFlora::consumeFrameStats();
        values[0] = stats.visibleBlocks;
        values[1] = stats.instances;
        values[2] = stats.rebuilds;
    }

    // ---- The preview of a terrain material: the primitive shows pure layer 1. The layer weights
    // of a terrain live in the splatmap and its vertex is thin (TerrainVertex), so the primitive
    // is packed into that format and gets a splatmap of one texel.

    bool isTerrainMaterial(Panda::MaterialAsset &material) {
        return material.getShaderAsset().getId() == Panda::Terrain::Resources::shader.getId();
    }

    Miren::VertexLayoutHandle thinVertexLayout() {
        return Panda::Terrain::Resources::vertexLayout;
    }

    Foundation::Memory packThinVertices(const std::vector<Panda::Vertex> &vertices, uint32_t &outSize) {
        std::vector<Panda::TerrainVertex> thin;
        thin.reserve(vertices.size());
        for (const Panda::Vertex &vertex : vertices) { thin.emplace_back(vertex.pos, vertex.normal, vertex.uv); }
        outSize = static_cast<uint32_t>(sizeof(Panda::TerrainVertex) * thin.size());
        return Foundation::Memory::copying(thin.data(), outSize);
    }

    // Splatmap placeholder: a single texel with the weight of layer 1 (lives until the process ends).
    void bindSplatmapStub(Miren::ViewId view) {
        static Miren::TextureHandle s_splatmap = [] {
            Foundation::Memory data = Foundation::Memory::alloc(sizeof(uint32_t));
            *static_cast<uint32_t *>(data.data) = 0x000000FF; // RGBA8: R=255 — layer 1
            Miren::TextureCreate create;
            create.m_data = data;
            return Miren::createTexture(create);
        }();
        Miren::addViewInputTexture(view, "splatmap", s_splatmap);
    }

    std::unique_ptr<AssetEditor> createEditor(const AssetEditorContext &context) {
        return std::make_unique<TerrainAssetEditor>(context);
    }

} // namespace

Panda::TerrainTool &terrainTool() {
    PND_ASSERT(s_tool != nullptr, "Terrain editor part is not registered");
    return *s_tool;
}

void registerExtensions(EditorExtensions &extensions) {
    extensions.iconFolders.push_back("terrain-icons"); // the module's editor/resources/terrain-icons → the editor bundle

    ComponentInspector inspector;
    inspector.component = "terrainComponent";
    inspector.displayName = "Terrain";
    inspector.icon = Ic::Terrain;
    inspector.setPresence = setComponentPresence<Panda::TerrainComponent>;
    inspector.build = buildTerrainComponentSection;
    extensions.componentInspectors.add(std::move(inspector));

    // The form of a terrain stands at the right of the Scene: its brushes work in the Scene, and
    // what a row of it changes is seen there at once.
    extensions.assetKinds.add({"terrain", Ic::Terrain, Color(0x86A65BFF), createEditor, Dock::Right});
    extensions.assetCreators.push_back({"Terrain", createTerrain}); // flat 128×128

    s_tool = static_cast<Panda::TerrainTool *>(&extensions.viewportTools.add(std::make_unique<Panda::TerrainTool>()));

    extensions.settingsSections.push_back({Panda::SettingsScope::Project, "TERRAIN", buildTerrainSettings});
    extensions.settingsSections.push_back({Panda::SettingsScope::Project, "FLORA", buildFloraSettings});

    extensions.statistics.push_back({"FLORA", {"Blocks", "Plants", "Rebuilds"}, collectFloraStatistics});

    MaterialPreview preview;
    preview.matches = isTerrainMaterial;
    preview.vertexLayout = thinVertexLayout;
    preview.packVertices = packThinVertices;
    preview.bindInputs = bindSplatmapStub;
    extensions.materialPreviews.push_back(preview);
}

} // namespace TerrainEditor
