#pragma once

#include <Panda/Assets/Base/AssetInfo.hpp>
#include <Panda/Assets/Base/Path.hpp>

#include <cstdint>
#include <map>

namespace Panda {

class AssetHandlerEditor;

// Import orchestration: how a foreign file becomes a project asset. Registration of new files
// by extension (meta + sidecar), texture cooking, the GLTF pipeline (textures by sRGB role,
// .mat generation, meta rebuild on reimport), texture import settings. Lives ON TOP of
// the asset database (AssetHandlerEditor — registry/scan/loading); access is through
// handler->import(). The static conversion utilities stay in AssetImporterBase.
class AssetImportPipeline final {
public:
    using RegisterFunc = void (AssetImportPipeline::*)(const path_t &path);

    explicit AssetImportPipeline(AssetHandlerEditor &handler);

    // The extension is known: a built-in import or a file-based kind from the registry (plugins).
    bool supportsExtension(const path_t &extension) const;
    // Full import of a new file (dispatch by extension): meta, sidecar, for gltf —
    // textures and materials. The caller guarantees that the file is not registered yet.
    void registerAsset(const path_t &path);

    // Cooks the texture if necessary (missing/outdated). The cook is a property of the source, not
    // of the meta: the cooked path is derived from the location (getCookedTextureAssetPath).
    bool ensureTextureIsCooked(
        const path_t &sourceRelPath, const AssetInfo::TextureSettings &settings, bool forceRecook = false
    );
    // The import of a model follows the content of its file. The sidecar keeps the mark of the
    // content its settings and its materials were made from (MeshSettings::sourceHash), and a
    // file that says something else is imported again (importModel). The asset database asks
    // wherever it meets the file — a scan of the project, a change the disk watch told of, a
    // reload of the asset — so a model written again while nobody watched (the editor was
    // closed, the model was not loaded) arrives like one written under the eyes of the
    // editor. true — the model was imported.
    bool importModelIfChanged(AssetId id);
    // The import itself, whatever the mark says (a new model; the Reimport command): the
    // settings are read from the file anew (slot bindings survive BY NAME), the pictures it
    // names are imported by their roles, its .mat files are made or updated. false — no such
    // model, or its file cannot be read: what was imported before stays.
    bool importModel(AssetId id);

    // Texture import settings: applied immediately (no document dirty state), persisted
    // into the sidecar and reload the asset.
    void setTextureSrgb(AssetId id, bool srgb);
    void setTextureCompressed(AssetId id, bool compressed);
    void setTextureFiltering(AssetId id, Miren::TextureFiltering minFiltering, Miren::TextureFiltering magFiltering);
    void setTextureMips(AssetId id, uint32_t numMips);

private:
    // A wrapper for the extension registry: color textures are sRGB by default.
    // A separate name, not an overload — the registry stores a member-fn-pointer.
    void importTextureSourceAsset(const path_t &path);
    // Radiance .hdr (environment map): linear data, the cook is RGBA16F.
    void importHdrTextureSourceAsset(const path_t &path);
    // What a picture is imported as: a color (sRGB), a data map (linear), or data read by its
    // exact values — linear, not compressed, one level, no filtering.
    enum class TextureUse { Color, Data, Exact };
    void importTextureSourceAssetAs(const path_t &path, TextureUse use);
    void registerShaderAsset(const path_t &path);
    void registerMaterialAsset(const path_t &path);
    void registerMeshAsset(const path_t &path);
    void registerWorldAsset(const path_t &path);
    void registerPostprocessingAsset(const path_t &path);
    // A file asset without settings: id and location (world, postfx, plugin kinds).
    void registerPlainAsset(const path_t &path, AssetType type);
    // The steps of importModel. The settings of the model from its file, with the mark of its
    // content; slot bindings survive BY NAME. false — the file cannot be read.
    bool refreshMeshSettings(AssetId assetId);
    // Imports the textures of glTF materials with sRGB/linear roles per the spec, and the
    // pictures the engine's own part of a material names (extras.panda) as exact data.
    void importTexturesFromGltfMeta(const AssetInfo::MeshSettings &meta);
    // Generates/updates the .mat files for the materials of the mesh meta; EMPTY slots are bound
    // to the generated materials (user replacements are not overwritten). A material made before
    // keeps its shader and values, but for what the file says for the engine itself; one the
    // import changes nothing in is not written.
    void createMaterialsFromGltf(AssetId meshAssetId);
    // The material at a path relative to the project, registered here when the scan has not come
    // to its file yet; 0 — no file there, or not a material.
    AssetId materialOfPath(const path_t &relativePath);

    AssetHandlerEditor &m_handler;
    std::map<path_t, RegisterFunc> m_registerByExtension;
};

} // namespace Panda
