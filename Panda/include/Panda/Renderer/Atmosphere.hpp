#pragma once

#include "Panda/Assets/Base/AssetRef.hpp"
#include "Panda/Assets/TextureAsset.hpp"
#include "Panda/Renderer/AtmosphereSettings.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>

namespace Panda {

// The air of the Earth as the sky of a world (context/lighting.md, "The sky of the air"). A sky
// that shows no map is the light of the sun of the world scattered by its air: the sun gets its
// color from the way down through the air, the sky gets its light from what the air scattered on
// that way, and both follow the sun — a noon, a sunset and a night come from one model with
// nothing to set between them.
//
// This is the part of the model the scene asks every frame, on the CPU: what is left of the sun.
// The sky itself is drawn on the GPU (AtmosphereSky, panda/atmosphere.hlsli — the same air with
// the same numbers).
struct Atmosphere final {
    // What the air makes of the light of the sun that stands along `toSun` (unit, world): the
    // factor of each channel. The light of a sun component is the sun at the zenith of a clear
    // day, so the factor is about 1 there (a little warm: the air has taken some blue), falls
    // and reddens towards the horizon and is zero under it — the disc goes behind the land over
    // its own height.
    static glm::vec3 sunThroughAir(const AtmosphereSettings &settings, const glm::vec3 &toSun);
    // What a sun component of 1 is above the air: its light at the zenith of a clear day is 1.
    static float sunAboveAir();
    // What the land under the horizon sends back, lit by a sun of `light` (the light of the sun
    // component) and by the sky over it: the lower half of the sky map before the air hazes it.
    static glm::vec3 groundLight(const AtmosphereSettings &settings, const glm::vec3 &toSun, const glm::vec3 &light);
    // The eye of the sky map stands this high over the ground, km: a hill, from which the land
    // under the horizon fades into its haze.
    static constexpr float EYE_HEIGHT = 0.2f;
    // The middle of the disc the sky draws for a sun, in the lights of that sun on the ground.
    // Not the radiance of the real one — that is tens of thousands of its light, and no frame
    // holds it — but enough to burn through any exposure and to feed the bloom.
    static constexpr float DISC_BRIGHTNESS = 60.f;
};

// The sky of the air on the GPU: an equirectangular map in the layout of every environment map
// — it takes the place of the map of a world that has none, so the default sky shows it,
// surfaces reflect it and its light is baked for the lit shaders like the light of any map
// (EnvironmentLighting). Three passes, each run only when what it depends on changed: the table
// of transmittance (the haze), the table of the light scattered more than once (the haze, the
// ground), the map (the tables, the sun). A sun that stands still costs nothing; a sun that
// moves redraws the map every twentieth of a degree.
class AtmosphereSky final {
public:
    AtmosphereSky();
    ~AtmosphereSky();
    AtmosphereSky(const AtmosphereSky &) = delete;
    AtmosphereSky &operator=(const AtmosphereSky &) = delete;

    // Once per frame, before the light of the map is asked for: the sky of this air under a sun
    // along `toSun` (unit, world) of `light` (the light of the sun component, color × intensity;
    // zero — the world has no sun, the sky is dark). The passes are made here, in the Miren frame
    // being built.
    void update(const AtmosphereSettings &settings, const glm::vec3 &toSun, const glm::vec3 &light);
    // The world shows a map of its own, or has no sky: the textures are let go.
    void release();
    // Empty until the first update.
    const AssetRef<TextureAsset> &map() const;
    // Grows when the map has changed enough for its light to be baked again: with every redraw
    // while the sun is low and the sky changes fast, every half a degree of a high sun.
    uint32_t lightVersion() const;

private:
    struct Sky;
    std::unique_ptr<Sky> m_sky;
};

} // namespace Panda
