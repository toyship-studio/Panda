#pragma once

#include "Panda/Renderer/FloraCrown.hpp"

#include <Miren/Base.hpp>
#include <glm/glm.hpp>

#include <cstdint>
#include <memory>

namespace Panda {

class Renderer3D;
class RuntimeMesh;

// The leaves a crown drops, on their way down (context/vegetation.md, "Leaf fall"): the season
// takes a leaf off the crown, and this is where it goes. A pass of its own over the crown
// material (veg_leaf_fall): the leaves fall by the year of the crown — while it sheds, as thick
// as it sheds — and in the colors its leaves turned into.
//
// Nothing is simulated: a falling leaf is a blade of a small mesh, and where it is, is a function
// of the time, the tree and the blade, in the vertex shader. The mesh holds the places in the
// crown the leaves of one tree are born at — as many as seasonFallDensity may ask for over the
// ground the crown covers; on each fall a blade carries a leaf as the crown sheds at the year
// of its tree. The one who draws trees as instances — the terrain flora, a preview — draws it
// with the stream the trees themselves stand by. A crown that sheds nothing at the year of the
// frame costs nothing: falling() says so before any draw.
class FloraLeafFall final {
public:
    // How far the wind takes a falling leaf from its place in the crown at most (m): the shader
    // holds it to that (LEAF_FALL_DRIFT_REACH of veg_leaf_fall.vert).
    static constexpr float DRIFT = 20.f;

    FloraLeafFall();
    // The falling leaves of a crown: born through its volume, by the year and in the colors of
    // its material. A crown without a crown material, or without a shape, drops none.
    explicit FloraLeafFall(const FloraCrown &crown);
    ~FloraLeafFall();
    FloraLeafFall(FloraLeafFall &&other) noexcept;
    FloraLeafFall &operator=(FloraLeafFall &&other) noexcept;

    // Whether a leaf of the crown may be in the air at the year of the frame (SceneSeason): never
    // for an evergreen, for a material with seasonFallDensity 0 and outside the time the crown
    // sheds its leaves.
    bool falling() const;
    // How far from the camera a tree may stand for a leaf of it to be in sight (m), the trees
    // `scaleMax` times the size of the model at most: the range the shader draws a leaf to —
    // while it is a pixel or two of the picture — the crown it is born in and the wind (DRIFT).
    // The one who draws gathers the trees within it: the leaves of the others would cost their
    // vertices for nothing.
    float reach(float scaleMax) const;
    // The trees of the stream drop their leaves: `trees` — a matrix per tree, where it stands
    // (StaticResources::instanceMat4Layout; the final transform is model × instance), `offset` —
    // where the stream begins in the buffer, bytes. One draw of the scene pass; the other passes
    // draw nothing — a leaf in the air casts no shadow and is not picked.
    void submit(
        Renderer3D &renderer, glm::mat4 &model, Miren::VertexBufferHandle trees, uint32_t count, intptr_t offset = 0
    ) const;

private:
    AssetRef<MaterialAsset> m_material; // the crown material
    std::unique_ptr<RuntimeMesh> m_mesh; // the blades at the places their leaves are born at
    float m_radius = 0.f;                // of the crown, horizontal (m)
};

} // namespace Panda
