#include "Viewport/SelectionPivot.hpp"

#include "Viewport/EditorViewports.hpp"

#include <Panda/GameLogic/Entity.hpp>
#include <Panda/GameLogic/World.hpp>
#include <PandaEditorKit/Selection.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_set>
#include <vector>

namespace Panda {

namespace {

    // A gesture is one gesture while its turns come closer to each other than this, in seconds (a
    // swipe of a trackpad does not turn on every frame).
    constexpr float HOLD = 0.25f;

    // The selected entities and everything under them. An entity under two selected ones (a parent
    // and its child are both selected) is walked once.
    std::unordered_set<UUID> selectedWithChildren(World &world) {
        std::unordered_set<UUID> ids;
        std::vector<UUID> pending;
        for (UUID id : Editor::selection().entityIds()) { pending.push_back(id); }
        while (!pending.empty()) {
            const UUID id = pending.back();
            pending.pop_back();
            Entity entity = world.getById(id);
            if (!entity.isValid() || !ids.insert(id).second) { continue; }
            for (UUID child : entity.getChildEntities()) { pending.push_back(child); }
        }
        return ids;
    }

} // namespace

std::optional<SelectionSphere> selectionSphere(World &world, EditorViewports &viewports) {
    const Editor::Selection &selection = Editor::selection();
    if (!selection.hasEntities()) { return std::nullopt; }
    const std::unordered_set<UUID> ids = selectedWithChildren(world);
    glm::vec3 low, high;
    if (!viewports.worldView().meshBounds(low, high, &ids)) { return SelectionSphere{selection.medianPosition(), 1.f}; }
    return SelectionSphere{(low + high) * 0.5f, std::max(glm::length(high - low) * 0.5f, 0.1f)};
}

SelectionPivot::SelectionPivot(EditorViewports &viewports)
    : m_viewports(viewports) {}

void SelectionPivot::update(double deltaTime) {
    m_hold = std::max(m_hold - static_cast<float>(deltaTime), 0.f);
}

std::optional<glm::vec3> SelectionPivot::find(World &world) {
    const Editor::Selection &selection = Editor::selection();
    if (!selection.hasEntities()) { return std::nullopt; }
    const bool sameGesture =
        m_hold > 0.f && selection.version() == m_selection && selection.transformVersion() == m_transforms;
    m_hold = HOLD;
    if (!sameGesture) {
        m_selection = selection.version();
        m_transforms = selection.transformVersion();
        m_pivot = middleInFrame(world);
    }
    return m_pivot;
}

std::optional<glm::vec3> SelectionPivot::middleInFrame(World &world) {
    const std::optional<SelectionSphere> sphere = selectionSphere(world, m_viewports);
    if (!sphere) { return std::nullopt; }
    const glm::vec4 clip = m_viewports.editorCamera().getProjection() * m_viewports.cameraController().getViewMatrix() *
                           glm::vec4(sphere->center, 1.f);
    const bool inFrame = clip.w > 0.f && std::abs(clip.x) <= clip.w && std::abs(clip.y) <= clip.w;
    return inFrame ? std::optional(sphere->center) : std::nullopt;
}

} // namespace Panda
