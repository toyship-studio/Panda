#pragma once

#include "Panda/Base/Base.hpp"
#include <vector>
#include "Panda/GameLogic/GameContext.hpp"
#include "Panda/Assets/TextureAsset.hpp"
#include "Panda/Assets/ShaderAsset.hpp"
#include "Panda/Renderer/MaterialData.hpp"
#include "Panda/Renderer/Std140Buffer.hpp"
#include "Base/AssetRef.hpp"

#include <Miren/Miren.hpp>
#include <cstdint>
#include <cstdlib>

namespace Panda {

// How a surface meets what is behind it: the values of the field `alphaMode` of a material.
enum class MaterialAlphaMode : uint32_t {
    Opaque = 0,
    Cutout = 1, // holes by the alpha of the base color (alphaCutoff)
    Blend = 2,  // drawn over what is behind it, after the opaque surfaces
};

// A material: a shader and the values of its fields. It may name a parent: a field it has no
// value of its own for (MaterialField::inherited) it takes from the nearest parent that has a
// field of the same name and value shape, whatever the shaders of the two — the way every
// material takes the wind of the world by name (MaterialSystemValues). A field is drawn with the
// value of the world first, then the material's own, then its parent's (and its parent's), then
// the value it holds.
class MaterialAsset : public Asset {
public:
    // How far up a chain of parents is looked: it ends a circle a file may make.
    static constexpr int MAX_PARENTS = 16;

    MaterialAsset()
        : Asset(AssetType::MATERIAL) {}

    MaterialAsset(const MaterialData &data, AssetRef<ShaderAsset> shader, AssetRef<MaterialAsset> parent = {})
        : Asset(AssetType::MATERIAL)
        , m_data(data)
        , m_shaderRef(shader)
        , m_parentRef(parent) {}

    // The shader that draws the material: the one it names, or the Lit fallback when it names none
    // or the one it names is not a shader that is there.
    AssetRef<ShaderAsset> getShaderAsset();
    // The shader as the material names it (its .mat), found or not; 0 — none.
    AssetId getShaderId() const {
        return m_shaderRef.getId();
    }
    // The parent as the material names it, found or not; 0 — none.
    AssetId getParentId() const {
        return m_parentRef.getId();
    }
    const MaterialAsset *getParent() const {
        return m_parentRef.get();
    }
    // Whether the material is `material` or takes from it: `material` is among its parents.
    bool takesFrom(const MaterialAsset *material) const;
    // Another parent. Refused (false) when it would close a circle — it is this material or takes
    // from it. From none, a field whose value is the one the parent gives becomes inherited and the
    // others stay its own: the material looks as it did. To none, every field keeps the value it
    // took, as its own. From one parent to another, the own values stay and the rest follow.
    bool setParent(AssetRef<MaterialAsset> parent);

    // Fields/textures are written to the draw state by name; which program the slots land on
    // is decided by submit(viewId, program) — the material knows nothing about programs.
    void bindFields();
    // What a draw of the material is made of, as one number: the shader object that draws it, the
    // bytes of its fields as bindFields binds them (its own values, its parents', the world's, the
    // runtime ones) and the texture objects of its texture fields. A picture drawn once and kept
    // (the environment map of a sky, SkyMap) is drawn again when it changes.
    uint64_t drawStamp();
    // A single material texture (or its fallback) — a depth pass with alpha-mask reads only
    // baseColorTexture; the field blob does not go there (the material layout is arbitrary).
    void bindTextureField(const char *name);
    bool hasField(const char *name) const;
    // The value becomes the material's own.
    void setFieldValue(const char *name, MaterialFieldValue value);
    // A slot fed by a system every frame (world systems, flora): silent (no field — no
    // contribution), marks the field as runtime — the value lives only in memory and is not
    // written to .mat, and a child does not take it.
    void setRuntimeField(const char *name, MaterialFieldValue value);
    // The values as the material has them (valueOf), the world aside.
    uint32_t getUIntFieldValue(const char *name, uint32_t defaultValue = 0) const;
    float getFloatFieldValue(const char *name, float defaultValue = 0.f) const;
    Vec4 getVec4FieldValue(const char *name, Vec4 defaultValue = Vec4()) const; // VEC4 or COLOR
    // What a draw asks of any material, by the names the templates give the fields: `alphaMode`
    // (a shader without the field draws opaque) and `doubleSided` (without it — one side).
    MaterialAlphaMode alphaMode() const;
    bool isBlended() const {
        return alphaMode() == MaterialAlphaMode::Blend;
    }
    bool isDoubleSided() const;
    // A field as it is — its value and whether the value is the material's own — to put back
    // exactly with restoreField after a change for a moment (a bake that mutes a field). An empty
    // field when there is none.
    MaterialField getField(const char *name) const;
    void restoreField(const MaterialField &field);

    // The value of a field of this material, the world aside: its own; when it is inherited, that
    // of the nearest parent with the field that has its own, else of the farthest one that has the
    // field; the value it holds when no parent has the field.
    const MaterialFieldValue &valueOf(const MaterialField &field) const;
    // As it is drawn: a system value of the same name (MaterialSystemValues) first, then valueOf.
    const MaterialFieldValue &resolve(const MaterialField &field) const;
    // The field of the nearest parent that has one of the same name and value shape, runtime ones
    // aside; nullptr — no parent has it.
    const MaterialField *parentField(const MaterialField &field) const;
    // Who the parents are and how often each was changed: it changes with any value a parent may
    // give. The cache of the fields is checked by it; a form that shows values of the parents too.
    uint64_t parentsStamp() const;

    // The fields as they are: a material made from another one starts from them.
    const MaterialData &getData() const {
        return m_data;
    }

#ifdef PND_EDITOR
    MaterialData &getInputs();
    // Another shader for the material in memory: the fields are the caller's to match to it
    // (updateFields, the template of a built-in shader) — the editor's material document.
    void setShader(AssetRef<ShaderAsset> shader);
    void updateFields();
    void setChanged(bool value) override;
    bool isChanged() const override;
#endif

private:
#ifdef PND_EDITOR
    bool m_isChanged = false;
#endif
    void buildFieldsUbo(Std140Buffer &ubo) const;
    // The texture a texture field is drawn with: the one valueOf names; none — its fallback.
    AssetRef<TextureAsset> textureOf(const MaterialField &field) const;
    void bindTexture(const MaterialField &field) const;
    // The field of this material a child takes for its `field`: of the same name and value shape,
    // the runtime ones aside; nullptr — it has none.
    const MaterialField *fieldGivenFor(const MaterialField &field) const;
    // The cache of the fields block, built again when a value it holds may have changed.
    void refreshFieldsCache();
    // A value of the material changed: its cache and the caches of its children are built again.
    void changed();

    MaterialData m_data;
    // Cache of the assembled MATERIAL_FIELDS UBO: rebuilt only after a field change
    // (bindFields is called on every submit of every mesh — a hot path).
    mutable std::vector<uint8_t> m_cachedFieldsUbo;
    mutable bool m_fieldsUboDirty = true;
    // The MaterialSystemValues version the cache was built with: editing a system value
    // (same-named fields are set by the engine) lazily rebuilds the UBOs of all materials.
    mutable uint32_t m_systemValuesVersion = 0;
    // The parentsStamp the cache was built with.
    mutable uint64_t m_cachedParentsStamp = 0;
    // Grows with every change of a value a child may take (not of a runtime field).
    uint32_t m_version = 0;
    AssetRef<ShaderAsset> m_shaderRef;
    AssetRef<MaterialAsset> m_parentRef;
};

} // namespace Panda
