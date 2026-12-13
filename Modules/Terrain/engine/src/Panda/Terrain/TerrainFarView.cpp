#include "Panda/Terrain/TerrainFarView.hpp"

#include "FloraPlacementMath.hpp"
#include "GrassPatches.hpp"

#include "Panda/Application/Application.hpp"
#include "Panda/Assets/Base/AssetHandler.hpp"
#include "Panda/Base/ColorSpace.hpp"
#include "Panda/GameLogic/GameContext.hpp"

#include <Foundation/Assert.hpp>
#include <Foundation/Profile.hpp>
#include <algorithm>
#include <atomic>
#include <cmath>

namespace Panda {

namespace {

    using namespace FloraPlacementMath;

    // The share of its height a blade is seen at in a field of blades: a look from above goes
    // deep between them, a look along the ground stops at their upper parts. Measured on the
    // tufts of the engine (the color of one field with the blades drawn and as its far look, at
    // looks from 2° to 50° over the ground); the terrain shader moves from one to the other by
    // the same measure (terrain.frag, SIDE_VIEW).
    constexpr float HEIGHT_FROM_ABOVE = 0.38f;
    constexpr float HEIGHT_FROM_SIDE = 1.f;
    // The plants of a layer placed by points that stand as close as the brush lets them
    // (GrassLayer::spacing) are this share of "one plant per spacing²" — the density at which
    // random points with a least distance jam.
    constexpr float POINTS_FULL = 0.7f;
    // An edit of the brush that reaches more texels than this is baked as a whole, on a worker.
    constexpr uint32_t REGION_LIMIT = 128 * 128;
    constexpr auto REGION_PERIOD = std::chrono::milliseconds(250);
    constexpr uint32_t BAND_ROWS = 32; // rows baked at once: the sums of a band, not of the map, are kept

    // The grid of the maps: its step in vertices (a power of two) and its size.
    struct Grid {
        uint8_t shift = 0;
        uint32_t width = 0;
        uint32_t height = 0;

        bool operator==(const Grid &other) const {
            return shift == other.shift && width == other.width && height == other.height;
        }
    };

    Grid gridOf(const TerrainData &data) {
        Grid grid;
        grid.shift = data.layerShift > 0 ? static_cast<uint8_t>(data.layerShift - 1) : 0;
        while (TerrainData::mapCount(std::max(data.cellsX, data.cellsZ), grid.shift) > TerrainFarView::MAX_SIZE) {
            grid.shift++;
        }
        grid.width = TerrainData::mapCount(data.cellsX, grid.shift);
        grid.height = TerrainData::mapCount(data.cellsZ, grid.shift);
        return grid;
    }

    // What of a layer the far look depends on.
    bool sameFarLook(const GrassLayer &a, const GrassLayer &b) {
        return a.id == b.id && a.placement == b.placement && a.maskChannel == b.maskChannel &&
               (a.placement != GrassPlacement::Points || a.spacing == b.spacing) && a.soilLayer == b.soilLayer &&
               a.minHeight == b.minHeight && a.maxHeight == b.maxHeight && a.maxSlopeDeg == b.maxSlopeDeg &&
               a.noiseCoverage == b.noiseCoverage && a.grain == b.grain;
    }

    // Whether the maps baked for these layers are the maps of the enabled layers of the terrain.
    // The heights go by the indices of the lists.
    bool matches(
        const std::vector<GrassLayer> &baked, const std::vector<float> &bakedHeights, const FloraSettings &settings,
        const std::vector<float> &heights
    ) {
        size_t index = 0;
        for (size_t i = 0; i < settings.grass.size(); i++) {
            const GrassLayer &layer = settings.grass[i];
            if (!layer.enabled) { continue; }
            if (index >= baked.size() || !sameFarLook(baked[index], layer) || bakedHeights[index] != heights[i]) {
                return false;
            }
            index++;
        }
        return index == baked.size();
    }

    // The far look of a layer in the terms of the bake. The colors are of linear light.
    struct LayerLook {
        glm::vec3 above = glm::vec3(0.f); // the mean of the blades of the layer seen from above
        glm::vec3 side = glm::vec3(0.f);  // the same seen along the ground
        glm::vec3 extra = glm::vec3(0.f); // of its blades of the extra color, seen from above
        float extraShare = 0.f;
        float coverage = 0.f;
        float minNormalY = 0.f;
        float pointCover = 0.f; // Points: the cover one plant gives to the texel it stands on
        bool patches = false;   // the blades of the layer take the color patches of the field
    };

    LayerLook lookOf(const GrassLayer &layer, float texelMeters) {
        const GrassGrain &grain = layer.grain;
        const float brightness = std::max(grain.brightness, 0.f);
        const auto linear = [&](const Color &color) {
            const Color value = srgbToLinear(color);
            return glm::vec3(value.r, value.g, value.b) * brightness;
        };
        const glm::vec3 root = linear(grain.root);
        const glm::vec3 tip = linear(grain.tip);
        const glm::vec3 extra = linear(grain.extra);
        // A blade at a share of its height, as grass.frag draws it: the root→tip gradient; a
        // blade of the extra color keeps a little of it and darkens towards the stem; the light
        // of any blade falls towards its root.
        const auto rootShade = [](float h) { return 0.55f + 0.45f * h; };
        const auto baseAt = [&](float h) { return glm::mix(root, tip, h) * rootShade(h); };
        const auto extraAt = [&](float h) {
            return glm::mix(glm::mix(root, tip, h), extra * (0.45f + 0.55f * h), 0.85f) * rootShade(h);
        };
        LayerLook look;
        look.extraShare = glm::clamp(grain.extraShare, 0.f, 1.f);
        look.extra = extraAt(HEIGHT_FROM_ABOVE);
        look.above = glm::mix(baseAt(HEIGHT_FROM_ABOVE), look.extra, look.extraShare);
        look.side = glm::mix(baseAt(HEIGHT_FROM_SIDE), extraAt(HEIGHT_FROM_SIDE), look.extraShare);
        look.coverage = glm::clamp(grain.coverage, 0.f, 1.f);
        look.minNormalY = slopeMinNormalY(layer.maxSlopeDeg);
        const float spacing = std::max(layer.spacing, 0.05f);
        look.pointCover = look.coverage * spacing * spacing / (POINTS_FULL * texelMeters * texelMeters);
        look.patches = layer.kind == GrassKind::Tuft;
        return look;
    }

    uint8_t shareByte(float share) {
        return static_cast<uint8_t>(glm::clamp(share, 0.f, 1.f) * 255.f + 0.5f);
    }

    // The byte of a linear channel for an sRGB texture — the exact curve the hardware decodes
    // by (not the pow 2.2 of the authored colors): what the shader reads is what was summed.
    uint8_t colorByte(float linear) {
        linear = glm::clamp(linear, 0.f, 1.f);
        const float encoded = linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.f / 2.4f) - 0.055f;
        return static_cast<uint8_t>(encoded * 255.f + 0.5f);
    }

    // Bakes the texels [x0, x1] × [z0, z1] of the maps into pictures of that rectangle (rows of
    // x1 - x0 + 1 texels). layers — the enabled ones, heights — of their plants (m); points — of
    // the grass list.
    void bakeRect(
        const TerrainData &data, const std::vector<GrassLayer> &layers, const std::vector<float> &heights,
        const FloraPoints &points, const Grid &grid, uint32_t x0, uint32_t z0, uint32_t x1, uint32_t z1,
        std::vector<uint8_t> *maps
    ) {
        const float texelMeters = data.cellSize * static_cast<float>(1u << grid.shift);
        std::vector<LayerLook> looks(layers.size());
        bool anyPoints = false;
        for (size_t i = 0; i < layers.size(); i++) {
            looks[i] = lookOf(layers[i], texelMeters);
            anyPoints = anyPoints || layers[i].placement == GrassPlacement::Points;
        }
        // A taller grass stands over a shorter one: the layers take the ground from the tallest
        // down, each what the taller ones left.
        std::vector<size_t> order(layers.size());
        for (size_t i = 0; i < order.size(); i++) { order[i] = i; }
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return heights[a] > heights[b]; });

        const uint32_t columns = x1 - x0 + 1;
        std::vector<float> covers; // of a band: the share of the ground each layer takes at a texel, by itself
        for (uint32_t bandZ0 = z0; bandZ0 <= z1; bandZ0 += BAND_ROWS) {
            const uint32_t bandZ1 = std::min(bandZ0 + BAND_ROWS - 1, z1);
            covers.assign(static_cast<size_t>(columns) * (bandZ1 - bandZ0 + 1) * layers.size(), 0.f);
            const auto coverAt = [&](uint32_t x, uint32_t z) {
                return &covers[(static_cast<size_t>(z - bandZ0) * columns + (x - x0)) * layers.size()];
            };
            // The layers that fill an area: the weight of the scattering at the vertex of the texel.
            for (uint32_t z = bandZ0; z <= bandZ1; z++) {
                for (uint32_t x = x0; x <= x1; x++) {
                    const uint32_t vx = std::min(x << grid.shift, data.cellsX);
                    const uint32_t vz = std::min(z << grid.shift, data.cellsZ);
                    const float px = static_cast<float>(vx) * data.cellSize;
                    const float pz = static_cast<float>(vz) * data.cellSize;
                    const float height = data.heightAt(vx, vz);
                    float normalY = -1.f; // read for the first layer that grows here
                    float *cover = coverAt(x, z);
                    for (size_t i = 0; i < layers.size(); i++) {
                        const GrassLayer &layer = layers[i];
                        if (layer.placement == GrassPlacement::Points) { continue; }
                        const float weight = grassWeightAt(layer, data, vx, vz, px, pz, height);
                        if (weight <= 0.f) { continue; }
                        if (normalY < 0.f) { normalY = data.normalAt(vx, vz).y; }
                        if (normalY < looks[i].minNormalY) { continue; }
                        cover[i] = weight * looks[i].coverage;
                    }
                }
            }
            // The layers placed by points: a plant gives its cover to the texels around it.
            if (anyPoints) {
                points.forEachIn(
                    (static_cast<float>(x0) - 1.f) * texelMeters, (static_cast<float>(bandZ0) - 1.f) * texelMeters,
                    (static_cast<float>(x1) + 1.f) * texelMeters, (static_cast<float>(bandZ1) + 1.f) * texelMeters,
                    [&](const FloraPoint &point) {
                        size_t i = 0;
                        while (i < layers.size() &&
                               (layers[i].id != point.layer || layers[i].placement != GrassPlacement::Points)) {
                            i++;
                        }
                        if (i == layers.size()) { return; }
                        const float fx = point.x / texelMeters;
                        const float fz = point.z / texelMeters;
                        const int ix = static_cast<int>(std::floor(fx));
                        const int iz = static_cast<int>(std::floor(fz));
                        const float tx = fx - static_cast<float>(ix);
                        const float tz = fz - static_cast<float>(iz);
                        for (int corner = 0; corner < 4; corner++) {
                            const int cx = ix + (corner & 1);
                            const int cz = iz + (corner >> 1);
                            if (cx < static_cast<int>(x0) || cx > static_cast<int>(x1) ||
                                cz < static_cast<int>(bandZ0) || cz > static_cast<int>(bandZ1)) {
                                continue;
                            }
                            const float share = ((corner & 1) ? tx : 1.f - tx) * ((corner >> 1) ? tz : 1.f - tz);
                            coverAt(static_cast<uint32_t>(cx), static_cast<uint32_t>(cz))[i] += share * looks[i].pointCover;
                        }
                    }
                );
            }
            for (uint32_t z = bandZ0; z <= bandZ1; z++) {
                for (uint32_t x = x0; x <= x1; x++) {
                    const float *cover = coverAt(x, z);
                    glm::vec3 above(0.f);
                    glm::vec3 side(0.f);
                    glm::vec3 extra(0.f);
                    float extraCover = 0.f;
                    float open = 1.f; // the share of the ground no layer has taken yet
                    float tone = -1.f; // of the color patches of the field, read for the first layer that has them
                    for (const size_t i : order) {
                        const float taken = std::min(cover[i], 1.f) * open;
                        if (taken <= 0.f) { continue; }
                        open -= taken;
                        const LayerLook &look = looks[i];
                        float shade = taken;
                        if (look.patches) {
                            if (tone < 0.f) {
                                tone = GrassPatches::toneAt(
                                    static_cast<float>(x) * texelMeters, static_cast<float>(z) * texelMeters
                                );
                            }
                            shade *= tone;
                        }
                        above += look.above * shade;
                        side += look.side * shade;
                        extra += look.extra * (shade * look.extraShare);
                        extraCover += taken * look.extraShare;
                    }
                    const size_t texel = (static_cast<size_t>(z - z0) * columns + (x - x0)) * 4;
                    uint8_t *aboveTexel = &maps[TerrainFarView::Above][texel];
                    uint8_t *sideTexel = &maps[TerrainFarView::Side][texel];
                    uint8_t *extraTexel = &maps[TerrainFarView::Extra][texel];
                    for (int channel = 0; channel < 3; channel++) {
                        aboveTexel[channel] = colorByte(above[channel]);
                        sideTexel[channel] = colorByte(side[channel]);
                        extraTexel[channel] = colorByte(extra[channel]);
                    }
                    aboveTexel[3] = shareByte(1.f - open);
                    sideTexel[3] = 255;
                    extraTexel[3] = shareByte(extraCover);
                }
            }
        }
    }

    Miren::TextureCreate mapCreate(const std::vector<uint8_t> &pixels, uint32_t width, uint32_t height) {
        Miren::TextureCreate create;
        create.m_data = Foundation::Memory::copying(pixels.data(), pixels.size());
        create.m_width = static_cast<uint16_t>(width);
        create.m_height = static_cast<uint16_t>(height);
        create.m_format = Miren::TextureFormat::RGBA8_SRGB;
        // The mips are the color mass of the distance: the colors are multiplied by the shares,
        // so the average of the texels is the average of the ground.
        create.m_minFiltering = Miren::LINEAR_MIPMAP_LINEAR;
        create.m_magFiltering = Miren::LINEAR;
        create.m_wrap = Miren::CLAMP;
        uint8_t mips = 0;
        while ((std::max(width, height) >> (mips + 1)) > 0) { mips++; }
        create.m_numMips = mips;
        return create;
    }

} // namespace

// A whole bake: a worker bakes the maps from a copy of what the terrain held and sets done; the
// main thread takes them in ensure (pull). The job holds a shared_ptr — it outlives the owner.
struct TerrainFarView::Bake {
    std::shared_ptr<const TerrainData> data;
    std::vector<GrassLayer> layers; // the enabled ones, without asset references (a worker reads them)
    std::vector<float> heights;     // of their plants
    FloraPoints points;
    Grid grid;
    std::vector<uint8_t> maps[TerrainFarView::MapCount];
    std::atomic<bool> done{false};
};

TerrainFarView::TerrainFarView() = default;

TerrainFarView::~TerrainFarView() = default; // the cascading cleanup releases the textures

void TerrainFarView::invalidate() {
    m_dirtyAll = true;
}

void TerrainFarView::invalidateRegion(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ) {
    if (m_regionDirty) {
        m_regionMinX = std::min(m_regionMinX, minX);
        m_regionMinZ = std::min(m_regionMinZ, minZ);
        m_regionMaxX = std::max(m_regionMaxX, maxX);
        m_regionMaxZ = std::max(m_regionMaxZ, maxZ);
        return;
    }
    m_regionDirty = true;
    m_regionMinX = minX;
    m_regionMinZ = minZ;
    m_regionMaxX = maxX;
    m_regionMaxZ = maxZ;
}

void TerrainFarView::startBake(
    const FloraSettings &settings, const TerrainData &data, const FloraPoints &grassPoints,
    const std::vector<float> &heights
) {
    PANDA_PROFILE_SCOPE_N("TerrainFarView: startBake");
    auto bake = std::make_shared<Bake>();
    bake->data = std::make_shared<const TerrainData>(data);
    bake->grid = gridOf(data);
    bool anyPoints = false;
    for (size_t i = 0; i < settings.grass.size(); i++) {
        const GrassLayer &layer = settings.grass[i];
        if (!layer.enabled) { continue; }
        // An asset reference counts on the main thread only: the copy goes without them.
        GrassLayer copy = layer;
        copy.mesh.reset();
        copy.meshMaterial.reset();
        bake->layers.push_back(std::move(copy));
        bake->heights.push_back(heights[i]);
        anyPoints = anyPoints || layer.placement == GrassPlacement::Points;
    }
    if (anyPoints) { bake->points = grassPoints; }
    m_bake = bake;
    // The bake reads the terrain as it is now: everything edited so far is in it.
    m_dirtyAll = false;
    m_regionDirty = false;

    const auto run = [](Bake &job) {
        const size_t byteCount = static_cast<size_t>(job.grid.width) * job.grid.height * 4;
        for (std::vector<uint8_t> &map : job.maps) { map.assign(byteCount, 0); }
        bakeRect(
            *job.data, job.layers, job.heights, job.points, job.grid, 0, 0, job.grid.width - 1, job.grid.height - 1,
            job.maps
        );
        job.data.reset();
        job.points.clear();
        job.done.store(true);
    };
    Application *application = Application::get();
    if (application == nullptr) { // headless: there is no pool
        run(*bake);
        return;
    }
    application->getScheduler().submit<int>(
        PandaAsync::JobDesc{"flora-far-view"},
        [bake, run](PandaAsync::Context &) -> int {
            run(*bake);
            return 0;
        },
        [](int &&) {}
    );
}

// The pictures of the rectangle go to the textures; nothing of them is kept here — the next edit
// bakes its own rectangle.
void TerrainFarView::upload(const std::vector<uint8_t> *maps, uint32_t x0, uint32_t z0, uint32_t x1, uint32_t z1) {
    const bool sized = m_textures[Above].get() != nullptr && m_textureWidth == m_width && m_textureHeight == m_height;
    const bool whole = x0 == 0 && z0 == 0 && x1 == m_width - 1 && z1 == m_height - 1;
    PND_ASSERT(sized || whole, "TerrainFarView: a part of maps that do not exist");
    for (int map = 0; map < MapCount; map++) {
        AssetRef<TextureAsset> &texture = m_textures[map];
        const std::vector<uint8_t> &pixels = maps[map];
        if (!sized) {
            const Miren::TextureCreate create = mapCreate(pixels, m_width, m_height);
            if (TextureAsset *existing = texture.get()) {
                existing->create(create); // another size: a new GPU texture under the same asset
            } else {
                texture = GameContext::getAssetHandler()->createRuntimeAsset<TextureAsset>(create);
            }
            continue;
        }
        if (whole) {
            texture->update(Foundation::Memory::copying(pixels.data(), pixels.size()));
        } else {
            texture->updateRegion(
                static_cast<uint16_t>(x0), static_cast<uint16_t>(z0), static_cast<uint16_t>(x1 - x0 + 1),
                static_cast<uint16_t>(z1 - z0 + 1), Foundation::Memory::copying(pixels.data(), pixels.size())
            );
        }
        texture->generateMips();
    }
    m_textureWidth = m_width;
    m_textureHeight = m_height;
}

TerrainFarView::Maps TerrainFarView::ensure(
    const FloraSettings &settings, const TerrainData &data, const FloraPoints &grassPoints,
    const std::vector<float> &heights
) {
    Maps maps;
    if (!data.isValid() || heights.size() != settings.grass.size()) { return maps; }
    bool anyLayer = false;
    for (const GrassLayer &layer : settings.grass) { anyLayer = anyLayer || layer.enabled; }
    if (!anyLayer) {
        // Nothing grows: no maps. The first layer enabled bakes them anew.
        m_bake.reset();
        m_baked = false;
        m_dirtyAll = false;
        m_regionDirty = false;
        return maps;
    }
    const Grid grid = gridOf(data);
    // A finished whole bake is taken even when the terrain has changed since its start: it is
    // closer to the terrain than the maps on the screen, and the next one starts right below — a
    // value being dragged shows on the distance at the pace of the bakes.
    if (m_bake && m_bake->done.load()) {
        const std::shared_ptr<Bake> bake = std::move(m_bake);
        m_bake.reset();
        if (bake->grid == grid) {
            m_layers = std::move(bake->layers);
            m_heights = std::move(bake->heights);
            m_width = grid.width;
            m_height = grid.height;
            m_shift = grid.shift;
            m_baked = true;
            upload(bake->maps, 0, 0, m_width - 1, m_height - 1);
        }
    }
    const bool sized = m_baked && m_width == grid.width && m_height == grid.height && m_shift == grid.shift;
    const bool actual = sized && !m_dirtyAll && matches(m_layers, m_heights, settings, heights);
    if (!actual) {
        if (!m_bake) { startBake(settings, data, grassPoints, heights); }
    } else if (m_regionDirty && !m_bake) {
        const auto now = std::chrono::steady_clock::now();
        if (now - m_regionTime >= REGION_PERIOD) {
            m_regionTime = now;
            m_regionDirty = false;
            // The texels the edit reaches: a texel reads the soil between the nodes around its
            // vertex and the mask of the node the vertex belongs to.
            const uint32_t margin = (1u << data.layerShift) + (1u << data.floraShift);
            const uint32_t x0 = (m_regionMinX > margin ? m_regionMinX - margin : 0u) >> grid.shift;
            const uint32_t z0 = (m_regionMinZ > margin ? m_regionMinZ - margin : 0u) >> grid.shift;
            const uint32_t x1 = std::min(((m_regionMaxX + margin) >> grid.shift) + 1u, grid.width - 1u);
            const uint32_t z1 = std::min(((m_regionMaxZ + margin) >> grid.shift) + 1u, grid.height - 1u);
            if (x0 <= x1 && z0 <= z1) {
                if ((x1 - x0 + 1u) * (z1 - z0 + 1u) > REGION_LIMIT) {
                    startBake(settings, data, grassPoints, heights);
                } else {
                    PANDA_PROFILE_SCOPE_N("TerrainFarView: bake of an edit");
                    std::vector<uint8_t> part[MapCount];
                    for (std::vector<uint8_t> &map : part) {
                        map.resize(static_cast<size_t>(x1 - x0 + 1u) * (z1 - z0 + 1u) * 4);
                    }
                    bakeRect(data, m_layers, m_heights, grassPoints, grid, x0, z0, x1, z1, part);
                    upload(part, x0, z0, x1, z1);
                }
            }
        }
    }
    if (!sized) { return maps; } // the first bake (or the bake of another size) is in flight
    maps.above = m_textures[Above];
    maps.side = m_textures[Side];
    maps.extra = m_textures[Extra];
    const float ratio = static_cast<float>(1u << data.layerShift) / static_cast<float>(1u << m_shift);
    maps.uv = glm::vec4(
        static_cast<float>(data.layerCountX()) * ratio / static_cast<float>(m_width),
        static_cast<float>(data.layerCountZ()) * ratio / static_cast<float>(m_height),
        (0.5f - 0.5f * ratio) / static_cast<float>(m_width), (0.5f - 0.5f * ratio) / static_cast<float>(m_height)
    );
    return maps;
}

} // namespace Panda
