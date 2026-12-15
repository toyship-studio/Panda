# The look of a landscape: what is ahead

The plan for the look of a landscape: an air that gives the sun its color, the sky its light and
the distance its haze, and foliage that reads as a lit mass at any distance. The target is the
forests of CryEngine and Kingdom Come: Deliverance 2. The references with readable source are the
Minecraft shader packs Photon (sixthsurge) and Bliss (X0nk, Chocapic13 lineage), studied in
October 2026 (checkouts in `~/Panda/refs/photon` and `~/Panda/refs/Bliss-Shader`). Both are "all
rights reserved": approaches are borrowed, code is not; the formulas named below are standard
(Rayleigh and Mie scattering, Henyey-Greenstein, spherical harmonics) and are written anew.

A finished stage leaves this document: a mechanism becomes a contract in `lighting.md`,
`rendering.md` or `vegetation.md`, a look becomes the content of an example project
(`vision.md`). Done so far: the sky as a material (`lighting.md`, "The sky"), with the air — a
sky, its light and the color of the sun from one model of the air, following the sun — as the
sky of the example landscape and a script of it; and the fog of a world lit by its sky and
shaded by the Occlusion Volume (`lighting.md`, "Fog").

## 1. Premise

What makes a forest of primitive voxel trees read as a realistic mass in those packs is not the
trees; it is the light and the air around them:

- **One source of light color.** The sun color is the transmittance of the atmosphere along the
  direction to the sun (white at the zenith, orange at the horizon); the ambient is the sky
  (blue). Warm light and cool shade follow from the sun elevation automatically.
- **A sky light level everywhere.** Minecraft has a sky light value per block; the packs put a
  steep curve on it so that the inside of a canopy darkens fast, and beyond the shadow map
  distance the sun is switched on only where the sky light is high. That is our Occlusion Volume
  (`lighting.md`), with one gap described below.
- **Subsurface as a floor, not an addition.** Bliss: `direct = max(sun·N·L·shadow, sun·SSS)`;
  Photon: diffuse is halved for subsurface materials and a transmittance term with a forward lobe
  is added. A leaf turned away from the sun is still lit; three faces of a leaf cube would be
  black otherwise. Foliage has no dark side, and the mass is formed by shadow and sky light, not
  by the normals of single leaves.
- **Fog is lighting.** Per step of the view ray: sun × phase(view, sun) × shadow at that point +
  sky; a height-dependent density. The same function draws the horizon of the sky, so the far
  geometry converges to the sky by construction.
- **Low-frequency color variation** of the foliage across the world (biome tint, seasons; a
  dithered noise on the LOD color against the plastic look), and a temporal resolve over
  everything.

Where the engine stands (December 2026):

- The first point is done as the sky of a project: the air of the example landscape gives the
  sky, its light and — by a script — the color of the sun, and they follow the sun; the engine
  gives the mechanism (`lighting.md`, "The sky"). The fog takes the sky of the horizon and the
  sun, and is dark where the Occlusion Volume says the light does not come — one formula per
  pixel, no ray march, so no light shafts.
- The Occlusion Volume covers the guaranteed radius (N/2 − 0.5) chunks: 448 m at a 2 m cell and a
  window of 8, while billboards go out to 4000 m. Beyond it the forest is lit flat: the ambient
  plus the sun on per-leaf normals, no mass (`lighting.md`, Occlusion Volume limit 2).
- A crown and its billboard are lit as a volume of leaves: the shoots towards the sun are lit,
  the depth of the crown is dark, its far side has the light the leaves pass on
  (`context/vegetation.md`, "The crown as a volume"). The light through a blade itself is still
  one warm hue with a lobe (`translucency × backLit × (0.3 + 0.7 · (V·−L)³)`), and the ambient of
  a leaf adds the light from behind it (`foliageAmbientLight`). Grass is lit as a field by the
  world vertical, without any transmission.
- Under a dense canopy the only light is the sky through the crowns. Nothing stands for the
  light the leaves pass on to one another, so at the exposure of a sunlit meadow the shade of a
  forest is nearly black — as a photograph of it is; a camera that walks in has to adapt (auto
  exposure with a wide range).
- The antialiasing is FXAA over the finished frame: there is no temporal resolve, and that is
  what limits the choice of volumetric techniques (stage D).

What is already at or above the target: the Occlusion Volume itself, the impostors with per-leaf
normals, lit by the same crown volume as the meshes, the three-layer scene wind, the HDR chain with a
tonemap and auto exposure, the seasons, and the authoring in the tree authoring tool.

## 2. The air: what the sky of the air does not do yet

The air is the sky of a project (`lighting.md`, "The sky"); none of these changes a lit shader.
The first four belong to such a sky — the haze over a distance also asks the fog pass of the
engine to take a volume the sky makes — and the last two are mechanisms of the engine.

- **The air between the camera and a far thing.** The fog of a world is set by hand and stands
  for the haze of the distance. A world with mountains kilometers away wants the haze of the air
  itself: the transmittance and the in-scattered light of the same model by distance and
  direction — a small volume over the view (32 × 32 × 32, Hillaire 2020) rendered when the sun
  or the camera turns, sampled by the fog pass before its own fog. It makes the far ridges blue
  and the sunset ones red without a setting.
- **The height of the eye.** The air is drawn for an eye 200 m over the ground. A flight or a
  mountain world gives its sky the height of the camera — a field its script sets, so the map is
  drawn again as the camera climbs.
- **Clouds.** A layer of clouds drawn into the sky map, lit by the sun and the sky of the same
  pass: the light of the sky follows them for free. No shadows of clouds on the ground:
  `lighting.md` rejects a sun coverage mask, and that decision stays.
- **The night.** Stars that turn with the sun, a moon with phases and its light as the light of
  the night; today the night sky is black and the night is the flat ambient of the world.
- **A bake that does not stall.** The light atlas is baked again as the sun moves (82 thousand
  pixels of 128 samples: nothing on a desktop GPU, a visible step on a slow one). Spread over
  frames — a few tiles per frame, the new atlas swapped in when whole — when a game with a day
  cycle on a phone asks for it.
- **Histogram auto exposure**: a percentile of the luminance histogram instead of the average,
  which dark foliage dominates. With a sky that goes from noon to night the exposure carries
  more of the look than it did.

## 3. Stage C: foliage as a lit mass

### C1. Subsurface

The crown and its billboard are lit as a volume of leaves already (`context/vegetation.md`, "The
crown as a volume"): the thickness of the tree's own crown towards the sun, the phase of the
light the leaves pass on, the shadows of the neighbors read where the way to the sun leaves the
crown, one model for the mesh zone and the billboard zone. What is left of the Photon model:

- Fields: `translucency` keeps its slot and becomes the subsurface amount (the layout of
  `MATERIAL_FIELDS` is append-only); `sheen` is appended (the rim of back-lit blades, strongest on
  tall grass). The `vegCrownMaterial` and `vegGrassMaterial` templates and
  `flora_imposter_normal_crown` (a copy of the crown branch) move together.
- The color of the light that came through: `exp2(−coeff(albedo) · thickness)` with
  `coeff = (1 − 0.75 · normalize(albedo)) × density / amount` (a green leaf transmits green) in
  place of the one warm hue the shaders multiply by today, and the diffuse
  `lift(N·L) × (1 − 0.5 · amount)`.
- Ambient of a subsurface material: `mix(environmentDiffuse(n), 0.5 × environmentDiffuse(up),
  amount)` × the sky visibility: the crown is lit as a translucent cloud, not by the normal of
  every leaf. A first form of it is in the shaders already — `foliageAmbientLight(normal,
  translucency)` adds the light from behind a leaf to the light on its face — and gives way to
  this one.
- The light the canopy passes on: under the crowns the sun that the leaves above transmit and
  scatter is a light of its own (green, soft, from above). A term of the Occlusion Volume — the
  sun × the transmittance of the canopy × a share — would stand for it and lift the shade of a
  forest from black. To be tried against pictures of a forest interior.
- Grass: a thin constant thickness, the sheen, the same ambient rule.
- The refinement later: the blocker depth of the shadow map as the thickness (Photon
  `blocker_search` → `sss_depth`); and screen-space contact shadows for the grass roots and the
  trunk base (Photon `ssrt.glsl`), which need the depth buffer in the lit pass.

### C2. Low-frequency color variation

`instanceTint` (one function of `panda/flora.hlsli` for `veg_crown_instanced`,
`veg_grass_instanced` and `flora_billboard`) gets two octaves of
value noise over the world XZ (about 90 m and 270 m) that shift the hue between warm and cool and
the brightness by ±10 %, with the amplitude `tintVariation` in the flora settings, plus a `tint`
color per tree layer and grass layer. The billboard atlas is per species, so the variation is a
runtime multiplier on every zone, as the per-instance jitter is today.

### C3. The far canopy map

The gap of the Occlusion Volume beyond its window (limit 2 of `lighting.md`): per terrain, a 2D map
over the terrain with a 32 m column (canopy base and top, density from the tree points of
the terrain, `FloraPoints`), and from it, per 15° sun step (the step of the volume), a PandaAsync job computes
the sky visibility and the sun transmittance at the ground and at the canopy top (a 2D sweep
towards the sun through the columns, Beer–Lambert over density × chord). Bound next to
`occlusionVolume`; `volumeOcclusion()` returns the far values outside the window and blends them
in over the fade radius, so the consumers (`lighting.hlsli`, the lit shaders, the fog) do not
change.

What C gives: no black leaves and no dark noise in a crown; a crown that is a volume with a
glowing rim against the sun; grass that is not a flat field; forests of varying hue over valleys
and slopes; a distant forest with mass, sun side and shade side up to the horizon.

Cost: C1 is shaders; C2 is small and independent of everything; C3 is the Terrain module plus the
volume.

## 4. Stage D: volumetric light

Light shafts through canopies and haze that is darker in the shade and brighter in the sun. The
fog of today knows the shade as a mass (the Occlusion Volume along the ray); the shafts need the
shadow map. Two ways, the first does not need a temporal resolve:

1. **Froxels**: a volume over the camera frustum (about 160 × 90 × 64, exponential in depth up to
   the fog end). Per froxel: the density of the fog, the sun visibility (the CSM inside the
   shadow distance, the Occlusion Volume transmittance everywhere) and the sky visibility of the
   volume; in-scattering integrated front to back into a second volume; the fog pass reads
   in-scattering and transmittance by (uv, depth) instead of the closed form, which stays beyond
   the froxel far plane. Temporal blending in froxel space is optional. A 3D render target is the
   question for Miren (3D textures are a contract already, `rendering.md`); the fallback is a 2D
   atlas of slices. `rendering.md` names fog froxels as the planned consumer of 3D textures.
2. **Per-pixel ray march** (Photon `raymarched.glsl`, Bliss `GetVolumetricFog`): 8–25 steps, the
   shadow map per step, half resolution with a bilateral upscale, dithered — it needs a temporal
   resolve, which the engine does not have (jittered projection, motion vectors, a history
   buffer: a separate architectural piece). The refinement for sharp shafts, after it.

What it gives: crepuscular rays through crowns and at sunrise, fog that is dark inside a forest and
glowing at its edge, the "misty waterways" look. Last.

## 5. More to borrow from Photon

Ranked by value for a landscape; each names the stage it attaches to or "later":

1. **The sun as an area light in the specular** (`specular_lighting.glsl`, the Horizon Zero Dawn
   approximation of N·H for a spherical light): wide, soft highlights on leaves and water instead
   of pinpoints, cheap. Stage C, in `brdf.hlsli`.
2. **The sky reflection with the haze on it** (`get_sky_reflection`: the fog applied to the
   reflected ray): reflections of distant things match the fog. With the air over a distance, in
   `default_pbr`.
3. **`ambient_sss` from the AO pass**: how open the surroundings of a point are drives the strength
   of the subsurface and of the ambient of foliage. Comes with GTAO (`lighting.md` names it as the
   contact counterpart of the Occlusion Volume), together with a bent normal; then the irradiance
   tile may become spherical harmonics convolved with the visibility cone
   (`sh_evaluate_irradiance`).
4. **The color pipeline** (`c19_color_grading`): grading in HDR before the tonemap and in LDR
   after it, a vignette, the "bloomy fog" (the fog transmittance drives the bloom mix, so haze
   glows), the Purkinje shift at night (`purkinje_shift.glsl`). The 3D LUT of `rendering.md` is
   the carrier.
5. **Hammon diffuse and the exact dielectric Fresnel** (`bsdf.glsl`): roughness-aware diffuse for
   `default_pbr`. Later.
6. **Variable penumbra shadows** (`pcss.glsl`, the blocker search sizing the filter) for solid
   geometry and terrain; vegetation keeps its single tap (`lighting.md` rejects the tent PCF on
   foliage, and a penumbra would cost the same). Later.
7. **A weather state** (`weather/core.glsl`: temperature, humidity and wind as slow random walks,
   biome-weighted; `weather/fog.glsl`: the fog coefficients from it): the "varying scene". For us
   a world component that drives the haze of the air, the fog density and `SceneWind::strength`.
   Later.
8. **Plants bending away from the player** (`vertex/displacement.glsl`, `player_displacement`):
   a cheap touch for grass. With the character mover; later.
9. **TAAU** (`c3_taau_prep`, `c4_taa_exposure`: temporal upscaling with YCoCg clipping) when a
   temporal resolve is done: the way to render foliage at a lower resolution without losing its
   edges.
10. **Rain puddles and wetness by porosity** (`rain_puddles.glsl`, the `porosity` of
    `material.glsl`): with the weather state. Later.

## 6. Not planned

- Volumetric clouds, the cloud shadow map and the crepuscular rays through it (`clouds/*`,
  `cloud_shadows.glsl`, `crepuscular_rays.glsl`): `lighting.md` rejects a sun coverage mask
  (clouds and their shadows). Photon makes much of the "mass" look with them; the decision is
  recorded there and is not reopened by this plan.
- The voxel flood-fill light (`lpv/*`), the directional lightmaps, the edge highlight, the
  Distant Horizons and Voxy support: Minecraft-specific.
- Depth of field and motion blur: camera effects, not the landscape.

## 7. Order and verification

C (C2 at any time) → the air over a distance, when a world has one → D. Each stage ends with a
contract in the subsystem documents. Verification is by building (the editor, `PandaSmoke`, the
SDK package when a template or a shader include changes) and by looking, in a world with a
meadow and a forest, at several heights of the sun: the zenith, 30°, 10°, the horizon, the night
— in the open, at the edge of the forest and under its crowns.
