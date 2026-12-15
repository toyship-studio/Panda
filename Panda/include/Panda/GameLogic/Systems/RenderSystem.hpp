#pragma once

#include "Panda/Assets/Base/AssetRef.hpp"
#include "Panda/Assets/ImportedMeshAsset.hpp"
#include "Panda/Assets/MaterialAsset.hpp"
#include "Panda/Assets/RuntimeMeshAsset.hpp"
#include "Panda/Base/Base.hpp"
#include "Panda/Renderer/InstancedModel.hpp"

#include <glm/glm.hpp>

#include <cstdint>
#include <unordered_set>
#include <vector>

namespace Panda {

class World;
class Renderer2D;
class Renderer3D;
struct SkyComponent;

// Feeding world geometry to the renderers by component families — functions over registry views;
// the order of passes is set by World::renderWorld (between sprites and meshes — the world systems
// from the Extensions::worldSystems registry). Common culling — the view frustum of the pass
// matrix (in the shadow depth pass — of the cascade).
namespace RenderSystem {

    // View frustum planes in the space of the matrix (Gribb–Hartmann), without near: behind the
    // camera the side planes converge to a point — the near plane is not needed for culling.
    // A pass that knows more than its matrix says narrows the frustum by planes of its own (a
    // shadow cascade: CascadedShadowMap::cascadeCasterPlanes).
    struct Frustum {
        static constexpr uint32_t MAX_PLANES = 24;
        glm::vec4 planes[MAX_PLANES];
        uint32_t count = 0;

        static Frustum of(const glm::mat4 &viewProj);
        // More planes to be inside of (dot(plane.xyz, point) + plane.w >= 0); those that do not
        // fit are left out — the frustum stays a little wider.
        void narrow(const std::vector<glm::vec4> &more);
        // AABB (mesh-local) against the planes after the transform: center/extents via abs(M).
        bool visible(const glm::mat4 &transform, const glm::vec3 &localMin, const glm::vec3 &localMax) const;
    };

    // The material a sky is drawn with — into the frame and into the environment map of the
    // world: the one it names, or the default one (the studio picture).
    AssetRef<MaterialAsset> skyMaterialOf(const SkyComponent &sky);
    // Sky: the sky of the frame; null — no sky.
    void submitSky(const SkyComponent *sky, Renderer3D &renderer, const glm::mat4 &skyViewProj);
    // Sprites (they cast no shadow — not called in the depth pass).
    void submitSprites(World &world, Renderer2D &renderer, const Frustum &frustum);
    // The meshes a world draws in a frame — runtime meshes, greyboxing primitives, the primitives
    // of imported meshes — read from its registry ONCE (collect): the world transform of each
    // (the hierarchy is walked here and nowhere else), its bounds and its material. Every pass of
    // the frame — the scene, each shadow cascade and lamp tile, picking — culls and submits from
    // the list. A frame has many passes and a world many entities: walking the registry and the
    // hierarchy for each pass was the cost of a shadow.
    //
    // Entities that draw one mesh with one material are drawn together: one instanced draw per
    // pass, the matrices of those in sight of the pass — with their ids in the picking pass — in
    // the transient buffer of the frame (Renderer3D::submitEntities). Each is still culled on its
    // own, and each looks as it does alone. A mesh is drawn so when its material's shader has an
    // instanced variant (ShaderAsset::hasInstancedVariant) and its vertex is the common one; a
    // blended mesh is sorted and drawn alone, and so is the one entity of its kind in sight.
    class MeshList final {
    public:
        // One mesh of the list: a runtime mesh or a primitive shape (`mesh`), or a primitive of
        // an imported mesh (`imported`), with the transform that puts it into the world.
        struct Item {
            UUID id;
            glm::mat4 transform;
            glm::vec3 boundsMin = glm::vec3(0.f);
            glm::vec3 boundsMax = glm::vec3(0.f);
            bool bounded = false; // no bounds — never culled
            bool blended = false;
            // The material it is drawn with; ownMaterial — the entity names it itself (false —
            // it is the one of the slot of the imported mesh, or the default of a primitive).
            AssetRef<MaterialAsset> material;
            bool ownMaterial = false;
            AssetRef<RuntimeMeshAsset> mesh;      // a runtime mesh or a primitive,
            AssetRef<ImportedMeshAsset> imported; // or a primitive of an imported mesh
            uint32_t submeshIndex = 0;
            uint32_t primitiveIndex = 0;
        };

        // The meshes of the world now, and which of them are drawn together.
        void collect(World &world);
        const std::vector<Item> &items() const {
            return m_items;
        }
        // Opaque meshes first, then the blended ones (alphaMode 2 of the material) from the
        // farthest to the nearest to the camera, so that each is drawn over what is behind it.
        // Blended meshes cast no shadow: the depth pass skips them.
        void submit(
            Renderer3D &renderer, const Frustum &frustum, bool shadowPass, const glm::vec3 &cameraPosition
        ) const;
        // The box of the world around the collected meshes — all of them, or those of the given
        // entities. false — none of them has bounds (nothing to frame).
        bool bounds(glm::vec3 &outMin, glm::vec3 &outMax, const std::unordered_set<UUID> *entities = nullptr) const;

    private:
        // Entities of one mesh and one material: the items m_together[first, first + count).
        struct Batch {
            InstancedModel::Part part;
            uint32_t first = 0;
            uint32_t count = 0;
        };

        void submitItem(Renderer3D &renderer, const Item &item) const;
        // The entities of a batch in sight of the pass, as one draw (one by one what the transient
        // buffer of the frame has no room for).
        void submitBatch(Renderer3D &renderer, const Batch &batch, const Frustum &frustum) const;

        std::vector<Item> m_items;
        std::vector<Batch> m_batches;
        std::vector<uint32_t> m_together; // the items of the batches, batch by batch
        std::vector<uint32_t> m_alone;    // the items drawn one by one
        mutable std::vector<uint32_t> m_inSight; // a batch in sight of a pass (scratch)
    };

} // namespace RenderSystem

} // namespace Panda
