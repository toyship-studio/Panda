#pragma once

#include "Panda/GameLogic/Components/TransformComponent.hpp"
#include "Panda/Base/Base.hpp"
#include "Panda/Assets/MaterialAsset.hpp"
#include "Panda/Assets/RuntimeMeshAsset.hpp"
#include "Panda/Assets/ImportedMeshAsset.hpp"
#include "Panda/GameLogic/Camera.hpp"
#include "Panda/Renderer/InstancedModel.hpp"
#include "Panda/Renderer/RenderingMode.hpp"
#include "Panda/Renderer/SceneBlocks.hpp"
#include "Panda/Renderer/ShaderInterface/ShaderBlocks.hpp"
#include "Panda/Renderer/WorldLighting.hpp"

#include <Miren/Miren.hpp>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace Panda {

struct MeshLayoutPrograms; // Extensions/ResourceProviders.hpp

class Renderer3D final {
public:
    // Draw calls of the frame by passes: accumulated between resetStats (once per frame, World) —
    // the scene (DEFAULT) and the sum of the shadow passes (SHADOW_DEPTH); IDS/GEOMETRY_ONLY are
    // not counted.
    struct Statistics {
        uint32_t drawCalls = 0;
        uint32_t shadowDrawCalls = 0;
    };

    struct DrawData {
        Renderer3D::Statistics stats;
    };

    Renderer3D();
    Renderer3D(Renderer3D &&other);
    ~Renderer3D() = default;
    void begin(RenderingMode mode, Miren::ViewId id);
    // The sky behind everything, drawn with a sky material (panda/sky.hlsli) under the sun of the
    // frame. Not in the picking and the shadow depth passes.
    void submitSky(const glm::mat4 &skyViewProj, AssetRef<MaterialAsset> material);
    void submit(UUID id, glm::mat4 &model, AssetRef<RuntimeMeshAsset> mesh, AssetRef<MaterialAsset> material);
    // Meshes outside the asset registry (the owner holds the RuntimeMesh itself — chunks,
    // procedural geometry). A mesh with its own vertex layout (Extensions::meshLayouts) goes
    // through the programs of that layout in the IDS and depth passes.
    void submit(UUID id, glm::mat4 &model, const RuntimeMesh &mesh, AssetRef<MaterialAsset> material);
    // One mesh of an instanced model (InstancedModel::Part): a primitive of an imported mesh or a
    // mesh of the registry. Its material: the part's own → the slot of the imported mesh → the
    // builtin instancedLit. instanceOffset — where the stream begins in the buffer, bytes (a
    // stream of this frame in the transient buffer of Miren). The instances are copies a system
    // scatters (DrawUbo::instanceCopies).
    void submitInstanced(
        glm::mat4 &model,
        const InstancedModel::Part &part,
        Miren::VertexBufferHandle instanceBuffer,
        Miren::VertexLayoutHandle instanceLayout,
        uint32_t instanceCount,
        intptr_t instanceOffset = 0
    );
    void submit(
        UUID id,
        glm::mat4 &model,
        AssetRef<ImportedMeshAsset> mesh,
        uint32_t submeshIndex,
        uint32_t primitiveIndex,
        AssetRef<MaterialAsset> material
    );
    // Entities of a world that draw one mesh with one material, as one instanced draw
    // (RenderSystem::MeshList): each is drawn as it is drawn alone. `part` names the mesh and the
    // material (empty — the default lit one, as for a single entity). The stream holds the matrix
    // of each entity in the world (StaticResources::instanceMat4Layout) — in the picking pass
    // followed by its id (instanceMat4IdLayout). The scene, the shadow depth and the picking
    // passes; the material's shader has an instanced variant and the mesh the common vertex.
    void submitEntities(
        const InstancedModel::Part &part, Miren::VertexBufferHandle instances, uint32_t count, intptr_t offset
    );
    // Instancing: the mesh is drawn instanceCount times with one draw call. instanceBuffer — a
    // vertex buffer with instance data laid out by instanceLayout (for matrices —
    // StaticResources::instanceMat4Layout, 4×vec4 = the columns of glm::mat4; the final transform =
    // model × instance). The material's shader must declare the instance attributes after the
    // vertex ones (fallback — instancedLitMaterial). Passes — DEFAULT and SHADOW_DEPTH: instances
    // are not picked and not highlighted per object.
    void submitInstanced(
        glm::mat4 &model,
        const RuntimeMesh &mesh,
        AssetRef<MaterialAsset> material,
        Miren::VertexBufferHandle instanceBuffer,
        Miren::VertexLayoutHandle instanceLayout,
        uint32_t instanceCount
    );
    // The particles of an emitter: `count` records × `values.particleMode.x` slots of each, as
    // instances without a stream — each particle is computed in the vertex shader from its record
    // (panda/particles.hlsli). More records than a block holds (ParticleRecordsUbo::CAPACITY) are
    // several draws. Particles are not picked.
    //
    // A mesh of a particle that is a world (`values.particlePlace` — where it stands in the
    // particle): its material — the part's own, the slot of the imported mesh, or the default lit
    // one — is drawn by the particle variant of its shader, and a shader without one draws nothing.
    // The scene and the shadow depth passes.
    void submitParticles(
        const InstancedModel::Part &part, const ParticleUbo &values, const ParticleRecord *records, uint32_t count
    );
    // A mesh drawn with the material of an emitter — its quad. A template with a particle variant (a
    // lit material: lit quads) is drawn by the variant, in the scene and the shadow depth passes;
    // any other shader is written for particles and draws them as it is, in the scene pass only.
    void submitParticles(
        const RuntimeMesh &mesh, AssetRef<MaterialAsset> material, const ParticleUbo &values,
        const ParticleRecord *records, uint32_t count
    );
    void end();
    // Debug wireframe of the DEFAULT pass (editor viewport); does not touch highlighting/IDS.
    void setForceWireframe(bool force) {
        m_forceWireframe = force;
    }
    RenderingMode getMode() const {
        return m_mode;
    }
    Statistics getStats();
    void resetStats();
    void setViewProj(glm::mat4 viewProj);
    // The lighting of the frame, before its passes begin: the scene blocks are assembled here
    // once (SceneBlocks), and begin() gives them to the view of a pass that reads them — every
    // draw into that view does, a Renderer2D or a module drawing into the same view included.
    void setLighting(const WorldLightingData &lighting);
    // The scene blocks of the last frame (setLighting): what a pass over the finished frame —
    // the fog — reads the light of the world from.
    const SceneBlocks &sceneBlocks() const {
        return m_scene;
    }

    Renderer3D &operator=(Renderer3D &&other);

private:
    void flush();
    void countDrawCall();
    // layoutPrograms — the programs of the mesh's own vertex layout (null — the common layout);
    // `instances` — what the instances of the draw are.
    Miren::ProgramHandle bindShadowDepthProgram(
        const AssetRef<MaterialAsset> &material, const MeshLayoutPrograms *layoutPrograms, ShaderVariant instances
    );
    // Common tail of the submitParticles overloads: per block of records — the program, the state,
    // the material fields, the blocks of the draw, the count of instances, submit.
    void drawParticles(
        const DrawUbo &draw, AssetRef<MaterialAsset> material, Miren::VertexBufferHandle vertexBuffer,
        Miren::IndexBufferHandle indexBuffer, uint32_t indicesCount, Miren::ProgramHandle program,
        const ParticleUbo &values, const ParticleRecord *records, uint32_t count
    );
    // Common tail of the submitInstanced overloads — the single source of truth of the instanced
    // draw: pass program, state, material fields on the slots of that program, the block of the
    // draw (its matrices and the box of the mesh), submit.
    void drawInstancedPrimitive(
        const DrawUbo &draw,
        AssetRef<MaterialAsset> material,
        Miren::VertexBufferHandle vertexBuffer,
        Miren::IndexBufferHandle indexBuffer,
        uint32_t indicesCount,
        Miren::VertexBufferHandle instanceBuffer,
        Miren::VertexLayoutHandle instanceLayout,
        uint32_t instanceCount,
        intptr_t instanceOffset = 0
    );

    DrawData m_drawData;
    RenderingMode m_mode;
    bool m_forceWireframe = false;
    Miren::ViewId m_viewId;
    glm::mat4 m_viewProj;
    WorldLightingData m_sceneLighting;
    SceneBlocks m_scene; // the scene blocks of the frame, assembled in setLighting
    // The records of a particle draw being assembled (16 KB: kept, not put on the stack per draw).
    std::unique_ptr<ParticleRecordsUbo> m_particleRecords;
};

} // namespace Panda
