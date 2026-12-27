#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <optional>

namespace Panda {

class EditorViewports;
class World;

// The sphere around the selected entities.
struct SelectionSphere final {
    glm::vec3 center;
    float radius;
};

// Around the box of the meshes of the selected entities and of everything under them (a model is
// selected by its root); a meter around an entity that draws nothing (a light, an empty). Empty —
// nothing is selected.
std::optional<SelectionSphere> selectionSphere(World &world, EditorViewports &viewports);

// The point the camera goes round while it orbits: the middle of the selection, while the camera
// sees it. A selection out of the frame — chosen in the tree, left behind — is not a pivot: the
// camera would swing round a point nobody looks at.
//
// It is found when a gesture begins — the camera did not go round for a moment — and again when
// the selection is another one or its entities moved: the frames of one gesture do not walk the
// meshes again, and a gesture keeps the pivot it began with.
class SelectionPivot final {
public:
    explicit SelectionPivot(EditorViewports &viewports);

    void update(double deltaTime); // once a frame
    // Asked on the frames the camera goes round; empty — nothing to go round.
    std::optional<glm::vec3> find(World &world);

private:
    std::optional<glm::vec3> middleInFrame(World &world);

    EditorViewports &m_viewports;
    std::optional<glm::vec3> m_pivot;
    uint64_t m_selection = 0;  // Selection::version it was found at
    uint64_t m_transforms = 0; // …and Selection::transformVersion
    float m_hold = 0.f;        // seconds the gesture is still the same one without a turn
};

} // namespace Panda
