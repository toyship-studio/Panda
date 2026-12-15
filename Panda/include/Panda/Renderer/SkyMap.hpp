#pragma once

#include "Panda/Assets/Base/AssetRef.hpp"
#include "Panda/Assets/TextureAsset.hpp"
#include "Panda/Renderer/WorldLighting.hpp"

#include <cstdint>
#include <memory>

namespace Panda {

class MaterialAsset;

// The environment map of a world, drawn by its sky (context/lighting.md, "The sky"): the sky
// material gives the light of every direction into an equirectangular map in the layout of every
// environment map — the top row is the zenith, u = atan2(z, x) / 2π + 0.5 — with its mips.
// Surfaces reflect it, its light is baked for the lit shaders (EnvironmentLighting), and a sky
// too costly for every pixel of a view may show it as its background (panda/sky.hlsli). It is
// drawn again when the sky has changed — another material, a value of it, its shader or a
// texture read again (MaterialAsset::drawStamp) — and when its sun has moved or changed its
// light: a sky that stands still costs nothing.
class SkyMap final {
public:
    SkyMap();
    ~SkyMap();
    SkyMap(const SkyMap &) = delete;
    SkyMap &operator=(const SkyMap &) = delete;

    // Once per frame, before the light of the map is asked for: the map of `material` under
    // `sun`. The pass is made here, in the Miren frame being built.
    void update(MaterialAsset &material, const SkySunData &sun);
    // The world has no sky, or the project has no environment feature: the map is let go.
    void release();
    // Empty until the first update.
    const AssetRef<TextureAsset> &map() const;
    // 0 until the map is drawn and its mips are made, then grows when its light is to be baked
    // again: a frame after a redraw (the mips of a map are made after the frame that draws it,
    // and the bake reads them) that changed the sky, the light of its sun, or its sun by half a
    // degree — by every redraw while the sun is low and the sky changes fast.
    uint32_t lightVersion() const;

private:
    struct Target;
    std::unique_ptr<Target> m_target;
};

} // namespace Panda
