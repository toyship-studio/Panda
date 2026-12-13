#pragma once

#include "Panda/Assets/Base/AssetRef.hpp"
#include "Panda/Assets/TextureAsset.hpp"
#include "Panda/Terrain/FloraPoints.hpp"
#include "Panda/Terrain/FloraSettings.hpp"
#include "Panda/Terrain/TerrainData.hpp"

#include <chrono>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace Panda {

// The far look of the grass of a terrain: where the plants are no longer drawn, the ground
// itself takes the colors of the layers that grow there (GrassGrain of each layer) — the colors
// a field of blades of the layer has, by the formula of the blade shader (grass.frag). A look
// from above goes deep between the blades, to their dark stems; a look along the ground meets
// their tops: the field has two colors, and the terrain shader (terrain.frag) picks between them
// by the angle of the look. Three maps over the terrain:
//   above — A: the share of the ground the grass of all the layers takes at the texel (the
//           placement weight of a layer × the coverage of its grain, summed); RGB: the mean
//           color of that grass seen from above, multiplied by A;
//   side  — RGB: the same grass seen along the ground, multiplied by the same A;
//   extra — A: the share of the ground taken by the blades of the extra colors; RGB: their
//           mean color seen from above, multiplied by A.
// The colors are multiplied by the shares so that the maps can be filtered: between the texels
// and far away (mips) they average by themselves into the color mass of the distance. The
// shader makes grains of `above` and `extra` where a grain is larger than a pixel — only a
// look from above shows them. The large color patches of the field (GrassPatches) are in the
// colors of the layers whose blades have them.
// Where several layers grow, a taller grass stands over a shorter one: a layer takes of the
// ground what the taller ones left.
// The weights are the ones the scattering reads (FloraPlacementMath), at the points of a grid
// twice as fine as the layer grid — the far look ends where the plants do, by an edge about as
// narrow as theirs. A change of the layers bakes the whole map on a worker from a copy of the
// data; an edit of the brush bakes the texels it touched, a few times a second.
class TerrainFarView {
public:
    enum Map { Above = 0, Side = 1, Extra = 2, MapCount = 3 };

    struct Maps {
        AssetRef<TextureAsset> above; // empty — not baked yet, or nothing grows: no grass in the distance
        AssetRef<TextureAsset> side;
        AssetRef<TextureAsset> extra;
        // UV of the splatmap → UV of the maps: xy — scale, zw — offset.
        glm::vec4 uv = glm::vec4(1.f, 1.f, 0.f, 0.f);
    };

    TerrainFarView();
    ~TerrainFarView();
    TerrainFarView(const TerrainFarView &) = delete;
    TerrainFarView &operator=(const TerrainFarView &) = delete;

    // The maps for what the terrain holds now; while a bake is in flight — the previous ones.
    // heights — of the plants of each grass layer of the settings, m.
    Maps ensure(
        const FloraSettings &settings, const TerrainData &data, const FloraPoints &grassPoints,
        const std::vector<float> &heights
    );

    // The data was replaced as a whole (resize, heightmap import, an edit of many points).
    void invalidate();
    // An edit of the brush: the range of terrain grid VERTICES it touched (inclusive).
    void invalidateRegion(uint32_t minX, uint32_t minZ, uint32_t maxX, uint32_t maxZ);

    // A grain of the far look seen from above, m (terrain.frag reads it as farFade.z).
    static constexpr float GRAIN_METERS = 0.1f;
    // The cap of a map along an axis, texels: a larger terrain gets a coarser far grid.
    static constexpr uint32_t MAX_SIZE = 1025;

private:
    struct Bake; // a whole bake in flight: the copy of the input and the result (the job holds a shared_ptr)

    void startBake(
        const FloraSettings &settings, const TerrainData &data, const FloraPoints &grassPoints,
        const std::vector<float> &heights
    );
    // Pictures of the texels [x0, x1] × [z0, z1] of the maps (MapCount of them) → the textures.
    void upload(const std::vector<uint8_t> *maps, uint32_t x0, uint32_t z0, uint32_t x1, uint32_t z1);

    AssetRef<TextureAsset> m_textures[MapCount];
    uint32_t m_width = 0;  // of the maps, texels
    uint32_t m_height = 0;
    uint32_t m_textureWidth = 0; // of the textures as created
    uint32_t m_textureHeight = 0;
    uint8_t m_shift = 0;              // of the far grid against the vertex grid
    std::vector<GrassLayer> m_layers; // what the maps were baked for (without asset references)
    std::vector<float> m_heights;     // of their plants
    bool m_baked = false;
    bool m_dirtyAll = false;      // invalidate() since the last whole bake was started
    std::shared_ptr<Bake> m_bake; // nullptr — none in flight
    // The vertices edited since the maps were last brought up to date.
    bool m_regionDirty = false;
    uint32_t m_regionMinX = 0, m_regionMinZ = 0, m_regionMaxX = 0, m_regionMaxZ = 0;
    std::chrono::steady_clock::time_point m_regionTime; // of the last bake of an edit
};

} // namespace Panda
