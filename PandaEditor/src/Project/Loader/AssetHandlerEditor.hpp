#pragma once

#include <Panda/Assets/Base/Path.hpp>
#include <Panda/Assets/Base/AssetInfo.hpp>
#include <Panda/Assets/PostprocessingAsset.hpp>
#include <Rain/Coders/JsonDecoder.hpp>
#include <Rain/Coders/JsonEncoder.hpp>
#include "Project/Documents/AssetDocuments.hpp"
#include "Project/Documents/FileDocument.hpp"
#include "Project/Import/AssetImportPipeline.hpp"

#include <Panda/Assets/Base/AssetHandler.hpp>
#include <Panda/Assets/Base/AssetRef.hpp>
#include <Panda/Instances/Instances.hpp>
#include <Panda/Renderer/MaterialData.hpp>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Panda {

class AssetHandlerEditor;

// The project asset registry. The truth is decentralized across files: EVERY asset has a sidecar
// X.<ext>.pmeta (JSON AssetInfo: id + meta), the data is in the asset file. The registry lives only
// in memory and is built by scanning the project tree on open (a file without a sidecar is a new
// asset, a sidecar without a file is garbage). The id travels together with the file: moves in
// Finder do not break references; a copy of the pair gets a fresh id on scan.
class AssetHandlerEditor final : public AssetHandler {
public:
    AssetHandlerEditor();
    // The handler of the editor (the engine keeps it by its own interface, GameContext); nullptr —
    // before the editor has made it.
    static AssetHandlerEditor *current();
    void registerAsset(const path_t &path);
    bool canImport(const path_t &path);
    // The asset in memory is read from its file again (the unsaved edits of its document are
    // gone). A model whose file says something new is imported first.
    void reload(AssetId id);
    // The Reimport command: the import of a model is made again whatever its file says (the
    // fields the file sets for the engine go back to its values), then the asset is read again.
    void reimport(AssetId id);
    // A world changed — its file was written by the editor or changed on disk, an Apply put a
    // difference into it — or is gone: it is read again, and so is every world that holds it,
    // and their instances in the open worlds (setInstanceWorlds) follow, each keeping what it
    // differs in (Instances::worldChanged). `forced` — the Apply Forced that changed it.
    void worldChanged(AssetId id, const Instances::Applied *forced = nullptr);
    // The worlds the editor holds open: where the instances of a changed world are. `followed` is
    // told of each world whose instances were brought to it.
    void setInstanceWorlds(std::function<std::vector<World *>()> worlds, std::function<void(World &)> followed) {
        m_instanceWorlds = std::move(worlds);
        m_instancesFollowed = std::move(followed);
    }
    // Whether the game would look through a camera in the world of the asset: its file holds a
    // main camera, or a world it places has one (a placed world gives its camera to a world
    // that has none). What tells a world of its own from a part of other worlds in the lists of
    // the editor. It is what the files say (Instances::summarize), not what a loaded world has:
    // the text of a file is read once and kept until the file gets another time.
    bool worldHasMainCamera(AssetId id);
    // A world file may say something new — the editor wrote it, it changed on disk: a list that
    // shows worlds looks at them again when the number has grown.
    void worldFilesChanged() {
        ++m_worldFilesVersion;
    }
    uint64_t worldFilesVersion() const {
        return m_worldFilesVersion;
    }
    // The project shaders compile for the shader features of the project: a changed set recompiles
    // the loaded ones in place (the same reload as after an edit of the source).
    void reloadLoadedShaders();
    AssetInfo getInfo(AssetId id);
    void updateInfo(AssetId assetId, const AssetInfo &assetInfo);
    void openProject(const path_t &path);
    void closeProject();
    // The assets of a project are the files of its Assets folder: the registry is built from that
    // tree and the Content Browser shows it. What lies elsewhere in the project — the scripts, the
    // Export project and what it builds, the pictures of a README — is no asset and gets no sidecar.
    static constexpr const char *ASSETS_FOLDER = "Assets";
    path_t assetsPath() const {
        return m_projectPath / ASSETS_FOLDER;
    }
    // Rescans the Assets folder (Reload, and the disk watch when the tree changed): new files
    // become assets, the ids of existing ones are stable (they live in the sidecars) — loaded
    // assets and tabs are not broken.
    void rescanProject();
    // Editor state of an asset outside the registry (context/editor-documents.md, "Assets on
    // disk"): the file as the editor last read or wrote it (load/save) and whether it is open in a
    // tab. The in-memory dirty state lives in the document (documents()) and is aggregated into the
    // editorMeta() snapshot — a single answer point per asset.
    struct AssetEditorMeta {
        DiskStamp disk;
        bool openedInTab = false;
        bool changedInMemory = false;
    };
    AssetEditorMeta editorMeta(AssetId id);
    void noteAssetDiskSync(AssetId id); // the asset file has just been read/written by the editor
    // The file of a loaded asset is not the one the asset in memory was read from. A shader is
    // more than its asset file (the fragment stage and the includes are files of their own), so
    // it is also compared by the text its sources expand to.
    bool isAssetChangedOnDisk(AssetId id);
    // What a change on disk of a path under the Assets folder (a real path) is to the registry —
    // the disk watch asks (App/DiskWatch.hpp): nothing — the editor wrote the sidecar itself, or
    // the file came and went; the content of a file — of a known asset, or of one the registry
    // does not keep (an include of a shader): the documents see it by its time; news of the tree
    // — an asset is gone, or a folder, a sidecar or a file the project imports has come:
    // rescanProject reads it.
    enum class DiskChange { None, Content, Tree };
    DiskChange classifyDiskChange(const path_t &path);
    // The import of a model follows the content of its file (AssetImportPipeline::
    // importModelIfChanged). The models that are not loaded are followed here: one whose file
    // has another time than when it was last compared is compared by its content, and imported
    // again when it says something new. A scan ends with it (a model written while the editor
    // was closed), and so does every synchronization with the disk that does not scan (a model
    // nobody uses, written under the eyes of the editor). A loaded model is a document: the
    // walk over the documents takes the change of its file, and reload imports. true — a model
    // was imported (its materials and pictures may be new assets).
    bool importChangedModels();
    // The loaded assets of the project (the static resources of the engine have no file of the
    // project). Their file documents are made by FileDocuments; an asset nobody loaded is read
    // fresh on its next use and has nothing in memory to save or reload.
    std::vector<AssetId> loadedProjectAssets() const;
    // An asset tab opened or closed. While its tab is open the asset stays loaded, used by the
    // world or not: what the tab edits lives in memory until Save.
    void setAssetOpenedInTab(AssetId id, bool opened);
    const path_t &getProjectPath();
    const std::map<AssetId, AssetInfo> &getRegistry();
    // The asset source is a property of the REGISTRATION (filled in by the scan from the sidecar
    // location): file + sub-path for future containers (glb). Empty — the asset is not registered.
    AssetFileReference assetSource(AssetId id) const;
    // Shortcut: the path of the source file (needed by most consumers).
    path_t assetPath(AssetId id) const {
        return assetSource(id).path;
    }
    // The file of a world asset, with the folder of the project. Empty — there is no such asset
    // or it is not a world: the log says which.
    path_t worldFilePath(AssetId id);
    // The file of an asset that opens in a tab of the center — a world — with the folder of the
    // project. Empty — the asset is not one.
    path_t documentFilePath(AssetId id);
    std::string getAssetName(AssetId id); // the file name of the asset
    // Total size of the asset's files in the project (bytes; 0 — no files). Shown in the inspector;
    // in the future the size in the runtime Asset Package (cooked form) will stand next to it.
    uint64_t assetSizeOnDisk(AssetId id);
    // false — the asset's files are incomplete/broken (a shader without its frag pair, an uncookable
    // texture, a file deleted externally in the middle of a session — until the next scan). Export gate +
    // the Missing column.
    bool assetFilesExist(AssetId id);
    void removeAsset(AssetId id);
    // The document layer (dirty state/Save/undo/factories) is a separate role ON TOP of the database.
    AssetDocuments &documents() {
        return m_documents;
    }
    // Import orchestration (registration of new files, cooking, the gltf pipeline, import settings).
    AssetImportPipeline &import() {
        return m_import;
    }
    // Moves a file of Assets to another path in it — renames it, when the folder is the same: an
    // asset with the files of its pair (a shader) and its sidecar, a file of no asset as it is, or a
    // folder with everything in it. The ids stay (they live in the sidecars), so whatever
    // references an asset by id holds; the registry follows, and the files derived from the old
    // paths (cooked textures, compiled shaders) go — they are made again. A model whose file names
    // files beside it (.gltf + .bin) moves with its folder only. false — `error` says why, and
    // nothing is left half moved.
    bool movePath(const path_t &from, const path_t &to, std::string *error);
    // The name of a file of an asset and its extension: a shader source keeps its compound one
    // ("water" + ".vert.hlsl"), any other file its last one ("bark" + ".png").
    static std::pair<std::string, std::string> splitName(const std::string &fileName);
    // Field template of a built-in shader (inputs of the default material) or null for project shaders.
    static MaterialData *builtinShaderFieldTemplate(AssetId shaderId);

    UUID getAssetId(path_t path) override;
    std::unordered_set<path_t> getAssetPaths(AssetId id) override;
    bool hasAsset(AssetId id) const override;
    bool readTexturePixelsRGBA8(
        AssetId id, uint32_t *width, uint32_t *height, std::vector<unsigned char> &pixels
    ) override;
    bool readMeshData(AssetId id, std::vector<ImportedMeshData> &meshes) override;
    int getLoadedAssetsCount();

private:
    friend class AssetDocuments;      // layers of one pair: the registry/loaded assets/sidecars are
    friend class AssetImportPipeline; // accessible through friend, the public API does not bloat

    void registerPath(AssetId id, const path_t &relativePath); // both maps: id→path and path→id
    // Shader pair: frag is derived from vert by the *vert.hlsl -> *frag.hlsl convention.
    bool ensureShaderSourceFilesExist(AssetId id, const path_t &vertexRelPath, bool logErrors = true);
    // --- .pmeta sidecars (PandaSDK/docs/reference/assets.md) ---
    void scanProject(); // builds the registry by walking the Assets folder: sidecars + newcomers + orphans
    // Adopts an asset by its sidecar: the meta paths are normalized to the actual location of the file
    // (the pair may have moved), an id conflict (a copy of the pair) gets a fresh id.
    void adoptPmeta(const path_t &dataPath);
    void savePmeta(AssetId id); // writes the asset's sidecar (individually, instead of a shared registry)
    AssetId freshAssetId() const; // a random id that is free in the registry (0 is excluded)
    void markMissingFiles(AssetId id);
    void removeMissingFiles(AssetId id);
    // Compares the file of a model with the mark of its import, and imports the model when the
    // file says something new (true); remembers the time of the file it compared.
    bool followModelFile(AssetId id);

    Asset *loadInternal(AssetId id, bool forcedReload = false) override;
    // The loaded materials on a shader read again take its fields (its sources or the features of
    // the project changed): a field added to its block is theirs at once, one taken out leaves.
    void conformMaterialsOf(AssetId shader);

    path_t m_projectPath;
    std::function<std::vector<World *>()> m_instanceWorlds;
    std::function<void(World &)> m_instancesFollowed;
    AssetDocuments m_documents;     // document layer (composition; reaches the database through friend)
    AssetImportPipeline m_import;   // import orchestration (composition, like documents)
    Rain::JsonEncoder m_jsonEncoder;
    Rain::JsonDecoder m_jsonDecoder;
    std::map<AssetId, AssetInfo> m_registry;
    std::unordered_map<AssetId, AssetEditorMeta> m_editorMeta;
    // The sidecars the editor wrote, by their real paths, with the time each got.
    std::unordered_map<path_t, std::filesystem::file_time_type> m_ownSidecars;
    // The file of a model as it was when its content was last compared with the mark of the
    // import (followModelFile).
    std::unordered_map<AssetId, DiskStamp> m_modelFiles;
    // What the file of a world said when it was last read (worldHasMainCamera).
    struct WorldSummary final {
        DiskStamp stamp;
        Instances::FileSummary summary;
    };
    const Instances::FileSummary &worldSummary(AssetId id);
    bool worldHasMainCamera(AssetId id, std::vector<AssetId> &seen);
    std::unordered_map<AssetId, WorldSummary> m_worldSummaries;
    uint64_t m_worldFilesVersion = 0;
    // The assets open in tabs, held: see setAssetOpenedInTab.
    std::unordered_map<AssetId, AssetRef<Asset>> m_tabReferences;
    std::unordered_map<AssetId, AssetFileReference> m_assetSources; // id → source (the path is relative)
    // Lookup of an assetId by path. Needed for the getAssetId function
    std::unordered_map<path_t, AssetId> m_registeredAssets;
    std::unordered_set<AssetId> m_missingFiles; // assets with incomplete/broken files
};

} // namespace Panda
