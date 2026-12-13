#pragma once

#include "Panda/Base/Base.hpp"

#include <Rain/Rain.hpp>

namespace Panda {

// The air of a sky that shows no map (SkyComponent::atmosphere): the sky of such a world is the
// light of its sun scattered by this air (Panda/Renderer/Atmosphere; context/lighting.md, "The
// sky of the air"). The air is the air of the Earth; these are the things about it a world
// decides.
struct AtmosphereSettings final : public Rain::Codable {
    // The dust and the moisture the air carries: 0 — none, 1 — the clean air of a clear day,
    // 4 — a summer day with a glow around the sun, 10 and more — a hazy day whose horizon is
    // white and whose low sun is dim.
    float haze = 1.f;
    // What the land under the horizon gives back of the light that falls on it: the lower half
    // of the sky, and the light that comes from below.
    Color ground = Color(0.2f, 0.19f, 0.16f, 1.f);
    // The disc of the sun across, degrees (0.53 — the sun of the Earth); 0 — the sky draws none.
    float sunSize = 0.53f;

    RAIN_FIELDS_BEGIN(AtmosphereSettings)
    RAIN_FIELD(haze)
    RAIN_FIELD(ground)
    RAIN_FIELD(sunSize)
    RAIN_FIELDS_END
};

} // namespace Panda
