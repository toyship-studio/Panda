#pragma once

#include "Base/AssetHandler.hpp"
#include "Panda/Renderer/ShaderSpirvReflectionData.hpp"

#include <Miren/Miren.hpp>

namespace Panda {

// What the instances of a draw are, for the program of a shader: none (the shader as it is), a
// stream of matrices (the instanced variant), the particles of an emitter (the particle variant).
enum class ShaderVariant : uint32_t { Plain, Instanced, Particle };

/// A shader program from a cooked pair of stage files. The program is created on its first use:
/// a shader nothing draws is never compiled, and a pair replaced before the first draw (an engine
/// scene shader recooked for a project) costs nothing.
class ShaderAsset : public Asset {
public:
    ShaderAsset();
    ShaderAsset(const path_t &vertexBinPath, const path_t &fragmentBinPath);
    ~ShaderAsset();
    Miren::ProgramHandle getMirenHandle();
    // Another cooked pair under the same asset: the id and every material that refers to the
    // shader stay, the next use creates the program of the new pair.
    void reload(const path_t &vertexBinPath, const path_t &fragmentBinPath);
    // Instanced variant of the template (shared fragment shader, vertex shader with instance
    // attributes) — a property of the shader ITSELF, like variants in Unity/UE: the renderer
    // knows no specific templates. The ref is the base Asset: AssetRef<ShaderAsset> inside its
    // own definition is still an incomplete type (pass it via asBaseAsset()).
    void setInstancedVariant(AssetRef<Asset> variant) {
        m_instancedVariant = variant;
    }
    // Program for an instanced draw: the variant, and without it — its own (a custom shader
    // must be instancing-compatible itself).
    Miren::ProgramHandle getInstancedMirenHandle() {
        ShaderAsset *variant = static_cast<ShaderAsset *>(m_instancedVariant.get());
        return variant ? variant->getMirenHandle() : getMirenHandle();
    }
    // The shader has an instanced variant: what it draws, it draws as instances the same way
    // (RenderSystem::MeshList draws entities of one mesh and one material together only then).
    bool hasInstancedVariant() {
        return m_instancedVariant.get() != nullptr;
    }
    // Particle variant of the template: the same source as the instanced variant with
    // PANDA_PARTICLE_VARIANT defined — the instances are the particles of an emitter, each computed
    // in the vertex shader from its record (panda/instance.hlsli). Unlike the instanced one it has
    // no fallback: a shader without the variant cannot draw a particle, and a particle that is a
    // world leaves its meshes on such a shader out.
    void setParticleVariant(AssetRef<Asset> variant) {
        m_particleVariant = variant;
    }
    bool hasParticleVariant() {
        return m_particleVariant.get() != nullptr;
    }
    Miren::ProgramHandle getParticleMirenHandle() {
        ShaderAsset *variant = static_cast<ShaderAsset *>(m_particleVariant.get());
        return variant ? variant->getMirenHandle() : Miren::ProgramHandle();
    }
    // Depth variant for shadow cascades — for a shader whose shadow the builtin shadow_depth
    // cannot reproduce: non-standard geometry of the vertex shader (an impostor billboard expands
    // the quad there), a coverage of its own (a crown drops its leaves by the season). If set,
    // the renderer draws the caster with it (with the material fields); if not set — the
    // regular builtin path by layout/mask.
    void setShadowVariant(AssetRef<Asset> variant) {
        m_shadowVariant = variant;
    }
    // The depth variant for a draw of these instances: the one of the instanced or the particle
    // variant (a template drawn several ways has one for each); for instances, the shader's own
    // without an instanced variant; none for particles without a particle variant.
    Miren::ProgramHandle getShadowMirenHandle(ShaderVariant instances = ShaderVariant::Plain) {
        ShaderAsset *shader = this;
        if (instances == ShaderVariant::Instanced && m_instancedVariant.get() != nullptr) {
            shader = static_cast<ShaderAsset *>(m_instancedVariant.get());
        } else if (instances == ShaderVariant::Particle) {
            shader = static_cast<ShaderAsset *>(m_particleVariant.get());
            if (shader == nullptr) { return Miren::ProgramHandle(); }
        }
        ShaderAsset *variant = static_cast<ShaderAsset *>(shader->m_shadowVariant.get());
        return variant ? variant->getMirenHandle() : Miren::ProgramHandle();
    }
#ifdef PND_EDITOR
    virtual ShaderSpirvReflectionData getReflectionData();
#endif

private:
    path_t m_vertexBinPath; // empty — the shader has no pair (it failed to cook): nothing is drawn
    path_t m_fragmentBinPath;
    Miren::ProgramHandle m_handle;
    AssetRef<Asset> m_instancedVariant;
    AssetRef<Asset> m_particleVariant;
    AssetRef<Asset> m_shadowVariant;
};

} // namespace Panda
