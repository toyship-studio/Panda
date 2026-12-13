#include "Panda/Renderer/FloraLeafFall.hpp"

#include "Panda/Assets/StaticResources.hpp"
#include "Panda/Renderer/MeshData.hpp"
#include "Panda/Renderer/Renderer3D.hpp"
#include "Panda/Renderer/RenderingMode.hpp"
#include "Panda/Renderer/RuntimeMesh.hpp"
#include "Panda/Renderer/SceneSeason.hpp"
#include "Panda/Renderer/Vertex.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Panda {

namespace {

    // The leaves are born through the ball of the crown up to this share of its radii: the cards
    // of a crown reach past their leaves, and a leaf that appeared at the very box would come
    // out of the air beside the tree.
    constexpr float BORN_WITHIN = 0.8f;
    // The blades of a crown — the leaves of one tree in the air at most: three per square meter of
    // the ground the crown of the model covers, within bounds — a tree drawn larger spreads them
    // over more. Each tells the shader the ground it stands for: the share of the blades that
    // carry a leaf at the peak is seasonFallDensity times that ground at the scale of the tree.
    constexpr float LEAVES_PER_SQUARE_METER = 3.f;
    constexpr uint32_t FEWEST_LEAVES = 16;
    constexpr uint32_t MOST_LEAVES = 512;
    // No leaf is born lower than this above the origin of the tree (m, the space of the model): the
    // box of a crown reaches down to the ground, and a leaf born there would have nowhere to fall.
    constexpr float LOWEST_BIRTH = 1.f;
    // How far from the camera a leaf is drawn, per meter of its length, at most — the longest of
    // a crown is 1.25 times seasonLeafSize (LEAF_FALL_RANGE of veg_leaf_fall.vert).
    constexpr float RANGE_PER_METER = 500.f;
    constexpr float LONGEST_LEAF = 1.25f;

    float lot(uint32_t &seed) {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>((seed >> 8) & 0xFFFFFFu) / 16777216.f;
    }

    // Whether [fromA, toA] and [fromB, toB] meet.
    bool meet(float fromA, float toA, float fromB, float toB) {
        return fromA <= toB && fromB <= toA;
    }

} // namespace

FloraLeafFall::FloraLeafFall() = default;
FloraLeafFall::~FloraLeafFall() = default;
FloraLeafFall::FloraLeafFall(FloraLeafFall &&other) noexcept = default;
FloraLeafFall &FloraLeafFall::operator=(FloraLeafFall &&other) noexcept = default;

FloraLeafFall::FloraLeafFall(const FloraCrown &crown) {
    if (crown.material.get() == nullptr || crown.radius <= 0.f || crown.halfHeight <= 0.f) { return; }
    m_material = crown.material;
    m_radius = crown.radius;
    // A blade per leaf, its four corners at the place the leaf is born at: the vertex shader
    // spreads them and takes the leaf down (veg_leaf_fall.vert). The places go in pairs across
    // the vertical through the middle of the crown, so the box of the mesh is centered on it — the
    // shader turns the places about that vertical from fall to fall.
    const glm::vec3 radii = glm::vec3(crown.radius, crown.halfHeight, crown.radius) * BORN_WITHIN;
    const glm::vec2 corners[4] = {{-1.f, -1.f}, {1.f, -1.f}, {1.f, 1.f}, {-1.f, 1.f}};
    const float footprint = 3.14159265f * crown.radius * crown.radius;
    uint32_t leaves = static_cast<uint32_t>(footprint * LEAVES_PER_SQUARE_METER);
    leaves = std::clamp((leaves + 1u) & ~1u, FEWEST_LEAVES, MOST_LEAVES); // the places go in pairs
    const float groundPerLeaf = footprint / static_cast<float>(leaves);
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    vertices.reserve(leaves * 4);
    indices.reserve(leaves * 6);
    uint32_t seed = 0x2545F491u;
    glm::vec3 fromMiddle(0.f);
    for (uint32_t leaf = 0; leaf < leaves; leaf++) {
        if (leaf % 2 == 0) {
            // Evenly through the unit ball: a direction even over the sphere, a distance by the
            // cube root; a place too low is drawn again.
            for (int attempt = 0; attempt < 8; attempt++) {
                const float y = lot(seed) * 2.f - 1.f;
                const float angle = lot(seed) * 6.2831853f;
                const float ring = std::sqrt(std::max(1.f - y * y, 0.f));
                fromMiddle = glm::vec3(ring * std::cos(angle), y, ring * std::sin(angle)) * std::cbrt(lot(seed)) * radii;
                if (crown.center.y + fromMiddle.y >= LOWEST_BIRTH) { break; }
            }
        } else {
            // The pair: across the vertical through the middle, at the same height.
            fromMiddle = glm::vec3(-fromMiddle.x, fromMiddle.y, -fromMiddle.z);
        }
        glm::vec3 place = crown.center + fromMiddle;
        place.y = std::max(place.y, std::min(LOWEST_BIRTH, crown.center.y + crown.halfHeight));
        const uint32_t first = static_cast<uint32_t>(vertices.size());
        for (const glm::vec2 &corner : corners) {
            // The id of a blade draws its lots (veg_leaf_fall.vert).
            vertices.emplace_back(
                place, corner, glm::vec3(0.f, 1.f, 0.f), Color(groundPerLeaf, 0.f, 0.f, 1.f), 1.f,
                static_cast<int32_t>(leaf + 1)
            );
        }
        indices.insert(indices.end(), {first, first + 1, first + 2, first + 2, first + 3, first});
    }
    const uint32_t vertexBytes = static_cast<uint32_t>(vertices.size() * sizeof(Vertex));
    MeshData data(
        StaticResources::generalVertexLayout, Foundation::Memory::copying(vertices.data(), vertexBytes), vertexBytes,
        Foundation::Memory::copying(indices.data(), static_cast<uint32_t>(indices.size() * sizeof(uint32_t))),
        static_cast<uint32_t>(indices.size())
    );
    data.vertexStride = sizeof(Vertex);
    m_mesh = std::make_unique<RuntimeMesh>();
    m_mesh->update(data);
}

bool FloraLeafFall::falling() const {
    const MaterialAsset *material = m_material.get();
    if (material == nullptr || !m_mesh) { return false; }
    if (material->getUIntFieldValue("seasonal", 0u) == 0u) { return false; }
    if (material->getFloatFieldValue("seasonFallDensity", 0.f) <= 0.f) { return false; }
    // When the first and the last leaf of the crown leave it — seasonShedding of
    // panda/season.hlsli is above zero between them (a hold spread past 1 is taken as 1).
    const float turnStart = material->getFloatFieldValue("seasonTurnStart", 0.f);
    const float turnEnd = std::max(material->getFloatFieldValue("seasonTurnEnd", 0.f), turnStart);
    const float turnLength = std::max(material->getFloatFieldValue("seasonTurnLength", 0.f), 1.e-4f);
    const float holdSpread = std::clamp(material->getFloatFieldValue("seasonHoldSpread", 0.f), 0.f, 1.f);
    const float holdA = material->getFloatFieldValue("seasonHoldA", 0.f);
    const float holdB = material->getFloatFieldValue("seasonHoldB", 0.f);
    const float first = turnStart + turnLength + std::min(holdA, holdB) * (1.f - holdSpread);
    const float last = turnEnd + turnLength + std::max(holdA, holdB) * (1.f + holdSpread);
    // The trees of a kind live by years of their own, half the spread to each side of the year
    // of the world; the year is a circle, and a leaf that holds on past its end falls in the next.
    const float spread = std::abs(material->getFloatFieldValue("seasonTreeSpread", 0.f)) * 0.5f;
    const float year = SceneSeason::yearPhase();
    for (int turn = -2; turn <= 1; turn++) {
        const float from = year - spread + static_cast<float>(turn);
        const float to = year + spread + static_cast<float>(turn);
        if (meet(from, to, first, last)) { return true; }
    }
    return false;
}

float FloraLeafFall::reach(float scaleMax) const {
    const MaterialAsset *material = m_material.get();
    if (material == nullptr) { return 0.f; }
    const float leafSize = std::max(material->getFloatFieldValue("seasonLeafSize", 0.f), 0.f);
    return (RANGE_PER_METER * LONGEST_LEAF * leafSize + m_radius) * scaleMax + DRIFT;
}

void FloraLeafFall::submit(
    Renderer3D &renderer, glm::mat4 &model, Miren::VertexBufferHandle trees, uint32_t count, intptr_t offset
) const {
    if (!m_mesh || renderer.getMode() != RenderingMode::DEFAULT) { return; }
    renderer.submitInstanced(
        model, *m_mesh, m_material, StaticResources::vegLeafFallShader, trees, StaticResources::instanceMat4Layout, count,
        offset
    );
}

} // namespace Panda
