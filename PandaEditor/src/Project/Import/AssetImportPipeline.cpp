#include "AssetImportPipeline.hpp"
#include "Project/Import/TextureCompressor.hpp"
#include "Project/Loader/AssetHandlerEditor.hpp"
#include <Panda/Assets/BuiltinAssets.hpp>
#include <Panda/Assets/MaterialAsset.hpp>

#include <Panda/Assets/Base/AssetImporterBase.hpp>
#include <Panda/Base/ColorSpace.hpp>
#include <Panda/Serialization/AssetsMapper.hpp>
#include <Panda/Extensions/Extensions.hpp>
#include <Panda/GameLogic/GameContext.hpp>

#include <Rain/Coders/JsonDecoder.hpp>
#include <Rain/Coders/JsonEncoder.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace Panda {

namespace {

    void appendUniqueTexturePath(std::vector<path_t> &paths, const path_t &path) {
        if (path.empty()) { return; }
        if (std::find(paths.begin(), paths.end(), path) != paths.end()) { return; }
        paths.push_back(path);
    }

    AssetRef<Asset> findImportedTexture(
        const std::unordered_map<path_t, AssetId> &pathIndex, const path_t &texturePath
    ) {
        if (texturePath.empty()) { return {}; }
        auto it = pathIndex.find(texturePath);
        return it != pathIndex.end() ? AssetRef<Asset>(it->second) : AssetRef<Asset>();
    }

    MaterialData
    buildMaterialDataFromGltf(const AssetInfo::GltfMaterial &materialMeta, const std::unordered_map<path_t, AssetId> &pathIndex) {
        MaterialData materialData;
        materialData.inputs = {
            MaterialField(
                "baseColorTexture",
                MaterialFieldType::TEXTURE,
                findImportedTexture(pathIndex, materialMeta.baseColorTexturePath)
            ),
            // glTF factors are linear per the spec; the editor stores COLOR fields in authored sRGB.
            MaterialField("baseColorFactor", MaterialFieldType::COLOR, linearToSrgb(materialMeta.baseColorFactor)),
            MaterialField(
                "metallicRoughnessTexture",
                MaterialFieldType::TEXTURE,
                findImportedTexture(pathIndex, materialMeta.metallicRoughnessTexturePath)
            ),
            MaterialField("metallicFactor", MaterialFieldType::FLOAT, materialMeta.metallicFactor),
            MaterialField("roughnessFactor", MaterialFieldType::FLOAT, materialMeta.roughnessFactor),
            MaterialField(
                "normalTexture",
                MaterialFieldType::TEXTURE,
                findImportedTexture(pathIndex, materialMeta.normalTexturePath)
            ),
            MaterialField("normalScale", MaterialFieldType::FLOAT, materialMeta.normalScale),
            MaterialField(
                "occlusionTexture",
                MaterialFieldType::TEXTURE,
                findImportedTexture(pathIndex, materialMeta.occlusionTexturePath)
            ),
            MaterialField("occlusionStrength", MaterialFieldType::FLOAT, materialMeta.occlusionStrength),
            MaterialField(
                "emissiveTexture",
                MaterialFieldType::TEXTURE,
                findImportedTexture(pathIndex, materialMeta.emissiveTexturePath)
            ),
            MaterialField("emissiveFactor", MaterialFieldType::COLOR, linearToSrgb(materialMeta.emissiveFactor)),
            MaterialField("alphaMode", MaterialFieldType::UINT, materialMeta.alphaMode),
            MaterialField("alphaCutoff", MaterialFieldType::FLOAT, materialMeta.alphaCutoff),
            MaterialField("doubleSided", MaterialFieldType::UINT, materialMeta.doubleSided ? 1u : 0u),
            MaterialField("emissiveIntensity", MaterialFieldType::FLOAT, materialMeta.emissiveStrength),
            MaterialField("transmissionFactor", MaterialFieldType::FLOAT, materialMeta.transmissionFactor)
        };
        return materialData;
    }

    // What the file says for the engine (AssetInfo::GltfMaterial::pandaFields) on the fields the
    // material has. A field takes a value of its own type — a number, four numbers (a color as
    // the material file holds it: in sRGB), a picture; a name the material does not have, or a
    // value of another shape, is left out.
    void applyEngineFields(
        MaterialData &materialData,
        const AssetInfo::GltfMaterial &materialMeta,
        const std::unordered_map<path_t, AssetId> &pathIndex
    ) {
        for (const AssetInfo::GltfMaterial::PandaField &engineField : materialMeta.pandaFields) {
            const auto field = materialData.findField(engineField.name);
            if (field == materialData.inputs.end() || field->runtime) { continue; }
            const float *number = std::get_if<float>(&engineField.value);
            const Vec4 *vector = std::get_if<Vec4>(&engineField.value);
            const path_t *picture = std::get_if<path_t>(&engineField.value);
            switch (field->type) {
                case MaterialFieldType::FLOAT:
                    if (number != nullptr) {
                        field->value = *number;
                        field->inherited = false;
                    }
                    break;
                case MaterialFieldType::UINT:
                    if (number != nullptr) {
                        field->value = static_cast<uint32_t>(std::max(*number, 0.f) + 0.5f);
                        field->inherited = false;
                    }
                    break;
                case MaterialFieldType::VEC4:
                case MaterialFieldType::COLOR:
                    if (vector != nullptr) {
                        field->value = *vector;
                        field->inherited = false;
                    }
                    break;
                case MaterialFieldType::TEXTURE:
                    if (picture != nullptr) {
                        const AssetRef<Asset> texture = findImportedTexture(pathIndex, *picture);
                        if (texture.getId() != 0) {
                            field->value = texture;
                            field->inherited = false;
                        }
                    }
                    break;
                default: break;
            }
        }
    }

    // A picture read by its exact values (an id map, a lookup table): linear, not compressed, one
    // level, no filtering.
    void makeExact(AssetInfo::TextureSettings &settings) {
        settings.minFiltering = Miren::NEAREST;
        settings.magFiltering = Miren::NEAREST;
        settings.numMips = 1;
        settings.srgb = false;
        settings.compressed = false;
    }

    bool sameSettings(const AssetInfo::TextureSettings &left, const AssetInfo::TextureSettings &right) {
        return left.minFiltering == right.minFiltering && left.magFiltering == right.magFiltering &&
               left.numMips == right.numMips && left.srgb == right.srgb && left.compressed == right.compressed;
    }

    // An image that has nothing but its red channel — green and blue 0, alpha 255 in every pixel —
    // is stored as that channel: R8 samples the same and takes a quarter of the memory. For
    // linear data only: R8 has no sRGB variant.
    bool keepRedChannelOnly(Miren::TextureCreate &create) {
        if (create.m_format != Miren::RGBA8 || create.m_isCubeMap || create.m_dataMips != 0 || !create.m_data.data) {
            return false;
        }
        const size_t count = static_cast<size_t>(create.m_width) * create.m_height;
        const uint8_t *pixels = static_cast<const uint8_t *>(create.m_data.data);
        for (size_t index = 0; index < count; ++index) {
            const uint8_t *pixel = pixels + index * 4;
            if (pixel[1] != 0 || pixel[2] != 0 || pixel[3] != 255) { return false; }
        }
        Foundation::Memory red = Foundation::Memory::alloc(static_cast<uint32_t>(count));
        uint8_t *reds = static_cast<uint8_t *>(red.data);
        for (size_t index = 0; index < count; ++index) { reds[index] = pixels[index * 4]; }
        create.m_data.release();
        create.m_data = red;
        create.m_format = Miren::R8;
        return true;
    }

    MaterialData
    mergeMaterialDataPreservingExisting(const MaterialData &importedData, const MaterialData &existingData) {
        MaterialData mergedData = importedData;
        for (const auto &existingField : existingData.inputs) {
            auto fieldIt = mergedData.findField(existingField.name);
            if (fieldIt == mergedData.inputs.end()) {
                mergedData.addField(existingField);
                continue;
            }
            if (fieldIt->type != existingField.type) { continue; }
            // An empty texture slot means "not set", not a user's choice: let the import
            // fill it (otherwise a reimport never repairs materials without textures).
            if (existingField.type == MaterialFieldType::TEXTURE) {
                const auto *existingRef = std::get_if<AssetRef<Asset>>(&existingField.value);
                if (!existingRef || existingRef->getId() == 0) { continue; }
            }
            fieldIt->value = existingField.value;
            fieldIt->inherited = existingField.inherited;
        }
        return mergedData;
    }

    // The two are the same material: compared as the editor writes them.
    bool sameFields(const MaterialData &one, const MaterialData &other, bool hasParent) {
        const auto text = [hasParent](const MaterialData &data) {
            MaterialDataDto dto;
            AssetsMapper::toFileDto(data, hasParent, dto);
            std::ostringstream stream;
            Rain::JsonEncoder().encode(stream, dto);
            return stream.str();
        };
        return text(one) == text(other);
    }

} // namespace

AssetImportPipeline::AssetImportPipeline(AssetHandlerEditor &handler)
    : m_handler(handler) {
    m_registerByExtension.emplace(".png", &AssetImportPipeline::importTextureSourceAsset);
    m_registerByExtension.emplace(".jpeg", &AssetImportPipeline::importTextureSourceAsset);
    m_registerByExtension.emplace(".jpg", &AssetImportPipeline::importTextureSourceAsset);
    m_registerByExtension.emplace(".hdr", &AssetImportPipeline::importHdrTextureSourceAsset);
    m_registerByExtension.emplace(".hlsl", &AssetImportPipeline::registerShaderAsset);
    m_registerByExtension.emplace(".mat", &AssetImportPipeline::registerMaterialAsset);
    m_registerByExtension.emplace(".gltf", &AssetImportPipeline::registerMeshAsset);
    m_registerByExtension.emplace(".world", &AssetImportPipeline::registerWorldAsset);
    m_registerByExtension.emplace(".postfx", &AssetImportPipeline::registerPostprocessingAsset);
}

bool AssetImportPipeline::supportsExtension(const path_t &extension) const {
    return m_registerByExtension.contains(extension) ||
           GameContext::getExtensions().assetKinds.hasExtension(extension.string());
}

void AssetImportPipeline::registerAsset(const path_t &path) {
    auto it = m_registerByExtension.find(path.extension());
    if (it != m_registerByExtension.end()) {
        (this->*it->second)(path);
        return;
    }
    // File-based kind from the registry (plugins): the kind is determined by the file extension and header.
    const AssetKind *kind = GameContext::getExtensions().assetKinds.kindOfFile(path);
    if (kind != nullptr && kind->fileBased()) { registerPlainAsset(path, kind->type); }
}

void AssetImportPipeline::importTextureSourceAsset(const path_t &path) {
    importTextureSourceAssetAs(path, TextureUse::Color);
}

void AssetImportPipeline::importHdrTextureSourceAsset(const path_t &path) {
    importTextureSourceAssetAs(path, TextureUse::Data);
}

void AssetImportPipeline::setTextureSrgb(AssetId id, bool srgb) {
    if (!m_handler.m_registry.contains(id)) { return; }
    AssetInfo &info = m_handler.m_registry.at(id);
    if (info.type != AssetType::TEXTURE) { return; }
    AssetInfo::TextureSettings &meta = std::get<AssetInfo::TextureSettings>(info.settings);
    if (meta.srgb == srgb) { return; }
    meta.srgb = srgb;
    m_handler.savePmeta(id);
    if (m_handler.isLoaded(id)) { m_handler.loadInternal(id, true); }
}

void AssetImportPipeline::setTextureCompressed(AssetId id, bool compressed) {
    if (!m_handler.m_registry.contains(id)) { return; }
    AssetInfo &info = m_handler.m_registry.at(id);
    if (info.type != AssetType::TEXTURE) { return; }
    AssetInfo::TextureSettings &meta = std::get<AssetInfo::TextureSettings>(info.settings);
    if (meta.compressed == compressed) { return; }
    meta.compressed = compressed;
    m_handler.savePmeta(id);
    if (m_handler.isLoaded(id)) { m_handler.loadInternal(id, true); } // the cook follows the setting
}

void AssetImportPipeline::setTextureFiltering(
    AssetId id, Miren::TextureFiltering minFiltering, Miren::TextureFiltering magFiltering
) {
    if (!m_handler.m_registry.contains(id)) { return; }
    AssetInfo &info = m_handler.m_registry.at(id);
    if (info.type != AssetType::TEXTURE) { return; }
    AssetInfo::TextureSettings &meta = std::get<AssetInfo::TextureSettings>(info.settings);
    if (meta.minFiltering == minFiltering && meta.magFiltering == magFiltering) { return; }
    meta.minFiltering = minFiltering;
    meta.magFiltering = magFiltering;
    m_handler.savePmeta(id);
    if (m_handler.isLoaded(id)) { m_handler.loadInternal(id, true); }
}

void AssetImportPipeline::setTextureMips(AssetId id, uint32_t numMips) {
    if (!m_handler.m_registry.contains(id)) { return; }
    AssetInfo &info = m_handler.m_registry.at(id);
    if (info.type != AssetType::TEXTURE) { return; }
    AssetInfo::TextureSettings &meta = std::get<AssetInfo::TextureSettings>(info.settings);
    if (meta.numMips == numMips) { return; }
    meta.numMips = numMips;
    m_handler.savePmeta(id);
    if (m_handler.isLoaded(id)) { m_handler.loadInternal(id, true); }
}

void AssetImportPipeline::importTextureSourceAssetAs(const path_t &path, TextureUse use) {
    path_t sourceAssetPath = std::filesystem::relative(path, m_handler.m_projectPath);
    const bool srgb = use == TextureUse::Color;

    auto existingAssetIt = m_handler.m_registeredAssets.find(sourceAssetPath);
    if (existingAssetIt != m_handler.m_registeredAssets.end()) {
        AssetInfo &info = m_handler.m_registry.at(existingAssetIt->second);
        if (info.type != AssetType::TEXTURE) {
            LOG_ERROR_EDITOR("%s is registered as an asset of another kind already.", sourceAssetPath.string().c_str());
            return;
        }
        // Repeated import: a gltf refines what the texture is — the sRGB role of a color or a
        // data map (the rest of its settings is the user's), every setting of an exact one (they
        // are what makes it readable at all).
        AssetInfo::TextureSettings &meta = std::get<AssetInfo::TextureSettings>(info.settings);
        AssetInfo::TextureSettings refined = meta;
        refined.srgb = srgb;
        if (use == TextureUse::Exact) { makeExact(refined); }
        if (sameSettings(meta, refined)) { return; }
        meta = refined;
        m_handler.savePmeta(existingAssetIt->second);
        if (m_handler.isLoaded(existingAssetIt->second)) { m_handler.reload(existingAssetIt->second); }
        return;
    }

    AssetInfo info;
    info.id = m_handler.freshAssetId();
    info.type = AssetType::TEXTURE;
    AssetInfo::TextureSettings meta;
    meta.minFiltering = Miren::LINEAR_MIPMAP_LINEAR;
    meta.magFiltering = Miren::LINEAR;
    meta.numMips = 16; // full pyramid (backends clamp it to the actual size)
    meta.srgb = srgb;
    if (use == TextureUse::Exact) { makeExact(meta); }
    info.settings = meta;
    m_handler.m_registry[info.id] = info;
    m_handler.registerPath(info.id, sourceAssetPath); // the cook itself happens lazily on the first load
    m_handler.savePmeta(info.id);
}

void AssetImportPipeline::registerShaderAsset(const path_t &path) {
    path_t assetPath = std::filesystem::relative(path, m_handler.m_projectPath);
    AssetInfo info;
    info.id = m_handler.freshAssetId();
    info.type = AssetType::SHADER; // no settings: the pair is derived from the vert path by convention
    m_handler.m_registry[info.id] = info;
    m_handler.registerPath(info.id, replaceLastChars(assetPath, "vert.hlsl"));
    m_handler.savePmeta(info.id);
}

void AssetImportPipeline::registerMaterialAsset(const path_t &path) {
    registerPlainAsset(path, AssetType::MATERIAL); // the shader is in the .mat
}

void AssetImportPipeline::registerMeshAsset(const path_t &path) {
    path_t assetPath = std::filesystem::relative(path, m_handler.m_projectPath);
    AssetInfo info;
    info.id = m_handler.freshAssetId();
    info.type = AssetType::IMPORTED_MESH;
    info.settings = AssetInfo::MeshSettings();
    m_handler.m_registry[info.id] = info;
    m_handler.registerPath(info.id, assetPath);
    // A file that cannot be read is an asset all the same: its sidecar keeps the id, and the
    // import comes with a content that can be read (importModelIfChanged).
    if (!importModel(info.id)) { m_handler.savePmeta(info.id); }
}

void AssetImportPipeline::registerWorldAsset(const path_t &path) {
    registerPlainAsset(path, AssetType::WORLD);
}

void AssetImportPipeline::registerPostprocessingAsset(const path_t &path) {
    registerPlainAsset(path, AssetType::POSTPROCESSING);
}

void AssetImportPipeline::registerPlainAsset(const path_t &path, AssetType type) {
    path_t assetPath = std::filesystem::relative(path, m_handler.m_projectPath);
    AssetInfo info;
    info.id = m_handler.freshAssetId();
    info.type = type; // no settings — only the id and the location
    m_handler.m_registry[info.id] = info;
    m_handler.registerPath(info.id, assetPath);
    m_handler.savePmeta(info.id);
}

bool AssetImportPipeline::importModelIfChanged(AssetId id) {
    const auto info = m_handler.m_registry.find(id);
    if (info == m_handler.m_registry.end() || info->second.type != AssetType::IMPORTED_MESH) { return false; }
    const std::string hash = AssetImporterBase::gltfContentHash(m_handler.m_projectPath / m_handler.assetPath(id));
    // A file that is missing says nothing: loading the model tells of it.
    if (hash.empty() || hash == std::get<AssetInfo::MeshSettings>(info->second.settings).sourceHash) { return false; }
    return importModel(id);
}

bool AssetImportPipeline::importModel(AssetId id) {
    if (!refreshMeshSettings(id)) { return false; }
    importTexturesFromGltfMeta(std::get<AssetInfo::MeshSettings>(m_handler.m_registry.at(id).settings));
    createMaterialsFromGltf(id);
    return true;
}

bool AssetImportPipeline::refreshMeshSettings(AssetId assetId) {
    if (!m_handler.m_registry.contains(assetId)) { return false; }
    AssetInfo &info = m_handler.m_registry.at(assetId);
    if (info.type != AssetType::IMPORTED_MESH) { return false; }

    AssetInfo::MeshSettings &meta = std::get<AssetInfo::MeshSettings>(info.settings);
    path_t gltfPath = m_handler.m_projectPath / m_handler.assetPath(assetId);
    if (!std::filesystem::exists(gltfPath)) { return false; }

    // A file that cannot be read says nothing: the settings and their mark stay, and the next
    // look at the file tries again.
    AssetInfo::MeshSettings refreshedMeta;
    if (!AssetImporterBase::loadGltfMeshMeta(gltfPath, m_handler.m_projectPath, refreshedMeta)) { return false; }
    // Slot bindings survive a reimport BY NAME: the slot remains — the material is kept,
    // it is gone — the material goes away with it, a new one — createMaterialsFromGltf fills it.
    for (AssetInfo::GltfMaterial &refreshed : refreshedMeta.materials) {
        for (const AssetInfo::GltfMaterial &previous : meta.materials) {
            if (previous.name == refreshed.name) {
                refreshed.materialAssetId = previous.materialAssetId;
                break;
            }
        }
    }
    info.settings = refreshedMeta;
    m_handler.savePmeta(assetId);
    return true;
}

// The cooked file of a texture (.Panda/Textures/<path>.ptex) is derived from the source image
// and from the settings that change its bytes: `compressed` (BC7 with its mips, or RGBA8) and
// `srgb` (the mips of a compressed color texture are filtered in linear light; linear data that
// is not compressed and has only its red channel is stored as R8 — keepRedChannelOnly). It is
// cooked again when the source is another file than the one it was made from, when the file is of
// another version of the format and when it is not what the settings ask for. "Another file" is
// told by the time: a cooked file carries the modification time of its source
// (AssetImporterBase::stampCookedTexture), and a source of any other time — newer, or an older
// copy put back with the date it had — is cooked again. A file cooked before that rule has no
// such time: it is fresh while it is newer than its source, and gets the time then.
bool AssetImportPipeline::ensureTextureIsCooked(
    const path_t &sourceRelPath, const AssetInfo::TextureSettings &settings, bool forceRecook
) {
    if (sourceRelPath.empty()) { return false; }
    const path_t cookedPath = m_handler.m_projectPath / AssetImporterBase::getCookedTextureAssetPath(sourceRelPath);
    const path_t sourcePath = m_handler.m_projectPath / sourceRelPath;
    const bool sourceExists = std::filesystem::exists(sourcePath);
    AssetImporterBase::CookedTextureInfo cooked;
    bool cookedExists = AssetImporterBase::readCookedTextureInfo(cookedPath, cooked);

    bool shouldRecook = forceRecook && sourceExists;
    if (!shouldRecook && sourceExists) {
        std::error_code error;
        const auto sourceTime = std::filesystem::last_write_time(sourcePath, error);
        const auto cookedTime = cookedExists ? std::filesystem::last_write_time(cookedPath, error) : sourceTime;
        if (!cookedExists) {
            shouldRecook = true;
        } else if (cooked.timeOfSource ? sourceTime != cookedTime : sourceTime > cookedTime) {
            shouldRecook = true;
        } else {
            // What can be compressed (an 8-bit image) is, when the settings say so. One channel
            // is for linear data: a color needs the four it came with.
            const bool isCompressed = Miren::TextureCreate::isCompressedFormat(cooked.format);
            const bool isRed = cooked.format == Miren::R8;
            const bool compressible = isCompressed || isRed || cooked.format == Miren::RGBA8;
            shouldRecook = compressible && (isCompressed != settings.compressed ||
                                            (isCompressed && cooked.srgbMips != settings.srgb) || (isRed && settings.srgb));
            if (!shouldRecook && !cooked.timeOfSource) { AssetImporterBase::stampCookedTexture(cookedPath, sourcePath); }
        }
    }

    if (shouldRecook) {
        Miren::TextureCreate create = AssetImporterBase::load2DTexture(sourcePath);
        if (!create.m_data.data) { return cookedExists; }
        if (settings.compressed && create.m_format == Miren::RGBA8) {
            Miren::TextureCreate compressed = TextureCompressor::compress(create, settings.srgb);
            if (compressed.m_data.data != nullptr) {
                create.m_data.release();
                create = compressed;
            }
        } else if (!settings.srgb) {
            keepRedChannelOnly(create);
        }
        cookedExists = AssetImporterBase::saveCookedTexture(cookedPath, create, create.isCompressed() && settings.srgb);
        create.m_data.release();
        if (cookedExists) { AssetImporterBase::stampCookedTexture(cookedPath, sourcePath); }
    }

    return cookedExists;
}

void AssetImportPipeline::importTexturesFromGltfMeta(const AssetInfo::MeshSettings &meta) {
    // Color space by role per the glTF spec: baseColor/emissive — sRGB,
    // normal/metallicRoughness/occlusion — linear data. A picture a field of the engine's own
    // part names (extras.panda) is read by its exact values.
    std::vector<path_t> srgbPaths;
    std::vector<path_t> linearPaths;
    std::vector<path_t> exactPaths;
    srgbPaths.reserve(meta.materials.size() * 2);
    linearPaths.reserve(meta.materials.size() * 3);
    for (const AssetInfo::GltfMaterial &materialMeta : meta.materials) {
        appendUniqueTexturePath(srgbPaths, materialMeta.baseColorTexturePath);
        appendUniqueTexturePath(srgbPaths, materialMeta.emissiveTexturePath);
        appendUniqueTexturePath(linearPaths, materialMeta.metallicRoughnessTexturePath);
        appendUniqueTexturePath(linearPaths, materialMeta.normalTexturePath);
        appendUniqueTexturePath(linearPaths, materialMeta.occlusionTexturePath);
        for (const AssetInfo::GltfMaterial::PandaField &field : materialMeta.pandaFields) {
            if (const path_t *picture = std::get_if<path_t>(&field.value)) { appendUniqueTexturePath(exactPaths, *picture); }
        }
    }

    // Color ones go after the data ones: a file used both as data and as color stays sRGB. The
    // exact ones go last: their settings are what makes them readable at all.
    for (const path_t &texturePath : linearPaths) {
        importTextureSourceAssetAs(m_handler.m_projectPath / texturePath, TextureUse::Data);
    }
    for (const path_t &texturePath : srgbPaths) {
        importTextureSourceAssetAs(m_handler.m_projectPath / texturePath, TextureUse::Color);
    }
    for (const path_t &texturePath : exactPaths) {
        importTextureSourceAssetAs(m_handler.m_projectPath / texturePath, TextureUse::Exact);
    }
}

AssetId AssetImportPipeline::materialOfPath(const path_t &relativePath) {
    auto registered = m_handler.m_registeredAssets.find(relativePath);
    if (registered == m_handler.m_registeredAssets.end() && std::filesystem::exists(m_handler.m_projectPath / relativePath)) {
        registerAsset(m_handler.m_projectPath / relativePath);
        registered = m_handler.m_registeredAssets.find(relativePath);
    }
    if (registered == m_handler.m_registeredAssets.end()) { return 0; }
    const auto info = m_handler.m_registry.find(registered->second);
    return info != m_handler.m_registry.end() && info->second.type == AssetType::MATERIAL ? info->first : AssetId(0);
}

void AssetImportPipeline::createMaterialsFromGltf(AssetId meshAssetId) {
    const path_t gltfRelativePath = m_handler.assetPath(meshAssetId);
    const AssetInfo::MeshSettings &meshMeta = std::get<AssetInfo::MeshSettings>(m_handler.m_registry.at(meshAssetId).settings);

    bool meshMetaChanged = false;
    for (size_t materialIndex = 0; materialIndex < meshMeta.materials.size(); ++materialIndex) {
        const AssetInfo::GltfMaterial &materialMeta = meshMeta.materials[materialIndex];
        path_t materialPath =
            AssetImporterBase::getGltfMaterialAssetPath(gltfRelativePath, materialMeta.name, materialIndex);
        AssetId materialAssetId = 0;

        auto registeredAssetIt = m_handler.m_registeredAssets.find(materialPath);
        if (registeredAssetIt != m_handler.m_registeredAssets.end()) {
            materialAssetId = registeredAssetIt->second;
            if (m_handler.m_registry.at(materialAssetId).type != AssetType::MATERIAL) {
                LOG_ERROR_EDITOR("%s is registered as an asset of another kind already.", materialPath.string().c_str());
                continue;
            }
        } else {
            AssetInfo materialInfo;
            materialInfo.id = m_handler.freshAssetId();
            materialInfo.type = AssetType::MATERIAL;
            m_handler.m_registry[materialInfo.id] = materialInfo;
            m_handler.registerPath(materialInfo.id, materialPath);
            materialAssetId = materialInfo.id;
            m_handler.savePmeta(materialAssetId);
        }

        AssetInfo materialInfo = m_handler.m_registry.at(materialAssetId);
        // A glTF material is metallic/roughness by definition: a new one is PBR. A material made
        // before keeps its shader and its values (a reimport adds only what it lacks).
        AssetId shader = BuiltinAsset::PBR_SHADER;
        AssetId existingShader = 0;
        AssetId parent = 0;
        AssetId existingParent = 0;
        MaterialData existingMaterialData;
        std::ifstream existingMaterialFile(m_handler.m_projectPath / materialPath);
        const bool madeBefore = existingMaterialFile.is_open();
        if (madeBefore) {
            MaterialDataDto existingMaterialDataDto;
            Rain::JsonDecoder jsonDecoder;
            jsonDecoder.decode(existingMaterialFile, existingMaterialDataDto);
            existingMaterialFile.close();
            AssetsMapper::toData(existingMaterialData, existingMaterialDataDto);
            shader = existingShader = existingMaterialDataDto.shader;
            parent = existingParent = existingMaterialDataDto.parent.value_or(0);
        }
        // What the file says for the engine itself (extras.panda) is the exception: the shader it
        // names and the fields it sets follow the file at every import — they are tuned in the
        // tool that wrote them, and a file written again has to arrive.
        if (materialMeta.pandaShader != 0 && materialMeta.pandaShader != shader) {
            if (AssetHandlerEditor::builtinShaderFieldTemplate(materialMeta.pandaShader) != nullptr) {
                shader = materialMeta.pandaShader;
                if (madeBefore) {
                    LOG_INFO_EDITOR("The material %s takes the shader its model names.", materialPath.string().c_str());
                }
            } else {
                LOG_WARN_EDITOR(
                    "The material %s is made for a shader this engine does not have (%llu): it keeps its own.",
                    materialPath.string().c_str(), static_cast<unsigned long long>(materialMeta.pandaShader)
                );
            }
        }
        // So does the parent it names: a .mat next to it, which the import registers when the scan
        // has not come to it yet.
        if (!materialMeta.pandaParent.empty()) {
            const AssetId named = materialOfPath(materialMeta.pandaParent);
            if (named != 0 && named != materialAssetId) {
                parent = named;
            } else {
                LOG_WARN_EDITOR(
                    "The material %s names %s as its parent, which is not a material of the project.",
                    materialPath.string().c_str(), materialMeta.pandaParent.string().c_str()
                );
            }
        }
        MaterialData materialData = buildMaterialDataFromGltf(materialMeta, m_handler.m_registeredAssets);
        if (madeBefore) { materialData = mergeMaterialDataPreservingExisting(materialData, existingMaterialData); }
        // A field a material with a parent made before does not hold is one it takes: a reimport
        // leaves it to the parent, but for what the file says for the engine (below).
        if (madeBefore && parent != 0) {
            for (MaterialField &field : materialData.inputs) {
                if (!existingMaterialData.hasField(field.name)) { field.inherited = true; }
            }
        }
        // The fields of a material are those of its shader: of a built-in one — its template, in
        // its order; of a shader of the project — the ones the material has (the import knows no
        // others, and adds none).
        if (const MaterialData *fieldsTemplate = AssetHandlerEditor::builtinShaderFieldTemplate(shader)) {
            materialData.conformTo(*fieldsTemplate);
        } else if (madeBefore) {
            materialData.conformTo(existingMaterialData);
        }
        applyEngineFields(materialData, materialMeta, m_handler.m_registeredAssets);
        // A material made before without a parent that its file now gives one takes what it has
        // as the parent has it, as when a parent is named in the editor: the copies go.
        if (madeBefore && existingParent == 0 && parent != 0) {
            MaterialAsset probe(materialData, AssetRef<ShaderAsset>(shader));
            if (probe.setParent(AssetRef<MaterialAsset>(parent))) { materialData = probe.getData(); }
        }
        // An import writes only what it changes: a material that is all of this already — as the
        // editor loads it, with the fields of its shader — stays as it is on disk and in memory
        // (a file written is a file read again, cooked again and seen by version control).
        bool changes = !madeBefore || shader != existingShader || parent != existingParent;
        if (!changes) {
            MaterialData loaded = existingMaterialData;
            if (const MaterialData *fieldsTemplate = AssetHandlerEditor::builtinShaderFieldTemplate(existingShader)) {
                loaded.conformTo(*fieldsTemplate);
            }
            changes = !sameFields(loaded, materialData, parent != 0);
        }
        if (changes && !m_handler.documents().saveMaterial(materialInfo, materialData, shader, parent)) { continue; }

        // A slot is bound only if it is still empty: a reimport does not overwrite the user's replacement.
        AssetInfo::MeshSettings &liveMeshMeta = std::get<AssetInfo::MeshSettings>(m_handler.m_registry.at(meshAssetId).settings);
        if (liveMeshMeta.materials[materialIndex].materialAssetId == 0) {
            liveMeshMeta.materials[materialIndex].materialAssetId = materialAssetId;
            meshMetaChanged = true;
        }

        m_handler.removeMissingFiles(materialAssetId);
        if (changes && m_handler.isLoaded(materialAssetId)) { m_handler.reload(materialAssetId); }
    }

    if (meshMetaChanged) { m_handler.savePmeta(meshAssetId); }
}

} // namespace Panda
