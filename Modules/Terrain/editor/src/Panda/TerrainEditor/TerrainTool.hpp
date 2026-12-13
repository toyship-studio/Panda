#pragma once

#include <PandaEditorKit/EditorExtensions.hpp> // Editor::ViewportTool, Panda::HelperLine

#include <Panda/GameLogic/Camera.hpp>
#include <Panda/GameLogic/World.hpp>
#include <Panda/Terrain/TerrainAsset.hpp>
#include <Panda/Terrain/TerrainBrush.hpp>

#include <cstdint>
#include <string>

namespace Panda {

// Terrain brush tool. Only one is up: each lives on the page of the form of what it edits.
enum class TerrainToolKind : uint32_t {
    None = 0,
    Sculpt = 1, // relief: Raise/Flatten/Smooth
    Paint = 2,  // the ground: a splatmap layer
    Grass = 3,  // a grass layer: its mask (Painted/Combined placement) or its points (Points)
    Trees = 4,  // tree points of a layer
};

// Brush settings (the BRUSH section of a page of the terrain form). The canonical state is one
// per editor — in TerrainTool; the forms edit it and call settingsChanged().
struct TerrainBrushSettings {
    // The target is the asset of the tab the brush was taken up in (0 = no brush). The instance
    // under the cursor is edited, the edit goes into the shared asset.
    uint32_t assetId = 0;
    TerrainToolKind tool = TerrainToolKind::None;
    float radius = 6.f; // shared by all tools

    // Sculpt
    TerrainBrushMode sculptMode = TerrainBrushMode::Raise; // without Paint: soil is its own tool
    bool subtract = false;
    float strength = 4.f; // m/s of surface movement (Flatten/Smooth — convergence speed)

    // Paint
    int paintLayer = 1;        // soil layer 1..4 (the meaning of the layers is set by the user)
    float paintStrength = 4.f; // spray rate

    // Grass: writes the layer's painted mask channel or, for a layer placed by points, plants
    // and removes its plants — touching neither the relief nor the soil.
    uint32_t grassLayer = 0; // GrassLayer::id of the layer the brush edits
    bool grassErase = false;
    float grassStrength = 2.f; // fraction of full density per second

    // Trees: plants/removes the tree points of a layer.
    uint32_t treeLayer = 0; // TreeLayer::id
    bool treeErase = false;
    float treeSpacing = 6.f;   // minimum distance between trees when planting, m
    float treeRate = 8.f;      // planting attempts per second
    bool treeEraseAll = false; // erase the trees of all layers, not only of the selected one

    bool isActive() const {
        return assetId != 0 && tool != TerrainToolKind::None;
    }
};

// Editor terrain brush tool (EDIT mode) — a viewport tool of the module's editor part
// (Editor::ViewportTool): a raycast from the cursor over the instances of the target asset,
// paint-flow while the LMB is held (strength × dt, applied along the way of the cursor), a halo
// over the surface, a stroke (down→up) = one undo command in the stack of THIS terrain document
// (not of the world). An active brush is an editing session in the host's viewport (border,
// banner, Stop; Undo and Save are addressed to the document while the Scene has the keyboard).
class TerrainTool final : public Editor::ViewportTool {
public:
    // The canonical settings: the forms edit them and call settingsChanged() — the viewport session
    // follows isActive(): the brush is taken up → begin with a caption of what it does (and again
    // when that changes), put down → end.
    TerrainBrushSettings &settings() {
        return m_settings;
    }
    const TerrainBrushSettings &settings() const {
        return m_settings;
    }
    void settingsChanged();
    // Release the brush (Stop of the banner, closing of the document tab): the parameters stay, the
    // target and the tool are reset, the asset's forms are re-read (the toggle goes off).
    void release();

    // The brush claims the viewport LMB: it is on and the world has an instance of the target asset
    // (a gate for rect-select and the gizmo, even when the cursor misses the surface).
    bool isDriving() const override {
        return m_driving;
    }

    // Per-frame drive (EDIT only): a ray from the cursor, application while the LMB is held,
    // completion of the stroke with an undo command on release.
    void update(const Editor::ViewportToolFrame &frame) override;

    // Brush halo: rings seated on the surface.
    void appendHelperLines(
        std::vector<HelperLine> &lines, const glm::mat4 &viewProj, PandaUI::Rect viewportFrame
    ) const override;

private:
    struct Target {
        Entity entity;
        AssetRef<TerrainAsset> terrain;
        glm::mat4 transform = glm::mat4(1.f);
        glm::mat4 inverseTransform = glm::mat4(1.f);
    };

    // Instances of settings.assetId in the world: under the cursor ray — the one nearest to the
    // camera (writes m_hasHit/m_hitLocal), otherwise the first valid one (the target is needed for
    // the LMB gate).
    bool resolveTarget(
        World &world, const glm::vec3 &cameraPosition, const glm::vec3 &worldDir,
        float maxDistance, Target &outTarget
    );
    // The layer of the Grass brush; nullptr — it is gone.
    const GrassLayer *grassLayer(const Target &target) const;
    // The painted mask channel of the Grass brush's target layer; -1 = the brush has no mask to
    // paint (the layer is missing, is placed by rules only or by points).
    int resolveGrassChannel(const Target &target) const;
    // What the banner of the Scene says the brush does: "Planting Oak — land.terrain".
    std::string sessionTitle() const;
    // What a stroke that edits points does: the Trees brush, and the Grass brush on a layer
    // placed by points.
    struct PointBrush {
        FloraList list = FloraList::Trees;
        uint32_t layer = 0;    // the layer planted; erased: 0 — the plants of any layer
        bool erase = false;
        float spacing = 1.f;   // a plant is not put closer than this to another
        bool spacingToAny = false; // to a plant of any layer of the list, not only of its own
        float rate = 0.f;      // planting attempts per second
        float scaleMin = 1.f;  // the size of a new plant
        float scaleMax = 1.f;
    };
    // false = the brush edits no points now (another tool, a layer that is not placed by points
    // or was deleted).
    bool resolvePointBrush(const Target &target, PointBrush &outBrush) const;
    // One application of the stroke's brush at a place of the terrain (local meters).
    void dab(const Target &target, float centerX, float centerZ, float deltaTime);
    void dabPoints(const Target &target, float centerX, float centerZ, float deltaTime);
    void beginStroke(const Target &target, const glm::vec3 &hitLocal);
    void finishStroke();

    TerrainBrushSettings m_settings;
    bool m_sessionOpen = false; // the editing session of the Scene is this brush's
    bool m_driving = false;
    bool m_viewportHovered = false;

    // The frame's aim point (for the halo): valid when m_hasHit.
    bool m_hasHit = false;
    glm::vec3 m_hitLocal = {}; // point on the surface in terrain local space
    glm::mat4 m_hitTransform = glm::mat4(1.f);
    AssetRef<TerrainAsset> m_hitTerrain; // for sampleSurface when building the rings

    // The active stroke (the LMB is held). The stroke kind is fixed at the start: changing the tool
    // in the form in the middle of a stroke does not break it.
    bool m_strokeActive = false;
    TerrainToolKind m_strokeTool = TerrainToolKind::None;
    int m_strokeGrassChannel = 0;
    AssetId m_strokeAssetId = 0;
    bool m_strokePoints = false;                   // the stroke edits points (m_pointBrush)
    PointBrush m_pointBrush;
    std::vector<FloraPoint> m_strokePointsAdded;   // a stroke of points: the planted ones
    std::vector<FloraPoint> m_strokePointsRemoved; // and the removed ones — the undo command contents
    float m_pointBudget = 0.f;                     // accumulated planting attempts (rate × dt)
    uint32_t m_pointSeed = 0;                      // tick of the planting position generator
    std::vector<uint16_t> m_strokeBeforeHeights;  // full copy of the heights (uint16) at stroke start
    std::vector<uint8_t> m_strokeBeforeLayers;    // full copy of the layers at stroke start
    std::vector<uint8_t> m_strokeBeforeFloraMask; // copy of the painted mask (Grass stroke)
    TerrainBrushRegion m_strokeRegion;
    bool m_strokeHasLast = false; // the stroke has a previous place to draw the way from
    glm::vec2 m_strokeLast = {};  // that place (local x, z)
    float m_flattenTarget = 0.f; // height of the stroke's start point (the Flatten target)
};

} // namespace Panda
