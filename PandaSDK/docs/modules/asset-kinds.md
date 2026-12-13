# Asset kinds

An asset kind is a kind of file the project registry knows: how it is recognized, where it
lives, how it is loaded into an `Asset` object and written back. The core kinds (textures,
shaders, materials, meshes, worlds, postprocessing) have a cook step and handlers of their own;
a module kind is a file of one format that the editor and the runtime read the same way, and
the export puts into the game as it is.

## The asset class

```cpp
class TerrainAsset : public Asset {
public:
    explicit TerrainAsset(
        TerrainData data, FloraSettings flora = {}, FloraPoints trees = {}, FloraPoints grassPoints = {}
    );
    …
#ifdef PND_EDITOR
    bool isChanged() const override { return m_changed; }   // the "unsaved" dot of the tab
    void setChanged(bool changed) override { m_changed = changed; }
#endif
};
```

An `Asset` is an in-memory object owned by the asset handler and referenced by `AssetRef<T>`
(the id; `get()` resolves it, `isValid()` tells whether it is loaded). The constructor takes
the kind id: `Asset(Terrain::ASSET_TYPE)`. Under `PND_EDITOR` the asset is a document — the
editor sets `setChanged(true)` on edits and `false` on save; an asset without an editor keeps
the defaults.

An asset created in code without a file (a system map, a procedural mesh) is
`AssetHandler::createRuntimeAsset<T>(args…)`: an id outside the project space, no registry
entry; the owner must hold the returned `AssetRef`, or the next cleanup frees it.

## The registration

```cpp
AssetKind kind;
kind.name = "terrain";              // the kind string of the editor: pickers, D&D payloads, AssetKindUi
kind.type = Terrain::ASSET_TYPE;    // the numeric id persisted in .pmeta and the runtime registry
kind.displayName = "Terrain";
kind.folder = "Terrains";           // the default folder in the project and in the export
kind.extensions = {".terrain"};     // an extension names one kind
kind.load = loadTerrain;            // Asset *(Foundation::AllocatorI *, const path_t &): nullptr — unreadable
kind.placeholder = placeholderTerrain; // Asset *(Foundation::AllocatorI *): shown instead of an unreadable file
kind.save = saveTerrain;            // bool (Asset &, const path_t &): the document to the file
kind.encodeReferences = encodeTerrainReferences; // void (const path_t &, Rain::Encoder &): the assets the file names
extensions.assetKinds.add(kind);
```

- `load` allocates with the handler's allocator: `F_NEW(allocator, TerrainAsset)(…)`.
  It is called by the editor when the project is scanned or the asset is first used, and by
  the runtime from the copy of the file in the game. **It opens the file through `GameFiles`**
  (`Panda/Runtime/GameFiles.hpp`: `open` for a stream, `read` for the whole file), not through
  `std::ifstream`: in a game the file is an entry of the pack, and a loader that goes to the
  file system finds nothing there.
- `encodeReferences` is for a kind whose file names other assets (the flora of a terrain names
  models and materials). It reads the file and encodes what holds the ids — a DTO, or the ids
  one by one — into the encoder it is given. An exported game carries only what it reaches
  through references: a kind that names assets and has no hook loses them in the game. A kind
  whose file names nothing leaves it `nullptr`.
- `placeholder` keeps a broken reference usable (a flat terrain, an empty mesh); the editor
  shows the asset as missing.
- `save` is called by the document model when the user saves the tab; a kind without `save`
  is read-only.
- An extension names one kind: the kind of a file is known without opening it. Two formats
  that would share an extension are two extensions.
- `fileBased()` is `load != nullptr`; the core kinds are not file based from the registry's
  point of view.

## Ids

`type` is a number written into every `.pmeta` sidecar and into the runtime registry: it
never changes. A new kind takes `AssetKind::idOf(name)`, a stable hash of the name outside
the range of the built-in ids (below 256); the terrain keeps the historical small
number 9 because projects already carry it. Two kinds with the same id or the same
name are a registration error (asserted).

## In the editor

The file appears in the Content Browser with the generic icon until the editor part registers
its look: `AssetKindUi {kind, icon, color, createEditor, dock}` gives the icon and the color of
the kind in the browser and on tabs, the form of the asset tab (`AssetEditor`) and the dock the
tab opens in; an
`AssetCreator {title, create(directory)}` adds a "New …" entry that writes an empty file of
the kind. Edits of the asset go as commands into the document's undo stack
(`EditorHost::assetUndoStack(id)`), which the Save of the tab writes with `save`. See
[The editor part](editor-part.md).

An asset the simulation mutates through a script table (the terrain's `setHeights`) is
reported with `GameContext::markRuntimeMutatedAsset(id)`: Stop in the editor reloads it from
the file, so a Play session leaves no trace in the project.

## In the runtime and the export

The export puts the file of a kind as it is into the pack of the game, under the `folder` of
the kind, and the runtime loads it with the same `load` (through `GameFiles`, above). Only the
assets the game reaches are there ([Exporting a game](../export.md)). A kind that needs a
different runtime form (a baked, compressed or stripped variant) does the conversion inside
`load` by platform, or keeps two formats inside one file: there is no cook step for module
kinds.
