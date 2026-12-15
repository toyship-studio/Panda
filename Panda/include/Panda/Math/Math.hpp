#pragma once

#include "Panda/Base/Base.hpp"

#include <glm/glm.hpp>

namespace Panda {

namespace Math {

    glm::vec3 smoothDamp(
        glm::vec3 current,
        glm::vec3 target,
        glm::vec3 &currentVelocity,
        float smoothTime,
        float deltaTime,
        float maxSpeed = FLT_MAX
    );

    // The axis-aligned box around a local box after a transform, as its center and its half
    // extents (through abs(M): no corner is transformed).
    inline void transformedBox(
        const glm::mat4 &transform, const glm::vec3 &localMin, const glm::vec3 &localMax, glm::vec3 &outCenter,
        glm::vec3 &outExtents
    ) {
        const glm::vec3 half = (localMax - localMin) * 0.5f;
        outCenter = glm::vec3(transform * glm::vec4((localMin + localMax) * 0.5f, 1.f));
        outExtents = glm::abs(glm::vec3(transform[0])) * half.x + glm::abs(glm::vec3(transform[1])) * half.y +
                     glm::abs(glm::vec3(transform[2])) * half.z;
    }

} // namespace Math

} // namespace Panda