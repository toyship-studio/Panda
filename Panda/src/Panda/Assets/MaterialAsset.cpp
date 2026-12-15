#include "Panda/Application/Application.hpp"
#include "Panda/Assets/MaterialAsset.hpp"
#include "Panda/Assets/MaterialSystemValues.hpp"
#include "Panda/Base/ColorSpace.hpp"
#include "Panda/Renderer/ShaderInterface/ShaderBlocks.hpp"
#include "Panda/Renderer/Std140Buffer.hpp"
#include "Panda/Serialization/ShaderReflectionDataMapper.hpp"
#include "Panda/Assets/StaticResources.hpp"

namespace Panda {

namespace {

    Miren::TextureHandle getFallbackTextureHandle(const std::string &fieldName) {
        if (fieldName == "normalTexture") { return StaticResources::flatNormalTexture->getMirenHandle(); }
        // emissive without a texture = white: the glow is set by emissiveFactor alone (a color)
        // and is turned off by a zero one.
        return StaticResources::whiteTexture->getMirenHandle();
    }

} // namespace

AssetRef<ShaderAsset> MaterialAsset::getShaderAsset() {
    if (m_shaderRef) { return m_shaderRef; }
    return StaticResources::defaultLitShader;
}

void MaterialAsset::bindFields() {
    // Textures are bound on every draw (the draw call state is reset by the submit).
    for (const MaterialField &field : m_data.inputs) {
        if (field.type == MaterialFieldType::TEXTURE) { bindTexture(field); }
    }
    refreshFieldsCache();
    if (!m_cachedFieldsUbo.empty()) {
        Miren::addInputUniformBuffer(
            "MATERIAL_FIELDS", m_cachedFieldsUbo.data(), static_cast<uint32_t>(m_cachedFieldsUbo.size())
        );
    }
    // The frame block (the time) reaches every material draw: the scene, postprocessing, previews.
    Application *application = Application::get();
    bindBlock(FrameUbo::from(application ? application->getTime() : 0.f));
}

void MaterialAsset::refreshFieldsCache() {
    // Scalar fields come from the cache; it is rebuilt after a change of a field (setFieldValue)
    // or of a system value (the engine sets the fields of the same name — the registry version is
    // shared).
    const uint32_t systemVersion = MaterialSystemValues::version();
    if (m_systemValuesVersion != systemVersion) {
        m_systemValuesVersion = systemVersion;
        m_fieldsUboDirty = true;
    }
    // And of a value a parent gives: a material without one walks nothing.
    if (m_parentRef.getId() != 0) {
        const uint64_t parents = parentsStamp();
        if (m_cachedParentsStamp != parents) {
            m_cachedParentsStamp = parents;
            m_fieldsUboDirty = true;
        }
    }
    if (!m_fieldsUboDirty) { return; }
    m_fieldsUboDirty = false;
    m_cachedFieldsUbo.clear();
    Std140Buffer ubo;
    buildFieldsUbo(ubo);
    if (ubo.getSize()) {
        const uint8_t *data = static_cast<const uint8_t *>(ubo.getData());
        m_cachedFieldsUbo.assign(data, data + ubo.getSize());
    }
}

uint64_t MaterialAsset::drawStamp() {
    uint64_t hash = 1469598103934665603ull; // FNV-1a
    const auto mix = [&hash](uint64_t value) {
        for (int byte = 0; byte < 8; ++byte) { hash = (hash ^ ((value >> (byte * 8)) & 0xffu)) * 1099511628211ull; }
    };
    AssetRef<ShaderAsset> shader = getShaderAsset();
    mix(shader ? shader->serial() : 0);
    refreshFieldsCache();
    for (const uint8_t byte : m_cachedFieldsUbo) { hash = (hash ^ byte) * 1099511628211ull; }
    // The textures as bindFields finds them: a field without one draws with its fallback.
    for (const MaterialField &field : m_data.inputs) {
        if (field.type != MaterialFieldType::TEXTURE) { continue; }
        AssetRef<TextureAsset> texture = textureOf(field);
        mix(texture ? texture->serial() : 0);
        mix(texture ? texture->getMirenHandle().id : 0); // a texture made again under the same asset
    }
    return hash;
}

void MaterialAsset::bindTextureField(const char *name) {
    for (const MaterialField &field : m_data.inputs) {
        if (field.type != MaterialFieldType::TEXTURE || field.name != name) { continue; }
        bindTexture(field);
        return;
    }
}

AssetRef<TextureAsset> MaterialAsset::textureOf(const MaterialField &field) const {
    const AssetRef<Asset> &asset = std::get<AssetRef<Asset>>(valueOf(field));
    return asset ? asset.as<TextureAsset>() : AssetRef<TextureAsset>();
}

void MaterialAsset::bindTexture(const MaterialField &field) const {
    AssetRef<TextureAsset> texture = textureOf(field);
    Miren::addInputTexture(field.name, texture ? texture->getMirenHandle() : getFallbackTextureHandle(field.name));
}

bool MaterialAsset::hasField(const char *name) const {
    for (const auto &field : m_data.inputs) {
        if (field.name == name) { return true; }
    }
    return false;
}

void MaterialAsset::buildFieldsUbo(Std140Buffer &ubo) const {
    for (auto &field : m_data.inputs) {
        // A system value of the same name overrides the material — the shared scene settings
        // apply to all materials at once (the same resolve is used when a material is viewed).
        const MaterialFieldValue &value = resolve(field);
        switch (field.type) {
            case MaterialFieldType::FLOAT: {
                ubo.addFloat(std::get<float>(value));
                break;
            }
            case MaterialFieldType::UINT: {
                ubo.addUInt(std::get<uint32_t>(value));
                break;
            }
            case MaterialFieldType::VEC4: {
                Vec4 vec = std::get<Vec4>(value);
                ubo.addVec4(vec.x, vec.y, vec.z, vec.w);
                break;
            }
            case MaterialFieldType::COLOR: {
                // The author specifies the color in sRGB, the shaders work in linear light.
                Vec4 vec = srgbToLinear(std::get<Vec4>(value));
                ubo.addVec4(vec.x, vec.y, vec.z, vec.w);
                break;
            }
            case MaterialFieldType::TEXTURE:
                break; // textures are bound by bindFields directly
            default: {
                PND_ASSERT(false, "Unknown field type");
                break;
            }
        }
    }
}

void MaterialAsset::setFieldValue(const char *name, MaterialFieldValue value) {
    for (auto &field : m_data.inputs) {
        if (field.name == name) {
            field.value = std::move(value);
            field.inherited = false;
            changed();
            return;
        }
    }
    LOG_ERROR_EDITOR("The material has no field named %s.", name);
}

MaterialField MaterialAsset::getField(const char *name) const {
    for (const auto &field : m_data.inputs) {
        if (field.name == name) { return field; }
    }
    return {};
}

void MaterialAsset::restoreField(const MaterialField &restored) {
    for (auto &field : m_data.inputs) {
        if (field.name != restored.name) { continue; }
        field.value = restored.value;
        field.inherited = restored.inherited;
        changed();
        return;
    }
}

void MaterialAsset::changed() {
    m_fieldsUboDirty = true;
    m_version++;
}

const MaterialField *MaterialAsset::fieldGivenFor(const MaterialField &field) const {
    for (const MaterialField &candidate : m_data.inputs) {
        if (candidate.name == field.name && !candidate.runtime && sameFieldShape(candidate.type, field.type)) {
            return &candidate;
        }
    }
    return nullptr;
}

const MaterialField *MaterialAsset::parentField(const MaterialField &field) const {
    const MaterialAsset *parent = m_parentRef.get();
    for (int depth = 0; parent != nullptr && depth < MAX_PARENTS; depth++) {
        if (const MaterialField *given = parent->fieldGivenFor(field)) { return given; }
        parent = parent->m_parentRef.get();
    }
    return nullptr;
}

const MaterialFieldValue &MaterialAsset::valueOf(const MaterialField &field) const {
    if (!field.inherited || field.runtime) { return field.value; }
    const MaterialFieldValue *value = &field.value;
    const MaterialAsset *parent = m_parentRef.get();
    for (int depth = 0; parent != nullptr && depth < MAX_PARENTS; depth++) {
        if (const MaterialField *given = parent->fieldGivenFor(field)) {
            // A parent that takes the field itself gives the value it holds only when nobody
            // above it has one.
            value = &given->value;
            if (!given->inherited) { return *value; }
        }
        parent = parent->m_parentRef.get();
    }
    return *value;
}

const MaterialFieldValue &MaterialAsset::resolve(const MaterialField &field) const {
    const MaterialFieldValue &system = MaterialSystemValues::resolve(field);
    if (&system != &field.value) { return system; }
    return valueOf(field);
}

uint64_t MaterialAsset::parentsStamp() const {
    uint64_t stamp = 0;
    const MaterialAsset *parent = m_parentRef.get();
    for (int depth = 0; parent != nullptr && depth < MAX_PARENTS; depth++) {
        // Who the parent is (a reload makes another object) and how often it was changed.
        stamp = (stamp ^ parent->serial()) * 0x9E3779B97F4A7C15ull;
        stamp = (stamp ^ parent->m_version) * 0xBF58476D1CE4E5B9ull;
        parent = parent->m_parentRef.get();
    }
    return stamp;
}

bool MaterialAsset::takesFrom(const MaterialAsset *material) const {
    const MaterialAsset *above = this;
    for (int depth = 0; above != nullptr && depth <= MAX_PARENTS; depth++) {
        if (above == material) { return true; }
        above = above->m_parentRef.get();
    }
    // A chain that does not end is a circle: nothing more may join it.
    return above != nullptr;
}

bool MaterialAsset::setParent(AssetRef<MaterialAsset> parent) {
    if (const MaterialAsset *candidate = parent.get(); candidate != nullptr && candidate->takesFrom(this)) {
        return false;
    }
    if (parent.getId() == 0) {
        for (MaterialField &field : m_data.inputs) {
            if (!field.inherited) { continue; }
            field.value = MaterialFieldValue(valueOf(field)); // a copy: the parent goes next
            field.inherited = false;
        }
    } else if (m_parentRef.getId() == 0) {
        m_parentRef = parent;
        for (MaterialField &field : m_data.inputs) {
            if (field.runtime) { continue; }
            MaterialField taken = field;
            taken.inherited = true;
            field.inherited = parentField(field) != nullptr && valueOf(taken) == field.value;
        }
    }
    m_parentRef = parent;
    changed();
    return true;
}

void MaterialAsset::setRuntimeField(const char *name, MaterialFieldValue value) {
    // Silent: a user replacement material is allowed not to declare the slot (the contribution
    // is the default one). The field type is not touched — the value must match the type (a
    // texture into TEXTURE, a vector into VEC4); the runtime flag takes the field out of
    // serialization and out of the inspector.
    for (auto &field : m_data.inputs) {
        if (field.name != name) { continue; }
        field.value = std::move(value);
        field.runtime = true;
        // Textures are not part of the UBO — binding them does not require rebuilding the buffer.
        if (field.type != MaterialFieldType::TEXTURE) { m_fieldsUboDirty = true; }
        return;
    }
}

uint32_t MaterialAsset::getUIntFieldValue(const char *name, uint32_t defaultValue) const {
    for (const auto &field : m_data.inputs) {
        if (field.name != name || field.type != MaterialFieldType::UINT) { continue; }
        return std::get<uint32_t>(valueOf(field));
    }
    return defaultValue;
}

float MaterialAsset::getFloatFieldValue(const char *name, float defaultValue) const {
    for (const auto &field : m_data.inputs) {
        if (field.name != name || field.type != MaterialFieldType::FLOAT) { continue; }
        return std::get<float>(valueOf(field));
    }
    return defaultValue;
}

Vec4 MaterialAsset::getVec4FieldValue(const char *name, Vec4 defaultValue) const {
    for (const auto &field : m_data.inputs) {
        if (field.name != name) { continue; }
        if (field.type != MaterialFieldType::VEC4 && field.type != MaterialFieldType::COLOR) { continue; }
        return std::get<Vec4>(valueOf(field));
    }
    return defaultValue;
}

MaterialAlphaMode MaterialAsset::alphaMode() const {
    return static_cast<MaterialAlphaMode>(getUIntFieldValue("alphaMode", 0u));
}

bool MaterialAsset::isDoubleSided() const {
    return getUIntFieldValue("doubleSided", 0u) != 0u;
}

#ifdef PND_EDITOR

MaterialData &MaterialAsset::getInputs() {
    return m_data;
}

void MaterialAsset::setShader(AssetRef<ShaderAsset> shader) {
    m_shaderRef = shader;
    changed(); // the fields the cache was packed for may not be the ones that follow
}

void MaterialAsset::updateFields() {
    if (!m_shaderRef) { return; }
    ShaderSpirvReflectionData reflection = m_shaderRef->getReflectionData();
    MaterialData shaderData = ShaderReflectionDataMapper::toMaterialData(reflection);
    // An empty reflection = there is no data (built-in/binary shader), not "a shader without
    // fields": do not erase the existing material fields.
    if (shaderData.inputs.empty()) { return; }
    for (const MaterialField &field : m_data.inputs) {
        if (!shaderData.hasField(field.name)) {
            LOG_INFO_EDITOR("The shader has no field %s any more: it is removed from the material.", field.name.c_str());
        }
    }
    // The fields of the shader, in the order of its block (annotating a vector with @color does
    // not reset the configured color).
    m_data.conformTo(shaderData);
    changed();
}

void MaterialAsset::setChanged(bool value) {
    m_isChanged = value;
}

bool MaterialAsset::isChanged() const {
    return m_isChanged;
}

#endif

} // namespace Panda
