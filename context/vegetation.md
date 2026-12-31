# Vegetation

The crown and grass materials, the seasons, and the impostor of a distant tree. The engine knows nothing of
how plants are made: it reads glTF, whose materials name the shaders. The terrain places the plants
(`terrain.md`). For users: `PandaSDK/docs/reference/gltf.md`.

The shaders here are to leave the engine for the files of a project: `handover.md`, "Vegetation belongs
to a project".

## Crown and grass

`veg_crown` and `veg_grass`, with their instanced, particle and shadow variants. Their fields are declared
once, in `panda/fields/`.

- **A crown is cards**, lit as a mass. The normal of a vertex is that of the crown, not of the card;
  `canopyNormal` mixes it with the normal of the leaf.
- What the vertices carry: the tint and the weight of the wind (0 at the root, 1 at the tip) in `COLOR_0`; how
  open the card is to the sky and its number in `COLOR_1`.
- The foliage tile has the coverage in alpha and the random number of a leaf in the alpha of the normal map.
  Both tiles must be spread under the cut edge, or it blends with black.
- The normal tile is read at the true mip. A clamped mip made leaves flicker in motion.
- Grass takes its gradient from the material, not from the vertices, so a tool and the editor turn the same
  controls.
- `tintGrass` is one function for the blades, the meshes and the far field. It keeps the mean, so a field
  dries alike at every distance.
- The tint of a plant goes by its place (`instanceTint` of `panda/flora.hlsli`), one function for the mesh
  and the billboard.

### The crown as a volume

A crown is not lit by a shadow map of its own leaves: near, that is noise, and far, nothing. It is a ball of
leaves (`panda/foliage.hlsli`), the same for the mesh and the billboard.

- **The sun at a leaf is `exp(−crownDensity × way)`**, the way to the sun inside the core of the ball. The
  shoots outside the core get the whole sun, and the depth is dark.
- The leaves pass some light on: a crown against the sun glows.
- **The rest of the world shades it as one thing.** The shadow map and the Occlusion Volume are read where the
  way to the sun leaves the crown, so the tree never shades itself there.
- `crownDensity` is a look, not a count of leaves. At 0, or for a mesh without a box, the leaves shade by the
  shadow map.
- The box comes with every draw (`PANDA_DRAW`); for a whole model it is `FloraCrown::of`.

## Seasons

- **The year is a phase of the world**: 0 is the start of spring, 0.25 summer, 0.5 autumn, 0.75 winter. The
  main `SeasonComponent` sets it; a world without one stays in summer.
- **One function, `leafSeason`**, for the color, the shadow and the bake of the impostor. Each leaf draws its
  own time by its number on the tile (`leafMapTexture`) and the number of its card.
- The leaf map is exact data: linear, not compressed, one level, read with `Load`. Without one a whole card is
  a leaf.
- Far away a pixel is many leaves: four texels say what share is still on the tree, and it scales the alpha.
- `seasonShedding` says how fast a crown sheds now. **The engine draws no falling leaf**: a particle shader of
  a project asks this of the crown material (`particles.md`, "An effect is the content of a project").

## What an export has to look like

- `.gltf` with its `.bin` and PNG files, a folder per plant. Any viewer shows it. A `panda` object in the
  `extras` of a material names the shader and its fields.
- The look is written once per species, in a `crown.mat` the crowns name as their parent.
- Names of materials are stable (`bark`, `crown`, `grass`): the name is the slot, and overrides hold to it.
- The origin is where the plant stands. What is below it is in the ground.
- Variations are `<name>_0 … N.gltf`. Collision is not exported.

## The impostor

`FloraImposter` bakes a model from eight sides into an atlas, a view a frame; `flora_billboard` draws it.

- The normal of every leaf is baked, by a copy of the crown shader (`flora_imposter_normal_crown`): keep the
  two in step.
- The bake mutes the wind, the spread of seasons and the light through leaves: the runtime adds them.
- **The cut keeps the coverage.** The threshold is random per texel, so a pixel is there as often as the
  picture says. A fixed threshold made a billboard denser than its mesh.
- A billboard has no depth, so how deep a leaf is comes from how solid the picture is around it.
- A seasonal crown is baked again as the year goes, in 64 steps, into spare targets; the old atlas stays until
  the new one is whole.

## Open items

- Leaves on the ground; the season in the Occlusion Volume; the color of a leaf just opened.
- Wind that bends the trunk and the branches; billboards have none.
- The roof of a crown seen from above is darker on a billboard: it needs an octahedral impostor.
- The cost of a forest: far shadows cast by billboards, a lighter crown in the middle distance. Cards are
  much larger than their leaves, so most of the fill is cut away; that belongs to the tool that makes the
  tree.
- Rejected: depth in the color of an impostor.
