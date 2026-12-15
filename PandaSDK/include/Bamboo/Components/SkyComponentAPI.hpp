#pragma once

#include "Bamboo/Base.hpp"

namespace Bamboo {

// The sky of a world (context/lighting.md, "The sky"): what is drawn behind everything — its
// material, whose fields a script changes with MaterialAPI (the sky and the light of it follow) —
// the ambient light and the fog under it. The calls change the sky of the entity; the world shows
// its main sky, so a spare one (a sky of the night) shows its changes when setMain makes it the
// main one.
namespace SkyComponentAPI {
    void setAmbientColor(EntityHandle entity, Color color);
    void setAmbientIntensity(EntityHandle entity, float intensity);
    // This sky becomes the sky of the world; the others are spares.
    void setMain(EntityHandle entity);
}; // namespace SkyComponentAPI

} // namespace Bamboo
