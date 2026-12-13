#pragma once

#include "Panda/Terrain/FloraSettings.hpp"
#include "Panda/Terrain/TerrainData.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <iterator>
#include <vector>

// Ingredients of the vegetation placement weight — the SINGLE source of the formulas: they are
// called by the grass scattering (TerrainFlora), the bake of the far view (TerrainFarView), the
// bake of the splatmap (TerrainAsset) and the one-shot tree scattering (TerrainTreeScatter). If
// they drift apart, the near/far transition comes apart.
namespace Panda::FloraPlacementMath {

// Deterministic hash → [0, 1): the scattering is reconstructed from the cell indices and the seed.
inline float hash01(uint32_t x, uint32_t z, uint32_t seed) {
    uint32_t h = x * 374761393u + z * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFFFu) / 16777216.f;
}

// Smooth value noise for the placement patches.
inline float valueNoise01(float x, float z, uint32_t seed, float period) {
    const float fx = x / period;
    const float fz = z / period;
    const float flx = std::floor(fx);
    const float flz = std::floor(fz);
    const uint32_t ix = static_cast<uint32_t>(static_cast<int32_t>(flx));
    const uint32_t iz = static_cast<uint32_t>(static_cast<int32_t>(flz));
    float tx = fx - flx;
    float tz = fz - flz;
    tx = tx * tx * (3.f - 2.f * tx);
    tz = tz * tz * (3.f - 2.f * tz);
    const float v00 = hash01(ix, iz, seed);
    const float v10 = hash01(ix + 1u, iz, seed);
    const float v01 = hash01(ix, iz + 1u, seed);
    const float v11 = hash01(ix + 1u, iz + 1u, seed);
    return glm::mix(glm::mix(v00, v10, tx), glm::mix(v01, v11, tx), tz);
}

// The share of the soil soilLayer (1..4; 0 — any ground) at a point of the terrain (meters of
// its local space): between the nodes of the layer grid as the splatmap texture gives it to the
// terrain shader. The plants read it at their own point: the grass ends where the texture of
// its soil does.
inline float soilShareAt(uint32_t soilLayer, const TerrainData &data, float px, float pz) {
    if (soilLayer < 1 || soilLayer > TerrainData::LAYER_COUNT) { return 1.f; }
    const float nodeMeters = data.cellSize * static_cast<float>(1u << data.layerShift);
    const int width = static_cast<int>(data.layerCountX());
    const int height = static_cast<int>(data.layerCountZ());
    const float fx = px / nodeMeters;
    const float fz = pz / nodeMeters;
    const int x = std::clamp(static_cast<int>(std::floor(fx)), 0, width - 1);
    const int z = std::clamp(static_cast<int>(std::floor(fz)), 0, height - 1);
    const int nextX = std::min(x + 1, width - 1);
    const int nextZ = std::min(z + 1, height - 1);
    const float tx = std::clamp(fx - static_cast<float>(x), 0.f, 1.f);
    const float tz = std::clamp(fz - static_cast<float>(z), 0.f, 1.f);
    const auto share = [&](int nodeX, int nodeZ) {
        return static_cast<float>(
            data.layers[(static_cast<size_t>(nodeZ) * width + nodeX) * TerrainData::LAYER_COUNT + (soilLayer - 1)]
        );
    };
    return glm::mix(glm::mix(share(x, z), share(nextX, z), tx), glm::mix(share(x, nextZ), share(nextX, nextZ), tx), tz) *
           (1.f / 255.f);
}

// The edge of a soil for what grows on it. The shares are soft (a step of the layer grid wide),
// the ground is not: the terrain shader shows a layer where it has the largest share
// (terrain.frag), and the plants stop at the same line — the share around its middle, four
// times steeper.
inline float soilEdge(float share) {
    return glm::clamp((share - 0.5f) * 4.f + 0.5f, 0.f, 1.f);
}

// Noise Coverage is the share of the ground the patches take: the threshold of the patch noise
// that gives it. The noise is a sum of smooth value noises — bell-shaped around its middle, so
// the threshold is not the share itself (the noise is below 0.15 on a hundredth of the ground).
// Measured on the noise of noisePatchWeightAt with its soft edge; the upper half mirrors the
// lower one (the noise is symmetric about 0.5).
inline float noisePatchThreshold(float noiseCoverage) {
    static constexpr float SHARES[] = {0.f, 0.01f, 0.02f, 0.05f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f};
    static constexpr float THRESHOLDS[] = {-0.06f, 0.145f, 0.178f, 0.233f, 0.286f, 0.356f, 0.41f, 0.457f, 0.5f};
    const float share = glm::clamp(noiseCoverage, 0.f, 1.f);
    const float lower = std::min(share, 1.f - share);
    size_t next = 1;
    while (next + 1 < std::size(SHARES) && SHARES[next] < lower) { next++; }
    const float t = (lower - SHARES[next - 1]) / (SHARES[next] - SHARES[next - 1]);
    const float threshold = glm::mix(THRESHOLDS[next - 1], THRESHOLDS[next], t);
    return share <= 0.5f ? threshold : 1.f - threshold;
}

// Noise Coverage patches: smooth noise against the threshold of the coverage (a soft edge). Two
// octaves, the period of the base one is 27 m — a non-round number against resonance with the
// 16 m blocks and the 32 m chunks.
inline float noisePatchWeightAt(float noiseCoverage, float px, float pz, uint32_t seed) {
    if (noiseCoverage >= 0.999f) { return 1.f; }
    if (noiseCoverage <= 0.f) { return 0.f; }
    const float noise =
        0.65f * valueNoise01(px, pz, 131u + seed, 27.f) + 0.35f * valueNoise01(px, pz, 137u + seed, 9.f);
    return glm::clamp((noisePatchThreshold(noiseCoverage) + 0.06f - noise) / 0.12f, 0.f, 1.f);
}

// Slope threshold: if the normal is flatter, the plant is not placed.
inline float slopeMinNormalY(float maxSlopeDeg) {
    return std::cos(glm::radians(glm::clamp(maxSlopeDeg, 0.f, 90.f)));
}

// A grass layer has a scattering pattern of its own, and keeps it when the list is reordered.
inline uint32_t grassSeed(const GrassLayer &layer) {
    return layer.id * 7919u;
}

// Weight of the placement rules of a layer at a point — without the relief height (it is known
// only after the surface is sampled at the plant point). vx, vz — the nearest vertex.
inline float grassRuleWeight(const GrassLayer &layer, const TerrainData &data, uint32_t vx, uint32_t vz, float px, float pz) {
    if (layer.placement == GrassPlacement::Painted) {
        // The brush is the artist's direct intent: the weight comes only from the mask channel
        // (soil/height/noise patches do not interfere).
        return static_cast<float>(data.floraMaskAt(vx, vz, layer.maskChannel)) / 255.f;
    }
    // Off its soil the layer does not grow: most of the points asked are such, and the noise is
    // not read for them.
    const float soil = soilEdge(soilShareAt(layer.soilLayer, data, px, pz));
    if (soil <= 0.f) { return 0.f; }
    return soil * noisePatchWeightAt(layer.noiseCoverage, px, pz, grassSeed(layer));
}

inline bool grassHeightAllowed(const GrassLayer &layer, float height) {
    return layer.placement == GrassPlacement::Painted || (height >= layer.minHeight && height <= layer.maxHeight);
}

// FULL placement weight of a layer that fills an area (except the slope): the scattering of the
// plants and the bake of the far view read it — the distance matches the scattering.
inline float grassWeightAt(
    const GrassLayer &layer, const TerrainData &data, uint32_t vx, uint32_t vz, float px, float pz, float height
) {
    float weight = grassRuleWeight(layer, data, vx, vz, px, pz);
    if (!grassHeightAllowed(layer, height)) { weight = 0.f; }
    if (layer.placement == GrassPlacement::Combined) {
        // The brush edits the procedural base with priority: an offset from the neutral 128
        // (above — add, below — erase). The height filter enters the base as a zero (not as a
        // rejection): a full stroke plants outside the range as well.
        const float shift = (static_cast<float>(data.floraMaskAt(vx, vz, layer.maskChannel)) - 128.f) / 127.f;
        weight = glm::clamp(weight + shift, 0.f, 1.f);
    }
    return weight;
}

} // namespace Panda::FloraPlacementMath
