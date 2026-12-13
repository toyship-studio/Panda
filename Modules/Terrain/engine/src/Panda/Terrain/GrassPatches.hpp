#pragma once

namespace Panda::GrassPatches {

// The large color patches of a field (moisture, soil): the grass is a little lighter in one
// place and darker in another. The noise is the G channel of the terrain noise texture
// (Terrain::Resources::noiseTexture): the blades read it there (grass.frag), the bake of the
// far grass (TerrainFarView) — here. At a point of terrain local space both get one tone, so
// the patches of a field do not move where its blades end.

constexpr float PERIOD = 90.f; // meters per period of the noise (PATCH_SCALE of grass.vert)

// The noise at a UV of the texture (it tiles), 0..1.
float noise(float u, float v);

// What the color of the grass is multiplied by at a point (meters of terrain local space), as
// in grass.frag.
inline float toneAt(float x, float z) {
    return 0.84f + 0.32f * noise(x / PERIOD, z / PERIOD);
}

} // namespace Panda::GrassPatches
