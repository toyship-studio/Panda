# Terrain

A heightmap terrain with flora. Terrain is an engine module in
`Modules/Terrain` (static libraries `PandaTerrain` and `PandaTerrainEditor`); the engine core
does not know it. See `context/plugins.md` for the module mechanism.

## Map

```
Modules/Terrain              engine module: data, meshers, LOD grid, brushes, flora, raycast /
                             sampleSurface, contributions to the engine registries (TerrainExtensions)
    TerrainAsset             the .terrain file: TerrainData (heights, the shares of the ground
                             layers, the flora mask), the vegetation settings and the points of
                             the plants that stand at points (trees, grass placed by points)
    TerrainLodGrid           passive LOD pyramid (details below)
    FloraSettings, FloraPoints, TerrainTreeScatter, TerrainFlora, TerrainFarView
                             vegetation of the terrain (see "Vegetation")
    TerrainPhysics           bridge to box3d through the Physics module (module.json dependency;
                             World::findContext<Physics3D>, the system runs after "physics"):
                             a b3_heightShape; terrain is always static; the
                             component has a physicsEnabled flag; the system owns its bodies
                             (the WorldSystem lifecycle hooks): it releases them at stop and when
                             the terrain entity leaves a running simulation (destroyed, or deleted
                             in the editor), creates the body again when the deletion is undone
                             and rebuilds it when the entity or anything above it is moved
    TerrainScriptApi         script host table "terrain": raycast / sampleSurface (they work on the
                             data, without physics) plus batched edits and region reads
                             (terraforming from the game)
Modules/Terrain/shaders      terrain and grass shaders (baked with the default shaders); the grass
                             noise, shader and material are created by Terrain::Resources
Modules/Terrain/sdk          Bamboo/TerrainAPI.hpp and its implementation against the host table
Modules/Terrain/editor       editor part (PandaEditorKit): the component section is wiring only
                             (asset, material, physics); the landscape is edited in the asset
                             editor tab (TerrainEditorForm, pages one enters, in the right dock):
                             a paint-flow brush (TerrainTool, a viewport tool, strength × dt along
                             the way of the cursor), a halo by sampleSurface, one stroke = one
                             undo command in the DOCUMENT stack
Panda/Renderer/FloraImposter billboard baker; it lives in the core because authoring tools outside
                             the module set use it too (`context/vegetation.md`)
```

Key decisions:

- One kind of terrain, the heightmap: one component (`terrainComponent`) and one asset kind
  (`terrain`, `Terrain::ASSET_TYPE{9}` in the `assetKinds` registry). A world of cells with
  caves and overhangs is a game's own data and mesh, not a terrain.
- A finite flat terrain without noise generation or streaming (resize = crop / pad).
- The material is a default one (`Terrain::Resources::material`) and can be replaced.
- Only `TerrainPhysics` knows box3d (through the Physics module); the editor does not.
- The core does not know terrain: submission, occluders and static bodies are the terrain
  `WorldSystem` (`TerrainSystem`); the asset's `render()` draws the whole terrain frame itself.
  A mesh with its own vertex layout (`Terrain::Resources::vertexLayout` in the `meshLayouts`
  registry) is drawn in IDS and SHADOW_DEPTH with the terrain programs; flora goes through the
  generic `submitInstanced`.
- What stands at a point of a mesh layer or a tree layer is an `InstancedModel` (the core): an
  imported mesh, or — a tree layer with a `world` — the meshes of that world, each at its place
  under the root; a block keeps a stream of matrices per place. What else of the world of a tree
  works on copies — its colliders, its emitters — the terrain places as copies of it
  (`TerrainCopies`: the trees of a layer in groups of 64 × 64 m; an edit of the trees or of the
  relief places the groups of its cells again; `context/instances.md`, "Copies that are not
  entities").

**Runtime textures are ordinary `AssetRef<TextureAsset>`** created with
`AssetHandler::createRuntimeAsset` (ids from 0xF0000000; the owner holds the reference; content
updates happen under the same asset: `TextureAsset::create / update / updateRegion`). A material
field is marked `MaterialField::runtime` (not serialized, hidden in the inspector) and fed through
`setRuntimeField`. The splatmap, the far view maps of the grass, impostor atlases and the
occlusion and shadow atlases live this way. A texture made with mips gets them again after an
update of a part of it with `TextureAsset::generateMips`.

## How it works

- **The ground is four layers by shares** (weights, as in UE and Unity). `TerrainData::layers`
  holds `LAYER_COUNT` bytes per node of the layer grid, 255 in sum, and the splatmap is those
  bytes as they are: an RGBA8 texture with mips, no bake and no copy; an edit uploads its
  rectangle. The shader samples it per pixel at any LOD and makes the edge between two layers
  sharp by their relief (a height blend: where layers meet, the one whose texel stands higher
  takes the pixel within a narrow band; where the texture has no relief left — far away — the
  plain shares return). The fractions are what places an edge between two nodes: a soft brush
  leaves a smooth outline and the shader a crisp line along it; one layer id per node would show
  the grid as steps. The Paint brush moves shares — the painted layer takes
  `strength × dt × falloff` of what the others hold — and does not remesh the geometry. The
  vertex is the thin `TerrainVertex {pos, normal, splatUV}` (32 bytes); the tile UV comes from
  the local position. Shaders: `terrain.*` (the splat), `ids_terrain.vert` and
  `shadow_depth_terrain.vert` for the thin vertex.
- **LOD is a tile pyramid** around the camera: a core of full chunk columns, then 5 tiers of
  tiles spanning {2, 4, 8, 16, 32} columns
  (grid step = span, which gives a constant angular error; the last tier runs to the map edge or
  to drawDistance). Settings: what a frame may cost, the project's —
  `GameContext::getProjectSettings().get<TerrainLodSettings>()`, the `"terrain"` section of
  `.Panda/project.json`, Project Settings → TERRAIN (LOD1 / LOD2, Ring 2/3/4 Width, Draw
  Distance). A tier switches by
  a hierarchical traversal ONLY when the replacement is ready (the parent or all children, never
  both, so there is no z-fight and no holes).
- **Skirts** close the joints. A skirt (`TerrainMesherLod::SKIRT_DEPTH`, 3 m down) exists on BOTH
  sides of any joint (tiles and core chunks) and is drawn DOUBLE-SIDED. Both conditions are
  required and each closes its own half of the T-junctions: the edge of the detailed side follows
  every vertex, the edge of the coarse side is a straight segment through the node, and a skirt
  hangs only downward, so the hole above the edge of the near mesh can be closed only by the skirt
  of the FAR mesh. A skirt face looks inside its own mesh, so with `MIREN_STATE_CULL_FACE` a
  single-sided skirt of the far mesh is culled; that produced hairline gaps of 1–2 px at seams.
- **Building.** The first build is a background wave (PandaAsync; a snapshot mesher owns a copy of
  the data; results are accepted by version). Brush edits remesh synchronously and locally. Meshes
  belong to the asset (`unique_ptr<RuntimeMesh>`, outside the registry); empty ones create no
  buffers.
- **Brushes** are paint-flow functions of `TerrainBrush` over the data, applied for a share of
  time at a place: `applyTick` (the relief: Raise / Flatten / Smooth), `applyPaint` (the shares
  of the ground layers), `applyFloraPaint` (a channel of the flora mask); each returns the range
  of vertices it touched. Who draws a stroke applies them along the way of the cursor, not only
  where a frame found it. The points of the vegetation are edited through the asset
  ("Vegetation").

## Data layout

As in Unity and Unreal, only heights need the full resolution; everything else lives on its own
coarser grids.

- **Heights are `uint16`** with a fixed quantum `HEIGHT_QUANTUM = 1/64 m` and an offset
  `HEIGHT_BIAS = 64 m` (range −64..+960 m, step 1.56 cm). The quantum is a power of two, so the
  conversion is exact and brush edits do not accumulate error. Physics needs `float*`: box3d reads
  the array ONLY when the heightfield is created, so heights are expanded into a temporary buffer
  instead of keeping a second copy of the relief.
- **The layer shares and the flora mask live on their own grids**, `layerShift` / `floraShift`
  (a log2 reduction relative to the vertex grid, defaults 1/4 and 1/8; written to the asset, no
  UI yet). This is the analog of Control / Detail Resolution in Unity, and it, not bit depth,
  gives the main saving. A map is read bilinearly, so the step of its grid is the least width of
  what can be painted in it: a path narrower than the step wants a smaller `layerShift`.
- **The splatmap is the layer grid.** The vertex UV is computed by `TerrainData::splatUV`, the
  SINGLE point for both meshers: if they diverge, layers shift at LOD joints.
- The accessors (`heightAt`, `layerSharesAt`, `floraMaskAt`) take VERTEX coordinates and map
  them to the right node themselves, so the script API, undo commands and meshers do not know
  the layout. What grows by the soil reads the shares between the nodes
  (`FloraPlacementMath::soilShareAt`), as the shader does.

Memory for 4 km: 9.7 MB RAM plus 1.4 MB VRAM of the splatmap (2048 at 2 m), or 39 MB plus 5.6 MB
with a 1 m grid; the far view of the grass adds up to 16.8 MB VRAM while a grass layer is on
("Vegetation"). A new terrain is created with `cellSize 2`.

## Grid size limit

`TerrainData::MAX_CELLS` (4096) is the ONE source for
`resize`, writing and validation on read. They must not diverge: when the write path did not know
the limit, a resize to 4096 with a read limit of 2048 silently saved an asset that later failed to
load, and after a restart the terrain and flora disappeared entirely. Resize now clamps with an
error in the editor log. The price of 4096²: about 39 MB RAM (heights on the vertex grid, the
shares and the mask on theirs) and about 6 MB VRAM for the splatmap. Make a larger map by
increasing `cellSize`, not the number of cells.

## Vegetation (`FloraSettings`, `FloraPoints`, `TerrainFlora`, `TerrainFarView`)

Two lists of a DIFFERENT nature (`Terrain/FloraSettings.hpp`, part of `.terrain`; `FloraList`
names a list):

| | Grass and bushes: `GrassLayer` | Trees: `TreeLayer` |
|---|---|---|
| Positions | the layer FILL: deterministic scattering (`scatterGrass`: jittered grid plus hash, probability = placement weight), never stored — or, with `placement` Points, the points of the layer in the grass list of the asset | POINTS `FloraPoint {x, z, yaw, scale, layer}` in the tree list (`FloraPoints`, stored in `.terrain`); the height is not stored, the root is placed on the relief when a block is built |
| Placement | `placement`: Procedural (soil, height, noise patches: `noiseCoverage` is the share of the ground the patches take — `noisePatchThreshold`) / Painted (a channel of the terrain RGBA mask) / Combined (rules plus brush, neutral 128) / Points (the Grass brush plants and erases the plants themselves); slope applies to the fills | the Trees brush (planting with a minimum step, erasing) and one-off planting by rules, `TerrainTreeScatter::scatter(TreeScatterRules)`; the rules are not stored in the asset |
| Kind | `kind`: Tuft (built-in blades of the colors of the layer's `grain`) / Mesh (mat4 instances: exported grass tufts, flowers, bushes; `spacing` ≥ 0.2 m, `castShadows`) | a world, or a mesh plus an override material; `imposter`, `canopyDensity` (Occlusion Volume), `scaleMin/Max` (the spread of NEW points) |
| Distance | drawn up to the grass distance; beyond it the layer goes on as its far look on the ground (below) | a billboard with a baked atlas up to the ceiling of the impostor zone |
| Rendering | a static stream of instances per block: a block is one draw of the layer | the trees of a layer in sight of a pass as one stream made for the frame: a draw per mesh of a kind of tree |

- `GrassLayer::id` and `TreeLayer::id` are stable (the editor issues max + 1, never 0): the
  points refer to them, the scattering pattern of a grass layer goes by its id (`grassSeed`), and
  the order of the layers is free. Deleting a layer removes its points in the same undo command
  (`EditTerrainFloraCommand` carries them).
- `FloraPoints`: cells of `CELL_SIZE` 16 m = one flora block (`TerrainFlora::BLOCK_SIZE`), so a
  block is built by reading one cell; `anyWithin` implements the minimum step of the brush and of
  planting; `flatten()` gives a stable order for writing. The asset keeps the two stores behind
  one API by `FloraList`: `plantPoint` / `erasePoints` (a brush tick rebuilds only the covered
  blocks) → `commitPointEdits` once per stroke (what is derived from the points as a whole: the
  crown version for the Occlusion Volume); `applyPointEdit(removed, added)` for commands and mass
  planting; `resize` cuts the points beyond the new border. A layer keeps its points whatever
  its placement is.
- The placement weight formulas have a SINGLE source,
  `Modules/Terrain/engine/src/Panda/Terrain/FloraPlacementMath.hpp` (hash, value noise,
  `soilShareAt` = the share of a soil layer between the nodes of the layer grid, read as the
  shader reads the splatmap; `soilEdge` = the line the plants stop at, the one the shader draws
  the edge of the layer by; `noisePatchWeightAt`; `grassWeightAt`). Grass scattering, the bake
  of the far view and tree planting all call them: if they drift apart, the near/far transition
  comes apart.
- **The far look of grass is a property of each grass layer**: `GrassLayer::grain` (`GrassGrain`:
  `root` / `tip` / `extra` colors, `extraShare`, `coverage` — the share of the ground the layer
  takes where it grows in full, `brightness` — an albedo multiplier in linear light). The blades
  of a Tuft layer are of the same colors. Beyond the grass distance the ground takes the colors
  of the layers that grow there; the ground between the plants is the ground texture itself —
  a layer has no soil color. `TerrainFarView` bakes three RGBA8 maps with mips on a grid twice
  as fine as the layer grid (at most `MAX_SIZE` texels along an axis), from the same weights the
  scattering reads, so the far look ends where the plants do:
  - `above` — A: the share of the ground the grass takes; RGB: its mean color seen from above;
  - `side` — RGB: the same grass seen along the ground;
  - `extra` — A: the share taken by the blades of the extra colors; RGB: their color.

  The colors are the ones a field of blades has by the formula of the blade shader (`grass.frag`):
  a look from above goes deep between the blades to their dark stems, a look along the ground
  meets their tops — the field has two colors, and `terrain.frag` picks between them by the
  angle of the look to the surface. Where several layers grow, the taller stands over the
  shorter: a layer takes of the ground what the taller ones left. The colors are multiplied by
  the shares, so the maps filter into the color mass of the distance by themselves; where a grain
  (`GRAIN_METERS`) is larger than a pixel — a look from above, not far — the shader makes grains
  of `above` and `extra`. The large color patches of the field (`GrassPatches`, read by the
  blades in terrain local space) are baked into the colors of the Tuft layers. A change of the
  layers bakes the whole maps on a worker from a copy of the data; a brush edit bakes the texels
  it touched, a few times a second, and nothing of the pictures is kept on the CPU. With no
  enabled grass layer there are no maps, and while the first bake is in flight the fade stays
  beyond the horizon. The constants that match the far look to the blades
  (`HEIGHT_FROM_ABOVE`, `HEIGHT_FROM_SIDE` of the bake, `SIDE_VIEW` of the shader) were fitted by
  measuring pictures of the same field with the grass drawn and with its far look, from 1.7 to
  70 m above the ground: change the blade shader — fit them again.
- **Distant field detail** is optional. The terrain material's `farGrassContrast` (0 by default,
  up to 1) adds variation at the scale of tufts and groups of tufts, between the grains and
  the large color patches. Both scales are fixed in world meters and fade as a pixel covers
  more ground. Only the grass contribution takes the contrast.
- **Seasonal grass** is opt-in on the terrain material. The four values of `grassSeason`
  are the start and end of green-up and the start and end of drying, in the year of
  `SceneSeason`. The two intervals must have positive lengths and be in order without
  overlap. The default of four zeros disables the effect. `dryGrassColor` sets the dormant
  color and its alpha the maximum blend. `TerrainAsset` evaluates the smooth transitions
  and passes the blend to the field in `farFade.w` and to the plants in
  `grassSeasonTint.a` (`vegetation.md`). The ground showing between blades takes the
  tint in proportion to the coverage in `farAbove.a`. The maps stay valid across seasons.
- Distances are project settings of the terrain contribution: what a frame may cost, the same
  for every terrain of the game — `GameContext::getProjectSettings().get<FloraDistances>()` (the
  `settings` registry, the `"flora"` section of `.Panda/project.json`: `grass`,
  `grassDissolve`, `tree`, `imposter`; Project Settings → FLORA). `grass` 80 m is for grass and bushes
  (Tuft thins from 45%: tufts leave one by one, each shrinks into its root over 15% of the zone
  before its threshold; this is also the end of the cross-fade into the far look), `grassDissolve`
  0 is the end of the per-tuft dissolve of grass meshes (0 = grass), `tree` 80 m is for tree
  meshes (the layer billboard beyond), `imposter` 4000 m is the ceiling of the impostor zone.
- **What a draw is cut by follows how thick the plants stand.** A draw costs the same whatever it
  holds, so a stream of instances should hold many. Grass is thousands of plants per 16 m block:
  a block keeps a static stream per layer and is one draw of it — the block is the chunk, and
  baking its plants into one mesh would only multiply the memory of the same single draw. Trees
  are a few per block and of many kinds — a stream per block and kind would be a draw per tree —
  so a block keeps where its trees stand, and a pass (the scene, each shadow cascade) gathers
  the trees of a layer in its reach and frustum into ONE stream in the transient buffer of the
  frame: a draw per mesh of a kind of tree, whatever the number of blocks; the culling stays by
  blocks, each taken with what its plants reach past it (their width). Billboards are quads — thousands of them cost the GPU nothing — so their cells are
  large: 1024 m superblocks (`SUPER_BLOCK_SIZE`) up to `imposterRange()` = min(map diagonal,
  `FloraDistances::imposter`), as large as a rebuild after an edit of their trees allows;
  billboards dissolve at 0.8..1.0 of the radius. Shadows are cast by trees, their billboards and
  Mesh grass layers with `castShadows`. A forest of fourteen kinds, 28 thousand trees on 4 km²,
  seen from inside: 448 draws a frame against 3235 with a stream per block and kind and 256 m
  superblocks.
- Versions: `m_version` (bumped by `invalidate` and by a change of the layer keys `GrassKey` /
  `TreeKey`) rebuilds blocks; a brush edit calls `invalidateRegion` (dirty blocks, no version
  bump). A change of the list composition drops blocks at once.
- `.terrain`: magic and version; the relief and its maps (heights, the layer shares — 4 bytes
  per node, the flora mask) → a JSON blob `TerrainFloraDto {grass[], trees[]}` → the two lists
  of points, the trees then the grass, each `uint32 count` + `FloraPoint[count]` (a 20-byte
  POD). ONLY the current version (`TERRAIN_VERSION`) is read: a layout change is a bump, older
  files do not open, and there are no migrations or version branches.

## Terrain editor

The form of the asset tab is `TerrainAssetEditor` (the Kit `assetKinds` registry, one instance per
tab), in `Modules/Terrain/editor/src/Panda/TerrainEditor/TerrainEditorForm`. The tab of a terrain
opens in the right dock (`AssetKindUi::dock`): the form stands next to the Scene its brushes work
in.

- **The form is pages one enters** (`TerrainPage`; the place is `TerrainEditorState` of the tab,
  not saved — a tab opens at the first page): Terrain → Relief · Ground · Grass & Bushes → a layer
  · Trees → a layer. The first page is four rows (`FormPageRow`) that say what the terrain holds.
  A list page is a row per layer — its name, how it is placed and how many plants it has, the
  switch that draws it — and `Add Layer…`. The page of a layer holds everything of that layer:
  its name and model, its placement, its brush, its far look (grass), `Delete Layer`. The path
  over a page (`makeFormPath`) leads back. A layer that is gone (an undo, a reload) leaves the
  form at its list (`settlePage`).
- **A brush lives on the page of what it edits** — Relief (the heights), Ground (the shares of the
  ground layers), a grass layer that is painted or planted, a tree layer — as the section BRUSH.
  Its first row, "Use in Scene", takes the brush up and puts it down; the rows under it (mode,
  radius, strength) are there either way. There is one brush for the editor: `TerrainTool`,
  `TerrainToolKind` (None / Sculpt / Paint / Grass / Trees) — `TerrainBrushSettings` is the
  canonical state, the form edits it and calls `settingsChanged`; `radius` is shared, the rest is
  per tool, the layer a Grass or a Trees brush edits is named by its id.
- **A brush that is up is a viewport session of the host** (`beginViewportEditing` with the
  document and a title that says what the left button does: "Sculpting — land.terrain",
  "Planting Oak 1 — land.terrain"): Undo and Save in the viewport go to the document; Stop of the
  banner and closing the tab put the brush down (`TerrainTool::release`). The form puts down a
  brush that does not fit the page it shows (`bindBrush`, at every build): leaving the page, a
  deleted layer, a placement that needs no brush. Hiding the dock or bringing another tab forward
  leaves the brush up — the banner in the Scene says so.
- One stroke is one undo command of the document: the delta of removed and planted points for a
  brush that plants (`EditTerrainPointsCommand`; the form counts the plants again when the stroke
  ends), the region of the heights, of the layer shares or of the flora mask for the others.
- Document edits go through `TerrainDocumentOps` (commands into `editorHost().assetUndoStack`;
  resize, import and mask re-encoding clear the stack).
- One-off operations with parameters are modal dialogs in `TerrainDialogs` (Add Layer with
  template cards, Resize, Import Heightmap, Scatter Trees); the form has only their buttons.
- Theme-tinted outline icons of the rows and the template cards come from `makeIcon` by the names
  `terrain-ground`, `flora-tuft`, `flora-grass-mesh`, `flora-bush`, `flora-tree`, `flora-rock`
  (`Modules/Terrain/editor/resources/terrain-icons/<name>.png`; the folder is registered in
  `iconFolders`). The masks are 128x128 PNGs for 30px rows and 64px cards at 2x.
- The section of the Terrain component in the inspector of a world says what the WORLD says of
  the terrain — the asset, the material, the physics. The land is the file: a double click on the
  field opens it, as it does for every asset field.

## Policy: runtime mutations of assets

The game mutates the SHARED asset in memory (the playing world shares `AssetRef` with the editing
world). Side effects of simulation do not survive Stop: runtime edits do NOT set the dirty flag
(dirty belongs to editor tools only); mutations through the script API are tracked point by point
(`GameContext::markRuntimeMutatedAsset`), and on Stop the affected assets are reloaded from disk
(`reload(id)`) and the document undo stack is cleared. Edits the user makes in forms during Play
are document edits: they are not tracked and survive Stop. There are deliberately NO world
snapshots in `EditorLayer`.

## Open-world performance

For a finite map of 2–4 km the performance is sufficient. This section records the details of
`TerrainLodGrid` and what remains.

### Pyramid update versus pass collection

`TerrainLodGrid::update()` performs all slot mutation (the background wave, budgeted build-up,
release). It depends ONLY on the camera position, so it is called once per frame, on the scene
pass. `collect()` is a const traversal of the ready pyramid with the frustum of ITS pass. A pass
that must not mutate simply does not call `update()`.

### Push and release (reference for `TerrainLodGrid`)

- **Zones** (`computeLodZones`): rect[0] is the chunk core (LOD1 + 10 m), rect[1] the frame of
  tier 1 (LOD2), rect[2..4] add Ring N Width columns, rect[5] is the map edge or DrawDistance.
  Borders are aligned to the span of the outer tier and nested, so "mixed" tiles do not exist.
- **Build-up** (budget: 8 chunks plus 16 tiles per frame): chunks in the visible part of the
  core; tiles in the whole resident zone REGARDLESS of visibility ([carve..keep], keep = draw + 4
  columns, carve = inner frame − max(span, 4)), so a camera turn finds them ready. A brush edit
  bumps the versions of the chunk and of the tiles of all tiers above it; the stale mesh is drawn
  until the rebuild.
- **Push** (`pushArea`, from tier 5 down): the zone sets the wanted tier; descent to children
  happens only if EVERY child covers its sub-area (`canCover`, recursively). An area is drawn
  either by the element or by its children, never both. Frustum and DrawDistance are tested at
  every level (subtrees are culled); the vertical AABB extent is the actual min / max of the
  heights.
- **Release**: outside the core or outside [carve..keep]. A child is not released while the active
  parent is not built (`parentHolds`), otherwise the fallback has nothing to cover the area with.
  The sweep walks an index of built slots (`m_builtSlots[tier]`, swap-erase), not the map, so its
  cost depends on the resident neighborhood, not on the terrain area.
- **Level joints**: skirts on both sides. A chunk-to-chunk joint is watertight without skirts: the
  position is computed from the GLOBAL vertex index (`vertexX * cellSize`), so shared vertices of
  neighbors match bit for bit. Computing from a local chunk origin would open hairline gaps with a
  non-integer `cellSize`.
- **Trade-offs**: detail may lag by the build-up frames (instead of holes); transition frames have
  up to 4× the submits locally; a teleport into an unprepared area gives a hole until the first
  builds; 3 m skirts do not close the joint of large tiers on relief steeper than about 3 m per
  step.

### What not to do

- Do not touch frame quantization, hysteresis or prefetch; they are correct.
- Do not add procedural generation or infinity; it is against the design.
- Do not "optimize the core": the 150–250 scene draw calls are AFTER frustum culling, and the near
  chunks do not dominate them. For a 4 km map with a 1 m cell and no culling there are 469 submits
  in total: core 144, t1 64, t2 75, **t3 171**, t4 15. The number of tiles in a ring is about
  8·R·W/span², so a ring that is wide in columns at a small span outweighs the core. Hence the
  ring defaults 4/16/32 instead of 8/32/64 (−27% submits, 469 → 343). Narrowing further is
  useless: on a 4 km map the rings run into the edge.

## Open items

- **Asynchronous steady-state build-up**: generalize the bulk build into a permanent pipeline,
  with dirty slots of the keep zones going to `Application::getScheduler()` under a per-frame
  limit and results accepted by version. The key point is a small copy of the region per job (a
  chunk is about 34×34 floats, a tier 5 tile about 130×130) instead of a shared map snapshot, so a
  brush edit does not invalidate unrelated builds. Today the steady-state remesh is synchronous: a
  teleport or a fast flight gives 0.3–0.5 s of degraded quality and spikes of 1–1.5 ms per frame.
- **A budget for installing meshes**: limit the acceptance of finished results (memcpy plus a
  Miren command) to 4–8 per frame. Do it together with the previous item.
- **Data streaming** (a separate phase): regional `.terrain` files (about 256² cells), loading by
  radius with hysteresis in a PandaAsync job; the terrain asset becomes a composite of regions
  (this changes serialization, editing, saving and physics). In parallel, origin rebasing (float
  jitters beyond 4 km from the origin).
- Readiness criterion for the items above: a camera flight across a 4 × 4 km map at about 100 m/s
  keeps the main thread stably under 1 ms for terrain, GPU triangles are bounded by a constant
  (not by the map area), and there are no holes.
- A regional stamp for the Occlusion Volume so that a tree edit rebakes only the touched chunks
  (see `context/lighting.md`).
