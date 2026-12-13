#include "Panda/Renderer/FloraCrown.hpp"

#include "Panda/Assets/StaticResources.hpp"

#include <algorithm>
#include <cmath>

namespace Panda {

FloraCrown FloraCrown::of(const InstancedModel &model) {
    FloraCrown crown;
    glm::vec3 boxMin(0.f);
    glm::vec3 boxMax(0.f);
    bool found = false;
    const Miren::ProgramHandle crownProgram = StaticResources::vegCrownShader->getMirenHandle();
    for (const InstancedModel::Part &part : model.parts()) {
        InstancedModel::Draw draw;
        if (!InstancedModel::resolve(part, draw) || !draw.bounded) { continue; }
        MaterialAsset *material = draw.material.get();
        // The template is told by its program: a material the import made has an id of its own.
        if (material == nullptr || material->getShaderAsset()->getMirenHandle().id != crownProgram.id) { continue; }
        // The box of the placed mesh: its center and its extents through abs(M).
        const glm::mat4 &place = model.places()[part.place];
        const glm::vec3 middle = glm::vec3(place * glm::vec4((draw.boundsMin + draw.boundsMax) * 0.5f, 1.f));
        const glm::vec3 half = (draw.boundsMax - draw.boundsMin) * 0.5f;
        const glm::mat3 axes(place);
        const glm::vec3 extents = glm::abs(axes[0]) * half.x + glm::abs(axes[1]) * half.y + glm::abs(axes[2]) * half.z;
        boxMin = found ? glm::min(boxMin, middle - extents) : middle - extents;
        boxMax = found ? glm::max(boxMax, middle + extents) : middle + extents;
        if (!found) {
            crown.density = std::max(material->getFloatFieldValue("crownDensity", DEFAULT_DENSITY), 0.f);
            crown.material = draw.material;
        }
        found = true;
    }
    if (!found) {
        if (!model.bounds(boxMin, boxMax)) { return crown; }
        // No part says it is foliage: the crown is the upper two thirds of the model.
        boxMin.y = boxMax.y - (boxMax.y - boxMin.y) * 0.65f;
        crown.density = DEFAULT_DENSITY;
    }
    crown.center = (boxMin + boxMax) * 0.5f;
    crown.radius = std::max((boxMax.x - boxMin.x) * 0.5f, (boxMax.z - boxMin.z) * 0.5f);
    crown.halfHeight = (boxMax.y - boxMin.y) * 0.5f;
    return crown;
}

} // namespace Panda
