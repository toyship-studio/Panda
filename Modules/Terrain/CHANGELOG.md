# Changelog

## Unreleased

- A tree layer names a world for its trees: `world` of the layer, any `.world` file (it was
  `prefab`; the engine has no `.prefab` files any more — a world is placed in a world). A layer
  written with `prefab` draws its mesh until a world is chosen for it.
- The trees of a world layer are copies of the world: its colliders and its particle emitters
  work at every tree (`TerrainCopies`, through the field `copies` of the component types; the
  terrain names no kind). The trees are placed in groups of 64 × 64 m: planting, erasing and
  sculpting under them while the game runs move their colliders too, and the emitters of the
  trees play in the editor. The page of a tree layer names, under a warning, what of its world
  the trees leave out (a light, a script).
- The flora draws no falling leaves any more: the leaves a crown drops are a particle effect of a
  project — an emitter in the world of a tree, which a world layer places at every tree.
- The editor of a terrain is pages one enters instead of one long form: Relief, Ground, Grass &
  Bushes and Trees, and under the last two a page per layer with everything of that layer — its
  name and model, its placement, its far look. A brush is on the page of what it edits, under
  "Use in Scene"; the banner of the Scene names what it does ("Planting Oak 1 — land.terrain").
- The tab of a terrain opens in the right dock, next to the Scene. The button "Open Terrain
  Editor" of the Terrain component is gone: a double click on the field opens the file, as it
  does for every asset field.
- The far look of the grass is a property of each grass layer: `grain` of a layer (colors of the
  root, the tip and the extra blades, their share, the coverage, the brightness) instead of one
  palette of the terrain. Beyond the grass distance the ground takes the colors of the layers
  that grow there, where they grow — by the look from above and along the ground as a field of
  the blades has them — and between the plants it is the ground texture itself: a ground layer
  has no far color (`layer2Color`…`layer4Color` and `farGrainTexture` of the terrain material
  are gone).
- A grass layer may stand at points (`placement` Points): the Grass brush plants and erases its
  plants, as the Trees brush does trees. The asset keeps two lists of points behind one API
  (`getPoints(FloraList)`, `plantPoint`, `erasePoints`, `commitPointEdits`, `applyPointEdit`);
  `TerrainTrees` is `FloraPoints`, `TreeInstance` is `FloraPoint`. A grass layer has a stable
  `id`.
- The ground layers are shares: four bytes per node of the layer grid, 255 in sum
  (`TerrainData::layers`, `layerSharesAt`), and the splatmap is those bytes. The Paint brush is
  a soft brush that moves shares, the outline of a painted layer is smooth and the shader makes
  its edge sharp by the relief of the textures — a path no longer shows the grid as steps.
- A stroke of a brush is applied along the way of the cursor: a fast hand leaves an even trace.
- Noise Coverage of a grass layer and of the tree planting rules is the share of the ground the
  patches take: 0.15 is fifteen percent of it. It used to be a threshold of the noise, and gave
  a hundredth of the ground at 0.15 and a ninth at 0.3.
- A forest costs a draw per kind of tree, not per tree: a pass draws the trees of a layer in its
  sight as one stream, and the cells of the billboards are 1024 m. Seen from inside a forest of
  fourteen kinds: 448 draws a frame against 3235.
- `.terrain` is format version 8 (older files do not open): the layer shares, no palette in the
  vegetation settings, a `grain` and an `id` per grass layer, a second list of points.
- A plant of the flora — a tree, a grass mesh — stands on the origin of its model, as a placed
  world stands on its root; it used to stand on the bottom of the model's box, which lifted a tree
  whose branches hang lower than its trunk begins. A model whose origin is not where it stands
  is moved in its source.
- The voxel terrain is gone: a terrain is a heightmap. One component (`terrainComponent` in
  `.world`, `TerrainComponent`), one asset kind (`terrain`); `Terrain2DAsset`, `TerrainData2D`,
  `TerrainMesher2D` and `TerrainBrush2D` lost the suffix. A `.terrain` file no longer names a
  kind in its header (format version 7; older files do not open). The script table `terrain` is
  version 2: `Bamboo::TerrainAPI` has no `Kind`, `cellsY`, `setVoxels` or `getVoxels`.
- The ground and the grass take the light of the sky from the environment map of the world
  (`ambientLight` of `panda/lighting.hlsli`), as the meshes on them do: the shade of a terrain is
  no longer lit by the flat ambient alone. A world tuned with a strong flat ambient to make up
  for that wants it lowered.

## 0.2.0

- A tree layer may say what a tree is with a prefab (`prefab` of the layer; the mesh stays the
  short way to say it): every mesh the prefab draws, where it stands under the root, with the
  root on the ground — instanced by blocks and baked into the billboards of the far zone like an
  imported mesh (`Panda/Renderer/InstancedModel`). A prefab that changes is followed at once.
- The trees collide: the colliders of the prefab — of every entity of it — are shapes of the
  static body of the terrain for every tree of the layer, at its place, turn and size
  (`TerrainPhysics`, through `Physics3D::addStaticShapes`). They are made when the world starts
  to run and again where the relief changes under them; what touches a tree touches the terrain
  entity.

## 0.1.0

- Terrain extracted from the engine core as a built-in engine module (context/plugins.md, stages 0/1).
