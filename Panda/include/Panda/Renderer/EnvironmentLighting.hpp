#pragma once

#include "Panda/Assets/Base/AssetRef.hpp"
#include "Panda/Assets/TextureAsset.hpp"
#include "Panda/Renderer/FullscreenQuad.hpp"

#include <Miren/Miren.hpp>
#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <memory>

namespace Panda {

// The light of the environment map (context/lighting.md, "The light of the sky"). A lit shader
// cannot integrate the map per pixel, so the integrals are baked into a small atlas of
// equirectangular tiles, the system texture environmentLighting:
//   - LEVELS tiles of radiance prefiltered with the GGX lobe of roughness 1/LEVELS … 1 — what a
//     surface of that roughness reflects (the specular part of image based lighting; roughness
//     below the first level blends toward the map itself);
//   - one tile of irradiance over π — what a matte surface receives (the diffuse part).
// Every tile has a gutter rendered from the directions past its edges, so bilinear filtering is
// seamless at the ±π seam and at the poles. The bake is one fullscreen pass on the GPU (the
// source is sampled with filtered importance sampling: the mip follows the solid angle of a
// sample, so a sun in the map smears instead of sparkling); it runs when the map holds something
// else: the map of the sky (SkyMap) is drawn again as its material or its sun change, and says
// so with a version.
class EnvironmentLighting final {
public:
    static constexpr uint32_t LEVELS = 5;
    static constexpr uint32_t TILES = LEVELS + 1; // the levels, then the irradiance
    // uv rect of a tile inside the atlas (without the gutter): xy — offset, zw — size.
    using Tiles = std::array<glm::vec4, TILES>;

    EnvironmentLighting();
    ~EnvironmentLighting();
    EnvironmentLighting(const EnvironmentLighting &) = delete;
    EnvironmentLighting &operator=(const EnvironmentLighting &) = delete;

    // Once per frame, before the scene is submitted: bakes the light of `map` when it is another
    // map or holds something else now — `version` counts what it held. An empty map changes
    // nothing: atlas() stays what it was, the caller does not bind it.
    void update(const AssetRef<TextureAsset> &map, uint32_t version);
    // The world has no sky, or the project has no environment feature: the atlas is let go.
    void release();
    // Empty until the first bake.
    const AssetRef<TextureAsset> &atlas() const;
    static const Tiles &tiles();

private:
    struct Bake; // the atlas and what draws it
    std::unique_ptr<Bake> m_bake;
};

} // namespace Panda
