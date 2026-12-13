# Vegetation: crown and grass materials, the impostor

The vegetation surface of the engine: the material templates `veg_crown` and `veg_grass` (with
their instanced variants), the vertex and texture contract they expect from a tree or grass glTF,
what an export has to look like for the importer and the terrain flora, the seasons of deciduous
foliage and the leaves it drops, and the impostor baker `FloraImposter` with its `flora_billboard` runtime (it bakes an
`InstancedModel`: an imported mesh, or the meshes of a prefab at their places). The engine knows
nothing about how plants are authored: it consumes glTF, whose materials may say which shader of
the engine they are made for. The consumers are the terrain flora (`context/terrain.md`) and the
tree and grass exports of authoring tools, which build the engine as a subproject for their
previews. Moving all of this out of the core into a vegetation module is an open item of
`context/plugins.md`.

## Crown: vertex and material contract

- **The `crown` slot** carries the foliage tile: `baseColorTexture` (sRGB; alpha is a binary
  coverage mask with a cutoff; a Castano boost by mip in the shader) plus `normalTexture` (RGB is
  the leaf normal in card space, X right / Y up / Z outward; A is a per-leaf random value for the
  wind phases). Both tiles have to be dilated onto the background (otherwise the edge blends with
  zero and the normals turn into noise). Tile lightness is normalized to ≤ 1 on the authoring
  side (`CROWN_BRIGHTNESS_GAIN` 1.28); the inverse multiplier is in `veg_crown`.
- **Vertex.** NORMAL is the normal of the crown volume (an ellipsoid), not of the card. COLOR_0
  rgb is the tint and a is the wind weight (0 at the trunk base → 1 at the tips). COLOR_1 =
  (light, id & 255, id >> 8, 1) / 255, where light is how open the card is to the sky (0..1: the
  light of the sky and of the lamps that reaches it through the crown) and id is the card (the
  sway phase). The importer maps COLOR_1.r to `Vertex::light` and g / b to
  `Vertex::id`; color sets are distinguished by `attribute->index`. Per-card UV rotation and
  mirroring are in the vertices: the impostor normal pass and the masked shadows sample UV without
  a remap.
- **Bark.** COLOR_0 rgb is a tint along the trunk and a is the wind weight; the `bark` slot is a
  plain PBR material.
- **`veg_crown`.** MATERIAL_FIELDS is the lit set plus `viewFade` (cards edge-on to the camera
  dissolve; the dither is in texels of the tile at the current mip, so the pattern is pinned to
  the foliage; `viewFadeDissolves` of `panda/coverage.hlsli`, one decision with the cutout and
  the season — `context/rendering.md`, "Includes"), `windStrength` and `windGustiness` (system fields, `context/rendering.md`),
  `canopyNormal` (0.6: the share of the volume normal in the lighting basis of a leaf; 1 lights
  the foliage as a mass), `translucency` (0.35: light through a leaf when the sun is behind it
  relative to the camera, and the light the leaves of a crown pass on), the season fields with
  the `leafMapTexture` slot ("Seasons" below), the leaf fall fields ("Leaf fall") and
  `crownDensity` ("The crown as a volume" below).
  The block is declared once, in `panda/fields/veg_crown.hlsli`, for every shader a crown
  material is bound to (`context/rendering.md`, "Field blocks"). Diffuse and specular are Cook-Torrance from metallicFactor /
  roughnessFactor along the leaf normal (the normal tile through a tangent basis lerp(card plane
  toward the camera, volume normal)); diffuse is WITHOUT 1/π (the energy convention of the world).
  The roughness of the template is 0.5, a leaf blade: at a quarter the leaves in the sun turned
  white. The normal tile is sampled at the true mip (SampleGrad with derivatives taken before the
  discard); a mip clamp undersampled the normals and made foliage flicker in motion. The ambient
  is `foliageAmbientLight` × the baked light of the card; foliage has no environment reflections. Wind: a flutter of the leaf normal in the fragment shader plus a sway
  of the whole card by id in the vertex shader (`veg_crown(_instanced).vert`), amplitude up to
  about 10 cm; the shadow depth pass does not sway cards.
- **Per-instance tint** (`instanceTint`, a hash of the world XZ of the base) is one function of
  `panda/flora.hlsli` for `veg_crown_instanced`, `veg_grass_instanced`, `flora_billboard` and
  `veg_leaf_fall`.

### The crown as a volume

The sun does not come to a leaf by the shadow map of the leaves around it: a crown is lit as a
volume of leaves (`panda/foliage.hlsli`), the same for its mesh and for its billboard, at every
distance.

- **The shape** is the box of the foliage taken as a ball round about the vertical (one radius
  for both horizontal axes, so a tree turned about its trunk keeps it). For a mesh it is the box
  of the drawn mesh — `meshBoxCenter` / `meshBoxHalf` of `PANDA_DRAW`, which every draw of a mesh
  carries (`context/rendering.md`); a crown is its own primitive, so its box is the box of the
  leaves. For a model as a whole it is `FloraCrown::of(InstancedModel)`: the box of the parts
  drawn with the crown shader (a model with none: the upper two thirds of its box) — what the
  billboard of the tree and the Occlusion Volume take.
- **The sun at a leaf** is `exp(−crownDensity × way)`, where the way is the length, towards the
  sun, inside the core of the ball: the leaves that take the light fill 0.65 of its radius
  (`CROWN_CORE`). The cards of a crown reach well past their leaves, so the box is larger than
  the foliage, and the shoots that stand out of the mass are the lit shell of the crown: they get
  the whole sun, the depth under them goes dark — the look of a crown, which neither a shadow map
  of cards (noise near, nothing far) nor an even ball gives.
- **The light passed on**: what the leaves on the way scatter forward lights a leaf whichever way
  it is turned — `translucency × (exp(−0.6 · d) − exp(−d)) × phase`, d the optical depth, the
  phase an even share with a lobe towards the eye that looks at the sun through the crown. It is
  small — a few percent of the sun from the lit side, up to a quarter for an eye that looks at
  the sun through the crown: the far side of a crown is lit by the sky.
- **The rest of the world** — the neighbors, the land — shades the crown as one thing: the
  cascade and the Occlusion Volume are read where the way to the sun leaves the crown (the ball
  1.75 times larger, which holds the whole box, and half a meter more), one tap as before. The
  tree's own shadow is never in that tap.
- **`crownDensity`** (1/m, 0.5 in the template) is a look, not a count: a crown of cards has
  several times fewer leaves than the tree it stands for (the leaf area of generated trees gives
  0.1–0.3), and it is lit as that tree is. 0 — the crown is no volume, and so is a mesh without a
  box: the leaves shade one another by the shadow map at the leaf, and the baked light of the
  card multiplies the sun as well.
- **The baked light** of a card (`Vertex::light`) multiplies the ambient and the lamps; in a
  volume the sun has its own way through the leaves.
- The cost is within the noise of a frame (≤ 0.1 ms at 2154 × 804 on a forest edge, against the
  shadow map at the leaf): one more read of the Occlusion Volume and a few square roots.

## Grass: `veg_grass`

A tuft of intersecting billboards with a user PNG: a cutout of the texture (MASK with a cutoff,
doubleSided) × a material root → tip gradient by height fraction. COLOR_0.a is the wind weight, 0
at the root → 1 at the tip, which is also the height by construction; the gradient lives in the
material, not in the vertices, so the authoring tool and the editor turn the same controls and
COLOR_0.rgb stays baked into the glTF for external viewers only. The vertex shader is
`default_lit.vert` plus the scene wind (the card bends by the wind weight, the roots are pinned
to the ground); view fade dissolves cards edge-on to the camera, the same function as in `veg_crown`. The
template is the lit set with MASK and doubleSided plus the grass fields at the end. The terrain
flora draws grass meshes as mat4 instances and lets the tufts dissolve per tuft in the shader
(`grassFade`), without prefix thinning (`context/terrain.md`). The block is declared once, in
`panda/fields/veg_grass.hlsli`.

## Seasons

A deciduous crown lives by the year of the world: its leaves open in spring, turn into one of two
autumn colors and fall, every leaf at its own time, until the wood alone is left; the next spring
they open again. An evergreen (the default of the template) does not change.

- **The year** is a phase in 0..1: 0 — spring begins, 0.25 — summer, 0.5 — autumn, 0.75 — winter.
  It belongs to the world: the main `SeasonComponent` (`year`; a world without one stays in
  summer) is applied by `WorldView::render` through `SceneSeason::apply`, which publishes the
  system material field `seasonPhase` (`context/rendering.md`, "System material fields"). An
  application without a world applies its own.
- **The leaf map** (`leafMapTexture`) is laid out as the foliage tile: r is the id of the leaf a
  texel belongs to (1..255; ids repeat across a tile — a leaf is told from its neighbors, not
  counted), 0 is wood, which no season touches. It is exact data: imported linear, uncompressed,
  one level, no filtering (and cooked as one channel, `context/rendering.md`); the shader reads
  it with `Load`. A material without a map binds white: a whole card is one leaf, so a tree of
  plain cutout cards sheds them card by card.
- **The fields** of the crown material (`panda/fields/veg_crown.hlsli`; a time is a phase of the
  year, a length a share of it): `seasonal` (1 — the leaves live by the year), `seasonLeafOutStart`
  / `seasonLeafOutEnd` (the first and the last leaf open), `seasonTurnStart` / `seasonTurnEnd`
  (the first and the last leaf begin to turn), `seasonTurnLength` (how long one leaf takes from
  green to its autumn color), `seasonColorA` / `seasonColorB` with `seasonColorBShare` (a leaf
  draws one of the two colors, B with that share), `seasonHoldA` / `seasonHoldB` (how long a
  turned leaf of each color holds on before it falls) with `seasonHoldSpread` (0 — a color falls
  at once, 1 — from at once to twice as long), `seasonTreeSpread` (how far the years of two trees
  may be apart: a tree is early or late by the lot of the place it stands at, so a grove does not
  turn in step).
- **One function**, `leafSeason` of `panda/season.hlsli`, for every pass that draws a crown:
  the color (`veg_crown.frag`), the shadow (`veg_crown_shadow.frag`) and the normal pass of the
  impostor bake. A leaf draws its lots from its id and the id of its card (`Vertex::id`), so the
  same leaf of the tile lives its own life on every card. Near, a pixel is one texel of the map:
  a leaf is there or it is not. Far, a pixel is several leaves and the wood between them, and the
  filtered color and alpha hold them all: four texels of the footprint (at the mip the pixel
  sees) say which share is still on the tree — it scales the alpha — and how far the filtered
  color goes to the wood under the fallen leaves. In summer (every leaf open, none turning) the
  function returns before it reads anything.
- **Shadows.** The crown shader has a shadow variant (`ShaderAsset::setShadowVariant`:
  `veg_crown_shadow`, with an instanced one for the flora): the caster is cut by the same alpha
  and the same season, so a bare crown casts the shadow of its wood. A material whose shader has
  no shadow variant is cast by the built-in masked depth pass, as before.
- **Billboards.** An impostor atlas is a picture of the crown at one time of the year:
  `FloraImposter` bakes it again when the look changes — summer and the bare crown are one look
  each, between them the year goes in 64 steps — into spare targets, and the billboards keep the
  atlas they have until the new one is whole. The bake mutes `seasonTreeSpread` (as it mutes the
  wind): the billboards of a species share the mean year, while the meshes near the camera each
  have their own.
- **Limits.** A leaf that falls is drawn on its way down ("Leaf fall"), not on the ground. The
  Occlusion Volume does not know the season (a bare forest still dims the light as a leafed
  one). Editing the season fields of a material does not bake its atlas again until the look
  changes.

## Leaf fall

The leaves a crown drops are drawn on their way down: `FloraLeafFall`, a pass of its own over the
crown material (`veg_leaf_fall`, which declares the block of the crown — `context/rendering.md`,
"Field blocks"), by the year of the crown and in the colors its leaves turned into.

- **Nothing is simulated.** A falling leaf is a blade of a small mesh per crown
  (`FloraLeafFall(FloraCrown)`): the places in the crown the leaves of one tree are born at —
  through the ball of the crown, not lower than a meter above the origin, three per square meter
  of the ground the crown of the model covers (16..512). It is drawn as instances of the trees,
  with the stream the trees themselves stand by: one draw per species, in the scene pass only (a
  leaf in the air casts no shadow and is not picked). Where a leaf is, is a function of the time,
  the tree and the blade in the vertex shader: a blade falls again and again — each time from
  its place turned anew about the vertical of the crown, at the steady speed of a leaf (0.9–1.5
  m/s), rocking on two swings and rolling or spinning, carried downwind by the scene wind (20 m
  at most) — and goes on under the origin of its tree, where the land hides it as the ground
  really is, on a slope as on the level.
- **As thick as the crown sheds.** On each fall a blade carries a leaf or stays empty, by
  `seasonShedding` of `panda/season.hlsli`: the density of the time a leaf falls, from the very
  lots of `seasonLeafYear` (the turn even over its stretch, the hold even about the one of its
  color), over its bound. So the fall begins with the first leaf that leaves the crown, is
  thickest when the crown sheds fastest and ends with the last; a falling leaf takes color B by
  the share of those among the leaves that fall then. The year is the year of the tree
  (`seasonTreeYear`), the tint the tint of the tree.
- **The fields** of the crown material: `seasonFallDensity` — how many leaves are in the air over
  a square meter of the ground under the crown when it sheds fastest (1; 0 — none; the blades of
  a crown spread wider on a tree drawn larger, so a large one may show fewer than asked);
  `seasonLeafSize` — the length of a falling leaf (m, 0.08; the authoring tool writes the
  physical leaf of the species).
- **Free when off.** `falling()` tells from the material and the year of the frame whether any
  leaf may be in the air — never for an evergreen or a density of 0, nor outside the time the
  crown sheds — and nothing is drawn then. A leaf is drawn while it is a pixel or two of the
  picture: up to 500 times its length from the camera, going out one by one over the last third;
  the one who draws gathers the trees within `reach()` (that range, the crown and the drift), and
  the terrain flora takes a block with what its trees reach past it. At the peak of the fall the
  pass was within the noise of a frame on a forest edge.
- **Lit** as a leaf of the crown: the foliage ambient under the Occlusion Volume, the sun with
  the cascade at the leaf, the light through the blade from behind, the lamps. The outline is a
  pointed blade on a stalk, folded along the midrib, seen from both sides.
- **Consumers**: the terrain flora (the trees near the camera, `context/terrain.md`) and the
  preview of an authoring tool. A lone mesh entity with a crown material drops none.
- **Limits.** The outline is the same for every species. The rate takes a hold spread past 1 as
  1, and a leaf that holds on into the spring falls in it by its own time, while the crown drops
  it when the new leaf opens.

## What an export has to look like

1. `.gltf` plus an external `.bin` plus PNG, one folder per plant (the engine does not read
   `.glb`). The file is standard glTF — any viewer draws it as cutout PBR — and a material may add,
   in its `extras`, a `panda` object for the engine: the shader it is made for and the fields of
   that shader (`PandaSDK/docs/assets.md`, "glTF import"). A crown names `59` (Vegetation Crown)
   with `viewFade`, `canopyNormal`, `translucency`, `seasonal` and, when seasonal, the season
   fields (the leaf fall ones among them) and `leafMapTexture` — the file of the leaf map next to
   the glTF; grass names `62`
   (Vegetation Grass) with its gradient.
2. Triangles with indices only; attributes POSITION, NORMAL, TEXCOORD_0, COLOR_0, COLOR_1.
3. Leaves: alphaMode = MASK with alphaCutoff, doubleSided; the importer carries them into `.mat`.
4. Material names are stable (`bark`, `crown`, `grass`): the name is the mesh slot, it survives a
   reimport and keeps overrides. A folder has one `<name>.mat` per name, shared by the models in
   it — so variations share a material only while they share its pictures: a variation whose
   foliage atlas is its own names its crown `crown_<i>`.
5. The origin is where the plant stands: the flora puts the origin on the relief and turns the
   plant about the vertical through it, a billboard is framed about the same vertical. What the
   model has below its origin is in the ground (the flare of a trunk, roots).
6. Variations `<name>_0..N.gltf` (by seed); a LOD `<name>_0_lod1.gltf` goes into the flora slot
   lodMesh1 (automatic thresholds 50 / 75 / 100%).
7. Collision is not exported: a `CapsuleCollider3D` is set up by hand (scattered flora has no
   physics).

There is no setup in the editor: the import gives a material the shader its file names and the
fields the file sets, and does so again whenever the file is written again — under the eyes of
the editor or while it was closed (`context/architecture.md`, "Editor: reload from disk"; what
the file does not name stays the user's). A plant from a tool that writes no `panda` object is imported as PBR; its `crown`
material is switched to "Vegetation Crown" and its `grass` to "Vegetation Grass" by hand, once
(the fields take the defaults of the template). Per-leaf normals, view fade, wind and seasons are
properties of the shader; outside Panda the tree is static cutout foliage.

## Impostor: a mesh on a texture

- **Bake** (`FloraImposter`): 8 views around Y, atlases of 512 per tile. Color is `veg_crown`
  under ambient 1 → albedo × 1.28 × vertex light (premultiplied by coverage, RGBA16F, mips 0..4).
  The normal is the normal of EVERY leaf in the same basis (`flora_imposter_normal_crown` is a
  copy of the `veg_crown` branch; keep them in sync). Wind, viewFade, the season spread between
  trees and the translucency are muted for the bake: the light from behind a leaf is the
  runtime's to add, baked in it made the billboards a third lighter than the meshes. The cache key is the mesh and the set of materials
  (editing material fields does not rebake the atlas); a seasonal crown is baked again when its
  look of the year changes ("Seasons").
- **Runtime** (`flora_billboard`): the same Cook-Torrance (metallic and roughness of the species'
  crown → surfaceParams), the same instance tint, the Occlusion Volume at the fragment point
  shifted by one cell along the normal of the crown ball (as the mesh does along the crown
  normal), and the same crown volume as the mesh: `crownCenter` / `crownShape` are the
  `FloraCrown` of the model. `FloraImposter::View::applyTo` makes the billboard material the
  billboard of a species (atlases, frame, surface, crown); the one who draws adds where the camera
  is and where the billboards fade.
  A billboard has no depth, so where in the crown the leaf of a pixel is, is a matter of chance
  the picture itself tells (`crownSunSeen`): the coarsest mip of the atlas says how solid the
  picture is around the pixel — at the face of the ball where it is solid, anywhere down the
  line of sight where the sky shows through — and the sun is the mean at three depths of equal
  chance. A thin crown against the sun glows as its mesh does; what the ball does not cover (the
  trunk under the crown) stays on the plane of the quad and is shaded by the ball over it. The
  shadows of the neighbors are read where the way to the sun leaves the crown, so the plane of
  the billboard and the plane of its own shadow never meet.
  **The cut keeps the coverage**: the alpha of the atlas is the share of the pixel the foliage
  covers, and the threshold is a lot of the texel of the atlas at the mip of the pixel (a cell is
  about a screen pixel, pinned to the picture), so a pixel is there as often as the picture says
  — a fixed threshold filled thin foliage in, and the billboard stood denser than its mesh. The
  same lots cross-dissolve neighboring views at sector borders (25% of a sector) and, the
  threshold raised with the distance, take the billboard apart at the end of the impostor zone.
  The quad faces the camera.
- **Limits**: the top view (the roof of the crown on the mesh is lighter than the side of the
  billboard) needs an octahedral impostor; billboards have no wind.

## Open items

- The leaves on the ground under a shedding crown: the share fallen by the year (the integral of
  `seasonShedding`) over the ground the crown covers. The outline of the leaf of the species for
  the falling ones. Falling leaves of a lone mesh entity.
- The season in the Occlusion Volume.
- The cards of a crown are far larger than their leaves: on generated trees of baked branches a
  twentieth of the card area is foliage. The fill is spent on texels that are cut out, and the
  box of the crown mesh is half again as large as the foliage — the reason the crown volume
  takes a core of the box. Cards cut to their leaves belong to the tool that makes the tree.
- The young color of a leaf that has just opened; a script API for the season of a world.
- Hierarchical wind: bending of the trunk and branches (the SpeedTree scheme); today there is leaf
  flutter and card sway.
- Forest performance: cast far cascades with billboards; a crown LOD1 (stronger shade thinning,
  fewer cards) in terrain flora. Card overdraw is the main cost of foliage.
- Rejected, do not propose again: color depth for the impostor.
