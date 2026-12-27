# Terrain

`Modules/Terrain`: a heightmap with layers of ground, grass and trees. The core does not know it. The
plants themselves — the shaders, the impostor, the seasons — are in `vegetation.md`. For users:
`PandaSDK/docs/guide/terrain.md`.

- One kind of terrain, finite: no noise, no streaming, no caves. A world of voxels is the data of a game.
- `TerrainSystem` draws it and gives the occluders and the static body. Only `TerrainPhysics` knows box3d.
  Scripts ask the data (`raycast`, `sampleSurface`), so they work without physics.
- What the engine computes for it — the splatmap, the far view — are textures made at run time
  (`AssetHandler::createRuntimeAsset`), set into fields marked `runtime`.

## The data

- **Heights are `uint16`, 1/64 m a step, from −64 to 960 m.** The step is a power of two, so brushes add no
  error. The physics gets a temporary array of floats, not a second copy.
- **Only the heights have the full grid.** The shares of the ground layers live on a grid four times
  coarser, the mask of the plants eight times (`layerShift`, `floraShift`). A path narrower than a step of
  its grid needs a finer one.
- Accessors take the coordinates of a vertex and find the node by themselves.
- `MAX_CELLS` (4096) is the one limit for resizing, writing and reading. When they once differed, a file
  was saved that could not be read. A larger land has larger cells.
- Only the current version of `.terrain` is read. There are no migrations.

## The ground

- **Four layers by shares**, 255 in sum. The splatmap is those bytes, uploaded as they are. An id of one
  layer per node would show the grid as steps.
- The shader makes the edge between two layers by their relief: the higher texel wins.
- A brush moves shares and does not build the mesh again.

## Levels of detail

`TerrainLodGrid`: chunks around the camera, then five tiers of tiles, each twice as wide.

- **An area is drawn by a tile or by its children, never by both**, and it changes only when what replaces
  it is ready. So there are no holes and nothing fights for the depth.
- **A joint is closed by skirts on both sides, drawn double-sided.** The skirt of the near mesh hangs down
  and cannot close a gap above its edge; the skirt of the far one does, and its face looks inward.
- `update()` changes the pyramid once a frame, in the pass of the scene; `collect()` only reads. A pass
  that must not change anything calls the second alone.
- A vertex is placed by its index in the whole terrain, not in its chunk: neighbors match to the bit.
- The first build is a wave in the background; a brush builds at once and locally.
- The widths of the rings are what a frame may cost, a setting of the project. Do not optimize the core of
  chunks: most draws are in the rings.

## Grass and trees

Two lists of a different nature:

- **Grass and bushes fill.** Where a plant stands is computed: a jittered grid, a hash, the weight of the
  place. Nothing is stored, except for a layer placed by points.
- **Trees are points**, planted by a brush or by rules, and stored. The height is not stored: a root stands
  on the relief.

Rules:

- **The formulas of a weight have one source**, `FloraPlacementMath.hpp`: the scattering, the far view and the
  planting of trees all call it. If they part, the change from near to far shows.
- The points name a layer by an id that never changes, and the pattern of a grass layer follows it. So the
  order of layers is free, and removing one takes its points in the same step of undo.
- **What a draw is cut by follows how thick plants stand.** Grass is thousands in a block of 16 m: a block is
  one draw. Trees are few and of many kinds: each pass gathers those in sight into one stream per kind.
  Billboards are cheap: their cells are a kilometer wide.
- What of the world of a tree works at each tree — its colliders, its emitters: `instances.md`, "Copies
  that are not entities".

**The far look of grass** belongs to each layer (`GrassGrain`). Past the distance of the blades the ground
takes the colors of what grows there.

- A field has two colors, seen from above and along the ground. `TerrainFarView` bakes both from the same
  weights as the scattering, and the shader picks by the angle.
- **Its constants were fitted by pictures** of one field with blades and without. Change the shader of the
  blades, and fit them again.
- The drying of grass is a setting of the material (`grassSeason`), off by default; the maps stay valid
  through the year.

## The editor

- The tab stands in the right dock, beside the scene its brushes work in. The form is pages one enters: the
  relief, the ground, the grass, the trees, a layer.
- **A brush lives on the page of what it edits.** A brush that is up is a session of the viewport
  (`beginViewportEditing`): Undo and Save go to the terrain, and the banner in the scene names it.
- One stroke is one step of undo.
- The component in a world has the file, the material and the physics. The land itself is the file.

## Edits of a running game

A script edits the asset in memory, the one the edited world shares. That does not make the file dirty: on
Stop the assets a game touched (`GameContext::markRuntimeMutatedAsset`) are read again from disk. What a
person edits in a form during Play is an edit like any other.

## Open items

- Building in the background all the time, with a small copy of the region per job: a teleport or a fast
  flight shows coarse ground for a third of a second.
- A budget for taking finished meshes, together with it.
- Files by regions, loaded by distance, with a moving origin. This changes the file, the editor and the
  physics.
- A stamp per region for the Occlusion Volume (`lighting.md`, "Limits").

They are done when a flight over 4 km at 100 m/s keeps the terrain under a millisecond of the main thread,
with no holes.
