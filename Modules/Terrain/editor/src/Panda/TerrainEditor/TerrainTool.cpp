#include "Panda/TerrainEditor/TerrainTool.hpp"

#include <PandaEditorKit/EditorHost.hpp>

#include <Panda/GameLogic/GameContext.hpp>
#include <Panda/Terrain/TerrainCommands.hpp>
#include <Panda/Terrain/TerrainComponents.hpp>
#include <Panda/WorldCommands/CommandHistory.hpp>

#include <algorithm>
#include <cmath>

namespace Panda {

namespace {

    constexpr float HALO_LIFT = 0.08f; // lift of the rings above the surface (against z-fighting)
    constexpr int HALO_SEGMENTS = 48;
    constexpr float TWO_PI = 6.28318530718f;
    // Planting attempts of one frame: a dense layer under a wide brush fills over a few frames
    // instead of stalling one.
    constexpr int MAX_ATTEMPTS_PER_TICK = 2000;
    // A stroke is applied along the way of the cursor in steps of this share of the brush radius.
    constexpr float DAB_STEP = 0.25f;
    constexpr int MAX_DABS_PER_TICK = 64; // a jump across the land is not walked whole in one frame

    // Hash → [0, 1): planting positions of a stroke of points (seed — its attempt counter).
    float hash01(uint32_t a, uint32_t b) {
        uint32_t h = a * 374761393u + b * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFFu) / 16777216.f;
    }

    // World → window; false — the point is behind the camera.
    bool projectPoint(
        const glm::mat4 &viewProj, PandaUI::Rect viewportFrame, const glm::vec3 &point,
        PandaUI::Point &out
    ) {
        const glm::vec4 clip = viewProj * glm::vec4(point, 1.f);
        if (clip.w <= 0.f) { return false; }
        out.x = viewportFrame.origin.x + (clip.x / clip.w * 0.5f + 0.5f) * viewportFrame.size.width;
        out.y = viewportFrame.origin.y +
                (1.f - (clip.y / clip.w * 0.5f + 0.5f)) * viewportFrame.size.height;
        return true;
    }

    // Strokes are undo commands of the terrain DOCUMENT, not of the world (the document model): the
    // host provides the stack.
    CommandHistory *strokeUndoStack(AssetId terrainId) {
        return &Editor::editorHost().assetUndoStack(terrainId);
    }

} // namespace

bool TerrainTool::resolveTarget(
    World &world,
    const glm::vec3 &cameraPosition,
    const glm::vec3 &worldDir,
    float maxDistance,
    Target &outTarget
) {
    // The brush belongs to the terrain editor tab: the target is ITS asset; there may be several
    // instances in the world, the one under the cursor gets painted (the data is shared by all).
    if (m_settings.assetId == 0) { return false; }
    Target base;
    base.terrain = AssetRef<TerrainAsset>{AssetId(m_settings.assetId)};
    if (base.terrain.get() == nullptr || !base.terrain->getData().isValid()) { return false; }

    bool found = false;
    float bestDistance = 0.f;
    auto view = world.getAllEntitiesWith<IdComponent, TerrainComponent>();
    for (auto handle : view) {
        if (view.get<TerrainComponent>(handle).terrain.getId() != AssetId(m_settings.assetId)) { continue; }
        Entity entity = world.getById(view.get<IdComponent>(handle).id);
        if (!entity.isValid()) { continue; }
        Target candidate = base;
        candidate.entity = entity;
        candidate.transform = world.getWorldSpaceTransformMatrix(entity);
        candidate.inverseTransform = glm::inverse(candidate.transform);
        const glm::vec3 localOrigin =
            glm::vec3(candidate.inverseTransform * glm::vec4(cameraPosition, 1.f));
        const glm::vec3 localDir =
            glm::normalize(glm::vec3(candidate.inverseTransform * glm::vec4(worldDir, 0.f)));
        glm::vec3 hitPoint, hitNormal;
        if (base.terrain->getData().raycast(localOrigin, localDir, maxDistance, hitPoint, hitNormal)) {
            const glm::vec3 worldHit = glm::vec3(candidate.transform * glm::vec4(hitPoint, 1.f));
            const float distance = glm::length(worldHit - cameraPosition);
            if (!m_hasHit || distance < bestDistance) {
                bestDistance = distance;
                m_hasHit = true;
                m_hitLocal = hitPoint;
                outTarget = candidate;
            }
        } else if (!found) {
            outTarget = candidate; // fallback without a hit: the LMB gate is there, the halo is not
        }
        found = true;
    }
    return found;
}

const GrassLayer *TerrainTool::grassLayer(const Target &target) const {
    for (const GrassLayer &layer : target.terrain->getFloraSettings().grass) { // flora lives in the asset
        if (layer.id == m_settings.grassLayer) { return &layer; }
    }
    return nullptr;
}

int TerrainTool::resolveGrassChannel(const Target &target) const {
    const GrassLayer *layer = grassLayer(target);
    // The channel is not read by a layer placed by rules only, or by points.
    if (layer == nullptr || layer->placement == GrassPlacement::Procedural || layer->placement == GrassPlacement::Points) {
        return -1;
    }
    return static_cast<int>(layer->maskChannel);
}

bool TerrainTool::resolvePointBrush(const Target &target, PointBrush &outBrush) const {
    const FloraSettings &flora = target.terrain->getFloraSettings();
    PointBrush brush;
    if (m_settings.tool == TerrainToolKind::Trees) {
        brush.list = FloraList::Trees;
        brush.erase = m_settings.treeErase;
        brush.layer = m_settings.treeErase && m_settings.treeEraseAll ? 0u : m_settings.treeLayer;
        brush.spacing = m_settings.treeSpacing;
        brush.spacingToAny = true; // trees of different kinds do not grow into each other either
        brush.rate = m_settings.treeRate;
        const TreeLayer *layer = nullptr;
        for (const TreeLayer &candidate : flora.trees) {
            if (candidate.id == m_settings.treeLayer) { layer = &candidate; }
        }
        // Erasing needs no layer; planting — an existing one.
        if (layer == nullptr && !brush.erase) { return false; }
        if (layer != nullptr) {
            brush.scaleMin = layer->scaleMin;
            brush.scaleMax = layer->scaleMax;
        }
        outBrush = brush;
        return true;
    }
    if (m_settings.tool != TerrainToolKind::Grass) { return false; }
    const GrassLayer *grass = grassLayer(target);
    if (grass == nullptr || grass->placement != GrassPlacement::Points) { return false; }
    const GrassLayer &layer = *grass;
    brush.list = FloraList::Grass;
    brush.erase = m_settings.grassErase;
    brush.layer = layer.id;
    brush.spacing = std::max(layer.spacing, 0.05f);
    // The strength is the share of the full density a second gives: the circle of the brush
    // holds about one plant per spacing².
    brush.rate = m_settings.grassStrength * 3.14159265f * m_settings.radius * m_settings.radius /
                 (brush.spacing * brush.spacing);
    brush.scaleMin = layer.scaleMin;
    brush.scaleMax = layer.scaleMax;
    outBrush = brush;
    return true;
}

// A dab of a stroke of points. Planting is spraying: rate attempts per second, the position is
// uniform within the brush circle; a point closer than the spacing to a plant already there is
// not placed (a held brush saturates the circle and does not densify it further). Erasing — the
// plants of the circle.
void TerrainTool::dabPoints(const Target &target, float centerX, float centerZ, float deltaTime) {
    TerrainAsset &asset = *target.terrain.get();
    const PointBrush &brush = m_pointBrush;
    if (brush.erase) {
        asset.erasePoints(brush.list, centerX, centerZ, m_settings.radius, brush.layer, m_strokePointsRemoved);
        return;
    }
    const TerrainData &data = asset.getData();
    const float extentX = static_cast<float>(data.cellsX) * data.cellSize;
    const float extentZ = static_cast<float>(data.cellsZ) * data.cellSize;
    m_pointBudget += brush.rate * deltaTime;
    const int attempts = std::min(static_cast<int>(m_pointBudget), MAX_ATTEMPTS_PER_TICK);
    // What a frame cannot take is not owed to the next one.
    m_pointBudget = std::min(m_pointBudget - static_cast<float>(attempts), 1.f);
    for (int attempt = 0; attempt < attempts; attempt++) {
        const uint32_t seed = ++m_pointSeed;
        const float distance = m_settings.radius * std::sqrt(hash01(seed, 1u)); // uniform over the area
        const float angle = TWO_PI * hash01(seed, 2u);
        FloraPoint point;
        point.x = centerX + distance * cosf(angle);
        point.z = centerZ + distance * sinf(angle);
        if (point.x < 0.f || point.z < 0.f || point.x >= extentX || point.z >= extentZ) { continue; }
        if (asset.getPoints(brush.list).anyWithin(point.x, point.z, brush.spacing, brush.spacingToAny ? 0u : brush.layer)) {
            continue;
        }
        point.yaw = TWO_PI * hash01(seed, 3u);
        point.scale = glm::mix(brush.scaleMin, brush.scaleMax, hash01(seed, 4u));
        point.layer = brush.layer;
        asset.plantPoint(brush.list, point);
        m_strokePointsAdded.push_back(point);
    }
}

// One application of the brush of the stroke at a place of the terrain, for a share of the frame.
void TerrainTool::dab(const Target &target, float centerX, float centerZ, float deltaTime) {
    if (m_strokePoints) {
        dabPoints(target, centerX, centerZ, deltaTime);
        return;
    }
    TerrainAsset &asset = *target.terrain.get();
    if (m_strokeTool == TerrainToolKind::Grass) {
        const TerrainBrushRegion touched = TerrainBrush::applyFloraPaint(
            asset.getData(), centerX, centerZ, m_settings.radius, static_cast<uint32_t>(m_strokeGrassChannel),
            m_settings.grassErase, m_settings.grassStrength, deltaTime
        );
        if (!touched.touched) { return; }
        m_strokeRegion.extendRegion(touched);
        // The mask touches neither the geometry nor the splatmap — only a reseed of flora blocks.
        asset.markFloraMaskDirty(touched.minX, touched.minZ, touched.maxX, touched.maxZ);
        return;
    }
    const bool paint = m_strokeTool == TerrainToolKind::Paint;
    const TerrainBrushRegion touched =
        paint ? TerrainBrush::applyPaint(
                    asset.getData(), centerX, centerZ, m_settings.radius, static_cast<uint8_t>(m_settings.paintLayer),
                    m_settings.paintStrength, deltaTime
                )
              : TerrainBrush::applyTick(
                    asset.getData(), m_settings.sculptMode, m_settings.subtract, centerX, centerZ, m_settings.radius,
                    m_settings.strength, m_flattenTarget, deltaTime
                );
    if (!touched.touched) { return; }
    m_strokeRegion.extendRegion(touched);
    if (paint) {
        asset.markLayersDirty(touched.minX, touched.minZ, touched.maxX, touched.maxZ); // the splatmap, no remesh
    } else {
        asset.markVerticesDirty(touched.minX, touched.minZ, touched.maxX, touched.maxZ);
    }
    asset.setChanged(true);
}

void TerrainTool::beginStroke(const Target &target, const glm::vec3 &hitLocal) {
    m_strokeActive = true;
    m_strokeHasLast = false;
    m_strokeTool = m_settings.tool;
    m_strokeAssetId = target.terrain.getId();
    m_flattenTarget = hitLocal.y;
    if (m_strokePoints) {
        m_strokePointsAdded.clear();
        m_strokePointsRemoved.clear();
        m_pointBudget = 1.f; // the first tick plants right away — a single click places a plant
    } else if (m_strokeTool == TerrainToolKind::Grass) {
        m_strokeBeforeFloraMask = target.terrain->getData().floraMask;
        m_strokeRegion = {};
    } else if (m_strokeTool == TerrainToolKind::Paint) {
        m_strokeBeforeLayers = target.terrain->getData().layers;
        m_strokeRegion = {};
    } else {
        m_strokeBeforeHeights = target.terrain->getData().heights;
        m_strokeRegion = {};
    }
}

void TerrainTool::finishStroke() {
    if (!m_strokeActive) { return; }
    m_strokeActive = false;

    TerrainAsset *asset = AssetRef<TerrainAsset>{m_strokeAssetId}.get();
    if (asset == nullptr) { return; }

    if (m_strokePoints) {
        if (m_strokePointsAdded.empty() && m_strokePointsRemoved.empty()) { return; }
        asset->commitPointEdits(m_pointBrush.list); // crowns of the occlusion volume — once per stroke
        EditTerrainPointsCommand command(
            m_strokeAssetId, m_pointBrush.list, std::move(m_strokePointsRemoved), std::move(m_strokePointsAdded)
        );
        m_strokePointsRemoved.clear();
        m_strokePointsAdded.clear();
        // The edits are already applied by the stroke ticks — the command is only for undo/redo.
        if (CommandHistory *stack = strokeUndoStack(m_strokeAssetId)) { stack->record(command); }
        // The form of the terrain counts the plants of its layers.
        Editor::editorHost().refreshAssetEditors(m_strokeAssetId);
        return;
    }

    if (m_strokeTool == TerrainToolKind::Grass) {
        if (!m_strokeRegion.touched) { return; }
        const TerrainData &data = asset->getData();
        if (m_strokeBeforeFloraMask.size() != data.floraMask.size()) {
            return; // resize in the middle of a stroke
        }
        const TerrainBrushRegion &region = m_strokeRegion;
        const uint32_t channel = static_cast<uint32_t>(m_strokeGrassChannel);
        std::vector<uint8_t> before;
        std::vector<uint8_t> after;
        // The stroke region is in vertex coordinates, while the mask lives on its own coarse grid:
        // the index is converted, the command still works per vertex (setFloraMaskAt itself
        // maps the write to the right node).
        const size_t floraStride = data.floraCountX();
        before.reserve(
            static_cast<size_t>(region.maxX - region.minX + 1) * (region.maxZ - region.minZ + 1)
        );
        after.reserve(before.capacity());
        for (uint32_t z = region.minZ; z <= region.maxZ; z++) {
            for (uint32_t x = region.minX; x <= region.maxX; x++) {
                const size_t base =
                    ((static_cast<size_t>(z >> data.floraShift)) * floraStride +
                     (x >> data.floraShift)) *
                    TerrainData::FLORA_MASK_CHANNELS;
                before.push_back(m_strokeBeforeFloraMask[base + channel]);
                after.push_back(data.floraMask[base + channel]);
            }
        }
        m_strokeBeforeFloraMask.clear();

        UpdateTerrainFloraCommand command(
            m_strokeAssetId, channel, region.minX, region.minZ, region.maxX, region.maxZ,
            std::move(before), std::move(after)
        );
        // The edits are already applied by the stroke ticks — the command is only for undo/redo.
        if (CommandHistory *stack = strokeUndoStack(m_strokeAssetId)) { stack->record(command); }
        return;
    }

    if (!m_strokeRegion.touched) { return; }
    const TerrainData &data = asset->getData();
    // The stroke changed either the layers (Paint) or the heights — the command holds that one.
    const bool paint = m_strokeTool == TerrainToolKind::Paint;
    if (paint ? m_strokeBeforeLayers.size() != data.layers.size() : m_strokeBeforeHeights.size() != data.heights.size()) {
        return; // resize in the middle of a stroke
    }

    const TerrainBrushRegion &region = m_strokeRegion;
    std::vector<float> before;
    std::vector<float> after;
    std::vector<uint8_t> beforeLayers;
    std::vector<uint8_t> afterLayers;
    const size_t rowStride = data.vertexCountX();  // heights — on the vertex grid
    const size_t layerStride = data.layerCountX(); // layers — on their own, coarser one
    const size_t vertices = static_cast<size_t>(region.maxX - region.minX + 1) * (region.maxZ - region.minZ + 1);
    if (paint) {
        beforeLayers.reserve(vertices * TerrainData::LAYER_COUNT);
        afterLayers.reserve(vertices * TerrainData::LAYER_COUNT);
    } else {
        before.reserve(vertices);
        after.reserve(vertices);
    }
    for (uint32_t z = region.minZ; z <= region.maxZ; z++) {
        for (uint32_t x = region.minX; x <= region.maxX; x++) {
            if (paint) {
                const size_t node = ((static_cast<size_t>(z >> data.layerShift)) * layerStride + (x >> data.layerShift)) *
                                    TerrainData::LAYER_COUNT;
                beforeLayers.insert(
                    beforeLayers.end(), m_strokeBeforeLayers.begin() + static_cast<std::ptrdiff_t>(node),
                    m_strokeBeforeLayers.begin() + static_cast<std::ptrdiff_t>(node + TerrainData::LAYER_COUNT)
                );
                afterLayers.insert(
                    afterLayers.end(), data.layers.begin() + static_cast<std::ptrdiff_t>(node),
                    data.layers.begin() + static_cast<std::ptrdiff_t>(node + TerrainData::LAYER_COUNT)
                );
            } else {
                // The command stores heights in meters — quantization remains a detail of the data.
                before.push_back(TerrainData::decodeHeight(m_strokeBeforeHeights[z * rowStride + x]));
                after.push_back(TerrainData::decodeHeight(data.heights[z * rowStride + x]));
            }
        }
    }
    m_strokeBeforeHeights.clear();
    m_strokeBeforeLayers.clear();

    UpdateTerrainCommand command(
        m_strokeAssetId, region.minX, region.minZ, region.maxX, region.maxZ, std::move(before),
        std::move(after), std::move(beforeLayers), std::move(afterLayers)
    );
    // The edits are already applied by the stroke ticks — the command is only for undo/redo.
    if (CommandHistory *stack = strokeUndoStack(m_strokeAssetId)) { stack->record(command); }
}

std::string TerrainTool::sessionTitle() const {
    const AssetId document(m_settings.assetId);
    AssetRef<TerrainAsset> terrain{document};
    std::string action;
    switch (m_settings.tool) {
        case TerrainToolKind::None: break;
        case TerrainToolKind::Sculpt: action = "Sculpting"; break;
        case TerrainToolKind::Paint: action = "Painting Ground " + std::to_string(m_settings.paintLayer); break;
        case TerrainToolKind::Grass: {
            // The name of the layer says what is painted; a layer placed by points is planted.
            std::string name = "Grass";
            bool points = false;
            if (terrain.isValid()) {
                for (const GrassLayer &layer : terrain->getFloraSettings().grass) {
                    if (layer.id != m_settings.grassLayer) { continue; }
                    if (!layer.name.empty()) { name = layer.name; }
                    points = layer.placement == GrassPlacement::Points;
                }
            }
            action = (m_settings.grassErase ? "Erasing " : points ? "Planting " : "Painting ") + name;
            break;
        }
        case TerrainToolKind::Trees: {
            std::string name = "Trees";
            if (terrain.isValid() && !(m_settings.treeErase && m_settings.treeEraseAll)) {
                for (const TreeLayer &layer : terrain->getFloraSettings().trees) {
                    if (layer.id == m_settings.treeLayer && !layer.name.empty()) { name = layer.name; }
                }
            }
            action = (m_settings.treeErase ? "Erasing " : "Planting ") + name;
            break;
        }
    }
    return action + " — " + Editor::editorHost().assetTitle(document);
}

void TerrainTool::settingsChanged() {
    Editor::EditorHost &host = Editor::editorHost();
    if (!m_settings.isActive()) {
        // The rows of a brush are edited while it is down too: only a session of its own ends.
        if (m_sessionOpen) {
            m_sessionOpen = false;
            host.endViewportEditing();
        }
        return;
    }
    m_sessionOpen = true;
    host.beginViewportEditing(sessionTitle(), AssetId(m_settings.assetId), [this] { release(); });
}

void TerrainTool::release() {
    const AssetId document(m_settings.assetId);
    m_settings.tool = TerrainToolKind::None;
    m_settings.assetId = 0;
    settingsChanged(); // the viewport session ends
    if (document != AssetId(0)) { Editor::editorHost().refreshAssetEditors(document); }
}

void TerrainTool::update(const Editor::ViewportToolFrame &frame) {
    World &world = frame.world;
    Camera &camera = frame.camera;
    const glm::mat4 &view = frame.view;
    const glm::vec3 &cameraPosition = frame.cameraPosition;
    const bool viewportHovered = frame.viewportHovered;
    const double deltaTime = frame.deltaTime;
    m_hasHit = false;
    m_driving = false;
    m_viewportHovered = viewportHovered;

    // Ray from the cursor: viewport-local position → far point → direction.
    const Vec2 screen(frame.pointerPosition.x, frame.pointerPosition.y);
    const Vec3 farPoint = camera.screenCoordToWorld(view, screen, camera.getFar());
    const glm::vec3 worldDir =
        glm::normalize(glm::vec3(farPoint.x, farPoint.y, farPoint.z) - cameraPosition);

    Target target;
    const bool hasTarget =
        m_settings.isActive() && resolveTarget(world, cameraPosition, worldDir, camera.getFar(), target);
    const bool mouseDown = frame.pointerDown;
    if (!hasTarget || (m_strokeActive && AssetId(m_settings.assetId) != m_strokeAssetId)) {
        finishStroke();
        if (!hasTarget) { return; }
    }
    m_driving = true;
    m_hitTerrain = target.terrain;
    m_hitTransform = target.transform;

    if (mouseDown && (viewportHovered || m_strokeActive)) {
        if (!m_strokeActive && m_hasHit && viewportHovered) {
            // The Grass brush edits a layer that has points or a mask, Trees — an existing layer
            // (erasing is possible without one as well): without a valid target the stroke does
            // not start.
            bool canStart = true;
            m_strokePoints = resolvePointBrush(target, m_pointBrush);
            if (!m_strokePoints && m_settings.tool == TerrainToolKind::Grass) {
                const int channel = resolveGrassChannel(target);
                canStart = channel >= 0;
                m_strokeGrassChannel = channel;
            } else if (!m_strokePoints && m_settings.tool == TerrainToolKind::Trees) {
                canStart = false;
            }
            if (canStart) { beginStroke(target, m_hitLocal); }
        }
        if (m_strokeActive && m_hasHit) {
            // A stroke is the way of the cursor, not the places the frames found it at: the brush
            // is applied along the way from the previous place, the time of the frame shared
            // between the applications — a fast hand and a slow frame leave the same even trace.
            const glm::vec2 to(m_hitLocal.x, m_hitLocal.z);
            const glm::vec2 from = m_strokeHasLast ? m_strokeLast : to;
            const float stepLength = std::max(m_settings.radius * DAB_STEP, 0.01f);
            const int dabs = std::clamp(static_cast<int>(std::ceil(glm::length(to - from) / stepLength)), 1, MAX_DABS_PER_TICK);
            const float dabTime = static_cast<float>(deltaTime) / static_cast<float>(dabs);
            for (int i = 1; i <= dabs; i++) {
                const glm::vec2 at = glm::mix(from, to, static_cast<float>(i) / static_cast<float>(dabs));
                dab(target, at.x, at.y, dabTime);
            }
            m_strokeLast = to;
            m_strokeHasLast = true;
        } else {
            m_strokeHasLast = false; // the cursor left the land: the stroke goes on from where it comes back
        }
    } else {
        finishStroke();
    }
}

void TerrainTool::appendHelperLines(
    std::vector<HelperLine> &lines, const glm::mat4 &viewProj, PandaUI::Rect viewportFrame
) const {
    // The cursor is outside the viewport (Input clamps to the edge) — the halo is not shown; during
    // an active stroke it is kept.
    if (!m_driving || !m_hasHit || (!m_viewportHovered && !m_strokeActive)) { return; }

    const PandaUI::Color addColor(0.62f, 0.88f, 0.42f, 1.f);      // adding material — green
    const PandaUI::Color subtractColor(0.92f, 0.52f, 0.42f, 1.f); // removing it — red
    bool subtracting = false;
    switch (m_settings.tool) {
        case TerrainToolKind::Sculpt:
            subtracting = m_settings.subtract && m_settings.sculptMode == TerrainBrushMode::Raise;
            break;
        case TerrainToolKind::Grass: subtracting = m_settings.grassErase; break;
        case TerrainToolKind::Trees: subtracting = m_settings.treeErase; break;
        case TerrainToolKind::Paint:
        case TerrainToolKind::None: break;
    }
    const PandaUI::Color color = subtracting ? subtractColor : addColor;

    const TerrainAsset *asset = m_hitTerrain.get();
    if (asset == nullptr) { return; }
    const TerrainData &data = asset->getData();

    // A ring point: a circle in local XZ, seated on the surface (the halo follows the relief).
    auto surfacePoint = [&](float angle, float radius, glm::vec3 &outWorld) {
        const float x = m_hitLocal.x + radius * cosf(angle);
        const float z = m_hitLocal.z + radius * sinf(angle);
        float height;
        glm::vec3 normal;
        if (!data.sampleSurface(x, z, height, normal)) { return false; }
        outWorld = glm::vec3(m_hitTransform * glm::vec4(x, height + HALO_LIFT, z, 1.f));
        return true;
    };
    auto addRing = [&](float radius) {
        glm::vec3 previous;
        bool hasPrevious = surfacePoint(0.f, radius, previous);
        for (int i = 1; i <= HALO_SEGMENTS; i++) {
            glm::vec3 point;
            const bool hasPoint = surfacePoint(TWO_PI * i / HALO_SEGMENTS, radius, point);
            if (hasPrevious && hasPoint) {
                HelperLine line;
                line.color = color;
                if (projectPoint(viewProj, viewportFrame, previous, line.a) &&
                    projectPoint(viewProj, viewportFrame, point, line.b)) {
                    lines.push_back(line);
                }
            }
            previous = point;
            hasPrevious = hasPoint;
        }
    };
    addRing(m_settings.radius);        // brush boundary
    addRing(m_settings.radius * 0.5f); // full-strength zone (falloff)
}

} // namespace Panda
