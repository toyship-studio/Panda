#include "Panda/Renderer/Renderer3D.hpp"
#include <Foundation/Profile.hpp>
#include "Panda/Assets/StaticResources.hpp"
#include "Panda/Extensions/Extensions.hpp"
#include "Panda/GameLogic/GameContext.hpp"

#include <glm/glm.hpp>
#include <algorithm>
#include <cstring>

namespace Panda {

namespace {

    uint32_t buildDefaultRenderState(AssetRef<MaterialAsset> material) {
        uint32_t state = MIREN_STATE_DEPTH_TEST;
        if (!material || !material->isDoubleSided()) { state |= MIREN_STATE_CULL_FACE; }
        // A blended surface is tested against the depth of the opaque scene and leaves it as it
        // is: what lies behind a pane of glass is still there for the next pane and for whatever
        // reads the depth of the frame.
        if (material && material->isBlended()) { state |= MIREN_STATE_BLEND | MIREN_STATE_NO_DEPTH_WRITE; }
        return state;
    }


    // Shadow depth pass: transparent geometry casts none; alpha-mask cuts holes with the masked
    // variant (the fields are read by the naming convention of the lit template: baseColorTexture
    // + alphaCutoff).
    bool castsShadow(const AssetRef<MaterialAsset> &material) {
        return !material || !material->isBlended();
    }

    bool shadowMasked(const AssetRef<MaterialAsset> &material) {
        return material && material->alphaMode() == MaterialAlphaMode::Cutout && material->hasField("baseColorTexture");
    }

    uint32_t buildShadowRenderState(const AssetRef<MaterialAsset> &material) {
        uint32_t state = MIREN_STATE_DEPTH_TEST | MIREN_STATE_NO_COLOR_WRITE;
        if (!material || !material->isDoubleSided()) { state |= MIREN_STATE_CULL_FACE; }
        return state;
    }

    // The block of an instanced draw of copies a system scatters: a shader may vary them by their
    // places (DrawUbo::instanceCopies).
    DrawUbo copiesBlock(DrawUbo block) {
        block.instanceCopies.x = 1.f;
        return block;
    }

} // namespace

Renderer3D::Renderer3D()
    : m_viewId(0)
    , m_viewProj(1.f)
    , m_drawData()
    , m_mode(RenderingMode::DEFAULT)
    , m_sceneLighting() {}

Renderer3D::Renderer3D(Panda::Renderer3D &&other)
    : m_viewId(other.m_viewId)
    , m_viewProj(other.m_viewProj)
    , m_drawData(other.m_drawData) {}

void Renderer3D::begin(RenderingMode mode, Miren::ViewId id) {
    m_mode = mode;
    m_viewId = id;
    // The scene blocks of the frame go to the view of the pass, every draw of the view reads them
    // (the sprites too). The scene: the blocks and the system textures. A shadow depth pass: a
    // caster with its own depth variant reads the blocks (the light direction, the wind), while
    // the shadow atlas is the render target of the pass — the blocks go without the textures.
    // Picking and the selection mask read none of it.
    if (mode == RenderingMode::DEFAULT) {
        m_scene.bind(id);
    } else if (mode == RenderingMode::SHADOW_DEPTH) {
        m_scene.bindBlocks(id);
    }
}

void Renderer3D::setLighting(const WorldLightingData &lighting) {
    m_sceneLighting = lighting;
    m_scene.assemble(lighting); // the lighting is one per frame: its passes begin after this
}

// Shadow depth pass: the program by the vertex layout and the material; for the masked variant —
// the alpha threshold in its own UBO and the baseColorTexture of the material. Returns invalid if
// the mesh does not cast a shadow (transparent).
Miren::ProgramHandle Renderer3D::bindShadowDepthProgram(
    const AssetRef<MaterialAsset> &material, const MeshLayoutPrograms *layoutPrograms, ShaderVariant instances
) {
    if (!castsShadow(material)) { return MIREN_INVALID_HANDLE; }
    // A caster with its OWN depth variant (the shadowVariant of the shader — like
    // instancedVariant): the impostor billboard turns the quad towards the light in the vertex
    // shader, a crown drops its leaves by the season — the builtin shadow_depth cannot reproduce
    // either. The material fields are bound as a whole (the mask atlas + the parameters), the
    // light direction comes with the scene blocks of the cascade view (begin).
    if (material) {
        Miren::ProgramHandle shadowVariant = material->getShaderAsset()->getShadowMirenHandle(instances);
        if (shadowVariant.isValid()) {
            Miren::setState(buildShadowRenderState(material));
            Miren::setDepthBias(0.f, m_sceneLighting.shadows.slopeBias);
            material->bindFields();
            return shadowVariant;
        }
    }
    AssetRef<ShaderAsset> shader;
    const bool masked = layoutPrograms == nullptr && shadowMasked(material);
    if (layoutPrograms) {
        shader = layoutPrograms->shadowDepth; // a custom vertex layout — its own depth variant
    } else if (instances == ShaderVariant::Instanced) {
        shader =
            masked ? StaticResources::shadowDepthInstancedMaskedShader : StaticResources::shadowDepthInstancedShader;
    } else if (instances == ShaderVariant::Particle) {
        shader = masked ? StaticResources::shadowDepthParticleMaskedShader : StaticResources::shadowDepthParticleShader;
    } else {
        shader = masked ? StaticResources::shadowDepthMaskedShader : StaticResources::shadowDepthShader;
    }
    Miren::ProgramHandle shaderHandle = shader->getMirenHandle();
    Miren::setState(buildShadowRenderState(material));
    // A constant bias is negligible for a float depth — only the slope one; the rest is the normal
    // offset and the receiver bias in the shader.
    Miren::setDepthBias(0.f, m_sceneLighting.shadows.slopeBias);
    if (masked) {
        // The alpha threshold and multiplier come from the material fields on the CPU (the shader
        // does not need the layout of its UBO).
        const float mask[4] = {
            material->getFloatFieldValue("alphaCutoff", 0.5f),
            material->getVec4FieldValue("baseColorFactor", Vec4(1.f, 1.f, 1.f, 1.f)).w,
            0.f,
            0.f
        };
        Miren::addInputUniformBuffer("SHADOW_MASK", mask, sizeof(mask));
        material->bindTextureField("baseColorTexture");
    }
    return shaderHandle;
}

void Renderer3D::submit(UUID id, glm::mat4 &model, AssetRef<RuntimeMeshAsset> mesh, AssetRef<MaterialAsset> _material) {
    if (!mesh) { return; }
    submit(id, model, mesh->getMesh(), _material);
}

void Renderer3D::submit(UUID id, glm::mat4 &model, const RuntimeMesh &mesh, AssetRef<MaterialAsset> _material) {
    PANDA_PROFILE_SCOPE_N("Renderer3D::submit runtime");
    AssetRef<MaterialAsset> material;
    {
        PANDA_PROFILE_SCOPE_N("Renderer3D: state");
        switch (m_mode) {
            case RenderingMode::DEFAULT: {
                if (!_material) {
                    material = StaticResources::defaultLitMaterial;
                } else {
                    material = _material;
                }
                Miren::setState(
                    buildDefaultRenderState(material) | (m_forceWireframe ? MIREN_STATE_WIREFRAME : 0)
                );
                break;
            }
            case RenderingMode::GEOMETRY_ONLY: {
                Miren::setState(0); // the silhouette of the geometry: no depth, both sides
                material = StaticResources::selectedGeometryMaterial;
                break;
            }
            case RenderingMode::IDS: {
                Miren::setState(MIREN_STATE_DEPTH_TEST | MIREN_STATE_CULL_FACE);
                // A custom vertex layout (the meshLayouts registry) — its own IDS variant of the shader.
                const MeshLayoutPrograms *layoutPrograms =
                    GameContext::getExtensions().meshLayouts.find(mesh.m_bufferLayoutHandle);
                material = layoutPrograms ? layoutPrograms->ids : StaticResources::idsMaterial;
                material->setFieldValue("id", id);
                break;
            }
            case RenderingMode::SHADOW_DEPTH: {
                material = _material;
                break;
            }
        }
    }
    // A runtime mesh exists before its buffers are built: its geometry may still be
    // generating on a background job, or the chunk may be empty. Skip it until it has
    // geometry instead of asserting.
    if (!mesh.m_vertexBufferHandle.isValid() || !mesh.m_indexBufferHandle.isValid()) { return; }
    Miren::ProgramHandle shaderHandle;
    if (m_mode == RenderingMode::SHADOW_DEPTH) {
        // A custom vertex layout — its own depth variant (as in IDS).
        shaderHandle = bindShadowDepthProgram(
            material, GameContext::getExtensions().meshLayouts.find(mesh.m_bufferLayoutHandle), ShaderVariant::Plain
        );
        if (!shaderHandle.isValid()) { return; }
    } else {
        shaderHandle = material->getShaderAsset()->getMirenHandle();
        {
            PANDA_PROFILE_SCOPE_N("Renderer3D: bindFields");
            material->bindFields();
        }
    }
    {
        PANDA_PROFILE_SCOPE_N("Renderer3D: ubo+draw");
        bindBlock(DrawUbo::of(m_viewProj, model, mesh.m_boundsMin, mesh.m_boundsMax, mesh.m_hasBounds));
        Miren::setVertexBuffer(mesh.m_vertexBufferHandle);
        Miren::setIndexBuffer(mesh.m_indexBufferHandle, 0, mesh.m_indicesCount);
        Miren::submit(m_viewId, shaderHandle);
    }
    if (m_mode == RenderingMode::IDS) { material->setFieldValue("id", 0u); }
    countDrawCall();
}

// Instanced rendering requires a vertex shader with instance attributes: the template shaders
// carry their instanced variant themselves (setInstancedVariant in StaticResources, the fragment
// shader is shared, the MATERIAL_FIELDS layout matches by construction); without a variant the
// shader is used as is — a custom one must be instance-compatible by itself.
void Renderer3D::drawInstancedPrimitive(
    const DrawUbo &draw,
    AssetRef<MaterialAsset> material,
    Miren::VertexBufferHandle vertexBuffer,
    Miren::IndexBufferHandle indexBuffer,
    uint32_t indicesCount,
    Miren::VertexBufferHandle instanceBuffer,
    Miren::VertexLayoutHandle instanceLayout,
    uint32_t instanceCount,
    intptr_t instanceOffset
) {
    Miren::ProgramHandle shaderHandle;
    if (m_mode == RenderingMode::SHADOW_DEPTH) {
        shaderHandle = bindShadowDepthProgram(material, nullptr, ShaderVariant::Instanced);
        if (!shaderHandle.isValid()) { return; }
    } else {
        {
            PANDA_PROFILE_SCOPE_N("Renderer3D: state");
            Miren::setState(buildDefaultRenderState(material) | (m_forceWireframe ? MIREN_STATE_WIREFRAME : 0));
            shaderHandle = material->getShaderAsset()->getInstancedMirenHandle();
        }
        {
            PANDA_PROFILE_SCOPE_N("Renderer3D: bindFields");
            material->bindFields();
        }
    }
    {
        PANDA_PROFILE_SCOPE_N("Renderer3D: ubo+draw");
        bindBlock(draw);
        Miren::setVertexBuffer(vertexBuffer);
        Miren::setIndexBuffer(indexBuffer, 0, indicesCount);
        Miren::setInstanceBuffer(instanceBuffer, instanceLayout, instanceOffset, instanceCount);
        Miren::submit(m_viewId, shaderHandle);
    }
    countDrawCall();
}

void Renderer3D::submitInstanced(
    glm::mat4 &model,
    const RuntimeMesh &mesh,
    AssetRef<MaterialAsset> _material,
    Miren::VertexBufferHandle instanceBuffer,
    Miren::VertexLayoutHandle instanceLayout,
    uint32_t instanceCount
) {
    PANDA_PROFILE_SCOPE_N("Renderer3D::submitInstanced");
    // Instances (vegetation etc.) are not picked and not highlighted per object;
    // they cast a shadow only on the common vertex (the instanced depth shader knows its layout).
    if (m_mode != RenderingMode::DEFAULT && m_mode != RenderingMode::SHADOW_DEPTH) { return; }
    if (!instanceBuffer.isValid() || !instanceLayout.isValid() || instanceCount == 0) { return; }
    if (!mesh.m_vertexBufferHandle.isValid() || !mesh.m_indexBufferHandle.isValid()) { return; }
    if (m_mode == RenderingMode::SHADOW_DEPTH &&
        mesh.m_bufferLayoutHandle.id != StaticResources::generalVertexLayout.id) {
        // The builtin instanced depth knows only the common vertex; a non-standard layout
        // casts a shadow only with its OWN depth variant of the shader (the impostor billboard).
        AssetRef<ShaderAsset> shader =
            _material ? _material->getShaderAsset() : AssetRef<ShaderAsset>();
        if (!shader || !shader->getShadowMirenHandle(ShaderVariant::Instanced).isValid()) { return; }
    }
    AssetRef<MaterialAsset> material = _material ? _material : StaticResources::instancedLitMaterial;
    drawInstancedPrimitive(
        copiesBlock(DrawUbo::of(m_viewProj, model, mesh.m_boundsMin, mesh.m_boundsMax, mesh.m_hasBounds)),
        material,
        mesh.m_vertexBufferHandle,
        mesh.m_indexBufferHandle,
        mesh.m_indicesCount,
        instanceBuffer,
        instanceLayout,
        instanceCount
    );
}

void Renderer3D::submitInstanced(
    glm::mat4 &model,
    const InstancedModel::Part &part,
    Miren::VertexBufferHandle instanceBuffer,
    Miren::VertexLayoutHandle instanceLayout,
    uint32_t instanceCount,
    intptr_t instanceOffset
) {
    PANDA_PROFILE_SCOPE_N("Renderer3D::submitInstanced part");
    if (m_mode != RenderingMode::DEFAULT && m_mode != RenderingMode::SHADOW_DEPTH) { return; }
    if (!instanceBuffer.isValid() || !instanceLayout.isValid() || instanceCount == 0) { return; }
    InstancedModel::Draw draw;
    if (!InstancedModel::resolve(part, draw)) { return; }
    if (m_mode == RenderingMode::SHADOW_DEPTH && draw.vertexLayout.id != StaticResources::generalVertexLayout.id) {
        // As for any instanced mesh: the builtin instanced depth knows only the common vertex.
        AssetRef<ShaderAsset> shader = draw.material ? draw.material->getShaderAsset() : AssetRef<ShaderAsset>();
        if (!shader || !shader->getShadowMirenHandle(ShaderVariant::Instanced).isValid()) { return; }
    }
    AssetRef<MaterialAsset> material = draw.material.get() != nullptr ? draw.material : StaticResources::instancedLitMaterial;
    drawInstancedPrimitive(
        copiesBlock(DrawUbo::of(m_viewProj, model, draw.boundsMin, draw.boundsMax, draw.bounded)), material,
        draw.vertexBuffer, draw.indexBuffer, draw.indicesCount, instanceBuffer, instanceLayout, instanceCount,
        instanceOffset
    );
}

void Renderer3D::submitEntities(
    const InstancedModel::Part &part, Miren::VertexBufferHandle instances, uint32_t count, intptr_t offset
) {
    PANDA_PROFILE_SCOPE_N("Renderer3D::submitEntities");
    // The outline of the selection draws the selected entities one by one.
    if (m_mode == RenderingMode::GEOMETRY_ONLY) { return; }
    if (!instances.isValid() || count == 0) { return; }
    InstancedModel::Draw draw;
    if (!InstancedModel::resolve(part, draw)) { return; }
    // The matrices of the entities are in the stream: the model is the world itself. The flag of
    // copies stays 0 — each entity is drawn as it is alone.
    const DrawUbo block = DrawUbo::of(m_viewProj, glm::mat4(1.f), draw.boundsMin, draw.boundsMax, draw.bounded);
    if (m_mode == RenderingMode::IDS) {
        // Picking: the id of each entity comes with its instance (ids_instanced.vert), the field
        // `id` of the material stays 0.
        Miren::setState(MIREN_STATE_DEPTH_TEST | MIREN_STATE_CULL_FACE);
        StaticResources::idsMaterial->bindFields();
        bindBlock(block);
        Miren::setVertexBuffer(draw.vertexBuffer);
        Miren::setIndexBuffer(draw.indexBuffer, 0, draw.indicesCount);
        Miren::setInstanceBuffer(instances, StaticResources::instanceMat4IdLayout, offset, count);
        Miren::submit(m_viewId, StaticResources::idsMaterial->getShaderAsset()->getInstancedMirenHandle());
        return;
    }
    // The material a single entity takes: its own, the slot of its mesh, or the default lit one.
    AssetRef<MaterialAsset> material = draw.material.get() != nullptr ? draw.material : StaticResources::defaultLitMaterial;
    drawInstancedPrimitive(
        block, material, draw.vertexBuffer, draw.indexBuffer, draw.indicesCount, instances,
        StaticResources::instanceMat4Layout, count, offset
    );
}

void Renderer3D::drawParticles(
    const DrawUbo &draw, AssetRef<MaterialAsset> material, Miren::VertexBufferHandle vertexBuffer,
    Miren::IndexBufferHandle indexBuffer, uint32_t indicesCount, Miren::ProgramHandle program,
    const ParticleUbo &values, const ParticleRecord *records, uint32_t count
) {
    if (!m_particleRecords) { m_particleRecords = std::make_unique<ParticleRecordsUbo>(); }
    const uint32_t slots = std::max(values.particleMode.x, 1u);
    for (uint32_t first = 0; first < count; first += ParticleRecordsUbo::CAPACITY) {
        const uint32_t chunk = std::min(ParticleRecordsUbo::CAPACITY, count - first);
        Miren::ProgramHandle shaderHandle = program;
        if (m_mode == RenderingMode::SHADOW_DEPTH) {
            shaderHandle = bindShadowDepthProgram(material, nullptr, ShaderVariant::Particle);
            if (!shaderHandle.isValid()) { return; }
        } else {
            Miren::setState(buildDefaultRenderState(material) | (m_forceWireframe ? MIREN_STATE_WIREFRAME : 0));
            material->bindFields();
        }
        // The records past the chunk are never read: no instance names them.
        std::memcpy(m_particleRecords->particleRecords, records + first, chunk * sizeof(ParticleRecord));
        bindBlock(draw);
        bindBlock(values);
        bindBlock(*m_particleRecords);
        Miren::setVertexBuffer(vertexBuffer);
        Miren::setIndexBuffer(indexBuffer, 0, indicesCount);
        Miren::setInstanceCount(chunk * slots);
        Miren::submit(m_viewId, shaderHandle);
        countDrawCall();
    }
}

void Renderer3D::submitParticles(
    const InstancedModel::Part &part, const ParticleUbo &values, const ParticleRecord *records, uint32_t count
) {
    PANDA_PROFILE_SCOPE_N("Renderer3D::submitParticles");
    if (m_mode != RenderingMode::DEFAULT && m_mode != RenderingMode::SHADOW_DEPTH) { return; }
    if (count == 0 || records == nullptr) { return; }
    InstancedModel::Draw draw;
    if (!InstancedModel::resolve(part, draw)) { return; }
    // The particle variants know the common vertex only.
    if (draw.vertexLayout.id != StaticResources::generalVertexLayout.id) { return; }
    AssetRef<MaterialAsset> material = draw.material.get() != nullptr ? draw.material : StaticResources::defaultLitMaterial;
    ShaderAsset *shader = material->getShaderAsset().get();
    if (shader == nullptr || !shader->hasParticleVariant()) { return; }
    // The particles stand in the world by their records: the model is the world itself.
    drawParticles(
        DrawUbo::of(m_viewProj, glm::mat4(1.f), draw.boundsMin, draw.boundsMax, draw.bounded), material,
        draw.vertexBuffer, draw.indexBuffer, draw.indicesCount, shader->getParticleMirenHandle(), values, records,
        count
    );
}

void Renderer3D::submitParticles(
    const RuntimeMesh &mesh, AssetRef<MaterialAsset> material, const ParticleUbo &values,
    const ParticleRecord *records, uint32_t count
) {
    PANDA_PROFILE_SCOPE_N("Renderer3D::submitParticles material");
    if (m_mode != RenderingMode::DEFAULT && m_mode != RenderingMode::SHADOW_DEPTH) { return; }
    if (count == 0 || records == nullptr || !material) { return; }
    if (!mesh.m_vertexBufferHandle.isValid() || !mesh.m_indexBufferHandle.isValid()) { return; }
    AssetRef<ShaderAsset> shader = material->getShaderAsset();
    if (!shader) { return; }
    // A template with a particle variant (a lit material: lit quads) is drawn by the variant and
    // casts a shadow; any other shader is a particle shader as it is, of the scene pass only.
    const bool variant = shader->hasParticleVariant();
    if (!variant && m_mode == RenderingMode::SHADOW_DEPTH) { return; }
    drawParticles(
        DrawUbo::of(m_viewProj, glm::mat4(1.f), mesh.m_boundsMin, mesh.m_boundsMax, mesh.m_hasBounds), material,
        mesh.m_vertexBufferHandle, mesh.m_indexBufferHandle, mesh.m_indicesCount,
        variant ? shader->getParticleMirenHandle() : shader->getMirenHandle(), values, records, count
    );
}

void Renderer3D::submitSky(const glm::mat4 &skyViewProj, AssetRef<MaterialAsset> material) {
    if (m_mode == RenderingMode::IDS || m_mode == RenderingMode::SHADOW_DEPTH) { return; }
    if (!material || !StaticResources::defaultSkyMesh) { return; }
    const RuntimeMesh &sky = StaticResources::defaultSkyMesh->getMesh();
    if (!sky.m_vertexBufferHandle.isValid()) {
        PND_ASSERT(false, "Invalid vertex buffer for mesh");
        return;
    }
    if (!sky.m_indexBufferHandle.isValid()) {
        PND_ASSERT(false, "Invalid index buffer for mesh");
        return;
    }
    Miren::ProgramHandle shaderHandle = material->getShaderAsset()->getMirenHandle();
    material->bindFields();
    // The sky of a view: its sun (panda/sky.hlsli); the scene blocks come with the view — a sky
    // that shows the environment map it drew finds it there.
    bindBlock(DrawUbo{skyViewProj, glm::mat4(1.f)});
    bindBlock(SkyUbo::from(m_sceneLighting.skySun, false));
    Miren::setVertexBuffer(sky.m_vertexBufferHandle);
    Miren::setIndexBuffer(sky.m_indexBufferHandle, 0, sky.m_indicesCount);
    Miren::setState(MIREN_STATE_CULL_FACE);
    Miren::submit(m_viewId, shaderHandle);
    countDrawCall();
}

void Renderer3D::submit(
    UUID id,
    glm::mat4 &model,
    AssetRef<ImportedMeshAsset> mesh,
    uint32_t submeshIndex,
    uint32_t primitiveIndex,
    AssetRef<MaterialAsset> _material
) {
    if (!mesh) { return; }
    AssetRef<MaterialAsset> material;
    switch (m_mode) {
        case RenderingMode::DEFAULT: {
            if (!_material) {
                material = StaticResources::defaultLitMaterial;
            } else {
                material = _material;
            }
            Miren::setState(
                buildDefaultRenderState(material) | (m_forceWireframe ? MIREN_STATE_WIREFRAME : 0)
            );
            break;
        }
        case RenderingMode::GEOMETRY_ONLY: {
            Miren::setState(0); // the silhouette of the geometry: no depth, both sides
            material = StaticResources::selectedGeometryMaterial;
            break;
        }
        case RenderingMode::IDS: {
            Miren::setState(MIREN_STATE_DEPTH_TEST | MIREN_STATE_CULL_FACE);
            material = StaticResources::idsMaterial;
            material->setFieldValue("id", id);
            break;
        }
        case RenderingMode::SHADOW_DEPTH: {
            material = _material;
            break;
        }
    }
    if (submeshIndex >= mesh->m_submeshes.size()) { return; }
    if (primitiveIndex >= mesh->m_submeshes[submeshIndex].primitives.size()) { return; }
    ImportedPrimitive &primitive = mesh->m_submeshes[submeshIndex].primitives[primitiveIndex];
    if (!primitive.vertexBufferHandle.isValid()) {
        PND_ASSERT(false, "Invalid vertex buffer for mesh");
        return;
    }
    if (!primitive.indexBufferHandle.isValid()) {
        PND_ASSERT(false, "Invalid index buffer for mesh");
        return;
    }
    Miren::ProgramHandle shaderHandle;
    if (m_mode == RenderingMode::SHADOW_DEPTH) {
        shaderHandle = bindShadowDepthProgram(material, nullptr, ShaderVariant::Plain);
        if (!shaderHandle.isValid()) { return; }
    } else {
        shaderHandle = material->getShaderAsset()->getMirenHandle();
        material->bindFields();
    }
    bindBlock(DrawUbo::of(m_viewProj, model, primitive.boundsMin, primitive.boundsMax, primitive.hasBounds));
    Miren::setVertexBuffer(primitive.vertexBufferHandle);
    Miren::setIndexBuffer(primitive.indexBufferHandle, 0, primitive.indicesCount);
    Miren::submit(m_viewId, shaderHandle);
    if (m_mode == RenderingMode::IDS) { material->setFieldValue("id", 0u); }
    countDrawCall();
}

void Renderer3D::end() {
    flush();
}

void Renderer3D::flush() {}

Renderer3D::Statistics Renderer3D::getStats() {
    return m_drawData.stats;
}

void Renderer3D::resetStats() {
    m_drawData.stats = {};
}

void Renderer3D::countDrawCall() {
    if (m_mode == RenderingMode::DEFAULT) {
        m_drawData.stats.drawCalls += 1;
    } else if (m_mode == RenderingMode::SHADOW_DEPTH) {
        m_drawData.stats.shadowDrawCalls += 1;
    }
}

void Renderer3D::setViewProj(glm::mat4 viewProj) {
    m_viewProj = viewProj;
}

Renderer3D &Renderer3D::operator=(Renderer3D &&other) {
    m_viewId = other.m_viewId;
    m_viewProj = other.m_viewProj;
    return *this;
}

} // namespace Panda
