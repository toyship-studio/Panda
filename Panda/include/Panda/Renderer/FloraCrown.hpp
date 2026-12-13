#pragma once

#include "Panda/Renderer/InstancedModel.hpp"

#include <glm/glm.hpp>

namespace Panda {

// The crown of a plant as a volume of leaves: the box of its foliage — the parts of a model that
// are drawn with the crown shader — taken as a ball round about the vertical. One shape for
// everything that reads a tree as a volume: the billboard of the tree (FloraImposter), the
// Occlusion Volume (the crowns of the terrain flora), the leaves the tree drops (FloraLeafFall)
// and, part by part, the crown shader itself, which takes the box of the mesh it draws
// (meshBoxCenter / meshBoxHalf of PANDA_DRAW). The shader side is panda/foliage.hlsli.
struct FloraCrown final {
    // How much of the sun a meter of a crown takes when its material does not say (a model
    // whose foliage is drawn with another shader): the default of the crown template.
    static constexpr float DEFAULT_DENSITY = 0.5f;

    glm::vec3 center{0.f};  // the middle of the box, in the space of the model
    float radius = 0.f;     // the horizontal radius, m
    float halfHeight = 0.f; // the vertical one, m
    float density = 0.f;    // crownDensity of the crown material, 1/m
    // The crown material of the foliage: what its leaves are, and the year they live by. Empty
    // — no part of the model is drawn with the crown shader.
    AssetRef<MaterialAsset> material;

    // The crown of the model. A model none of whose parts is drawn with the crown shader has
    // the upper two thirds of its box for a crown; an empty one, or one without a box — none
    // (zero radii).
    static FloraCrown of(const InstancedModel &model);
};

} // namespace Panda
