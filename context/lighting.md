# Lighting

The sun and its shadows, the lamps, the two kinds of ambient occlusion, the fog, the sky and its light.
Code: `Panda/Renderer`, `GameLogic/Systems/LightingSystem`, the includes in
`Panda/resources/default-shaders/include/panda/`. The frame they belong to: `rendering.md`. For users:
`PandaSDK/docs/guide/light.md`.

A shader of a project may replace any shader of the engine, so everything here is a contract of blocks
and system textures: `PANDA_LIGHTS`, `PANDA_SHADOWS`, `PANDA_OCCLUSION`, `PANDA_ENVIRONMENT`,
`PANDA_SSAO`, `PANDA_SKY`. A block grows at its end; the names are what the shaders of projects use.

## The unit of light

- **The intensity of a light is what a white matte surface facing it sends back.** A sun of 1 lights it
  to 1, and so does a sky of radiance 1.
- `default_lit`, the terrain and the vegetation multiply the albedo by the intensity. `default_pbr`
  works with the light that arrives, so it multiplies by π first: the mesh and the ground under it are
  lit alike.
- Nothing is clamped before the tonemap. `exposure` of the camera brings the frame to the display.
- The color of a sun is what its component has. The engine does not redden it at sunset; a script beside
  the sky may.

## The sky share of a vertex

`Vertex::light` is the share of the sky a vertex sees: a corner, the floor of a room. It dims the light
of the sky only. The sun and the lamps have shadows of their own, so a sunbeam in a dark room stays
bright. An imported mesh has 1 everywhere; a voxel game bakes it.

## Lamps

- One component and one path for all: `PointLightComponent` with a cone is a spot. It shines along −Z of
  its entity, as the sun does.
- `intensity` is the light at one meter and falls with the square of the distance. `radius` bounds the
  cost and does not shape the light.
- A frame takes the 8 lamps nearest to the camera (`RENDERER_MAX_POINT_LIGHTS`).
- A shader never reads the arrays. `lampLight(index, worldPos, normal, out direction)` of
  `panda/lighting.hlsli` is a lamp with its falloff, cone and shadow; vegetation takes `localLight`,
  without the shadow.

### Lamp shadows

Off by default: a spot costs one more pass over the world, a point light six.

- One atlas of 8 tiles for all lamps (`LampShadowMap`). A lamp whose tiles do not fit casts no shadow in
  this frame; the nearest come first.
- The depth passes are those of the sun with the same shaders. **The pancake of those shaders is for the
  sun only** (`w == 1`): in the perspective of a lamp, a caster behind the lamp must be clipped.
- The offset of the receiver grows with the distance, as the texel of a lamp does.
- The faces of a point light are 96° wide, so the filter at the edge of a face stays in its tile.
- Blended surfaces and the billboards of trees cast none.

## Sun shadows

`CascadedShadowMap`: slices of the camera frustum by distance, each inscribed in a sphere and snapped to
a texel, so edges do not shimmer. The shadow sun is the first enabled directional light that casts
shadows. Past the shadow distance the shade of a forest comes from the Occlusion Volume.

- **The settings are in two places.** What the maps cost is the project's (`ShadowSettings`). Whether a
  sun casts shadows, how dark and how soft, is the component's.
- The views of the cascades are made before the scene, but the world is walked for them after it: the
  scene pass moves what follows the camera, and the shadows must see the same state.
- The first cascade clears the atlas even with nothing to draw, or shadows would outlive their casters.
- **Casters are culled by what the camera sees, swept toward the sun** (`cascadeCasterPlanes`). The tile
  of a cascade is mostly beside the view, and a caster there is drawn for nobody. Terrain and trees cull
  by the matrix alone.
- Bias and offset are measured in texels of the cascade, so they do not depend on the scale of a scene.
- A shader asks for the shadow under a `[branch]`, only where the surface faces the sun: the lookup is
  the cost of a pixel.
- Front faces are not culled in the depth pass: single-sided meshes would lose their shadow.

The soft edge:

- The sun is a disc of `softness` degrees. The edge of a shadow is sharp at the contact and widens with
  the distance to the caster, in meters, the same in every cascade.
- The taps are turned by a hash of the world position: grain in place of bands. There is no temporal
  accumulation.
- **Every tap is compared with the depth the receiver has there**, from the plane of its normal.
  Otherwise a wide filter shades a slope with itself.
- Vegetation takes one tap (`PANDA_SHADOW_SINGLE_TAP`): softness does not read on leaves, and the budget
  of a meadow is spent.
- Grass looks its shadow up at the root. A crown looks where the way to the sun leaves the tree; its own
  leaves shade one another as a volume (`vegetation.md`, "The crown as a volume").

Traps:

- **Never take the frustum from the inverse of a view-projection with a far plane of kilometers.** In
  float32 it breathes, and shadows tremble in motion. `extractCameraRays` uses the side planes.
- Clamping to a border is a capability on Metal. Without it a lookup past the atlas reads the edge. The
  paravirtual GPU of the CI runners reports the family of its host, so it is recognized by name.
- `MTL_SHADER_VALIDATION` breaks OpenGL over Metal: set it for the Metal build only.

## Occlusion Volume

How a mass of leaves darkens the light in it and under it, near and far. It is not global illumination:
no color, no direction. "Canopy" is the word for the density of a crown only.

- A 3D texture holds, per cell, the share of the sky that is open (R) and the light of the sun that gets
  through (G and B). The first multiplies the ambient of every lit surface. The second is small next to
  the shadow map, and past it is the only shade a forest has.
- The occluders are ellipsoids of density. A world system gives them by `collectOccluders` and
  `occluderVersion`; today only the trees of a terrain do.
- The volume is a window of chunks around the camera, baked in background jobs. Chunks are tied to the
  world and laid in the texture by their index modulo the window, with a border of one cell, so the
  hardware filters across a joint.
- **The way to the sun steps in whole cells by the slice of the world.** Neighboring chunks then sum the
  same chains and meet exactly. Bilinear steps were tried: they left seams.
- **A surface is sampled some way out along its normal** (`surfaceOffset`): a cell is larger than the
  shell of a crown, and sunlit leaves would darken with the inner ones. A billboard takes the same offset
  as the mesh, or the change between them shows as a step.
- The sky has to give a fifth to a tenth of the light of the sun. At a thirtieth there is nothing to
  occlude.

### Temporal stability

Nothing may pop:

- A new bake replaces a tile in one frame, and the old one is read until then.
- A chunk new to the window comes in by weight.
- A turn of the sun by 15° bakes the light of the sun again for the whole window into the free channel,
  then the two are blended.
- The falloff at the edge is measured from the camera, since the window moves by whole chunks.
- A brush on trees bumps the version once per stroke, not per tick.

### Limits

1. An edit of one tree bakes the whole window. A stamp per region is needed.
2. Nothing is occluded past the window. The plan is a flat map of the canopy: `atmosphere.md`.
3. A shadow longer than 48 cells is cut; so is relief higher than 48 slices.

## Screen-space ambient occlusion

The dark line where things touch (`SsaoRenderer`, shader feature `ssao`), an integral of horizons (GTAO).

- **It belongs to the ambient light, not to the picture.** Multiplied over the finished frame it would
  dim sunlit and glowing surfaces.
- **It is read from the last frame**, found by the matrix of that frame, so the world is not drawn twice
  and no shader needs a variant for depth. A point that frame did not show is recognized by its depth and
  stays open for one frame.
- One algorithm and three numbers of cost, the project's (`AmbientOcclusionSettings`). The names Low to
  Ultra are sets of them in the editor. How far and how dark is the camera's.
- `shadeAmbient` lightens the occlusion by the albedo: a white corner is lighter than a dark one.

What the quality rests on:

- At half resolution the point is the first of four texels, addressed by its center. Read at the corner,
  rounding picks a neighbor and bands appear.
- The distance is `1 / ((1 − d) / near + d / far)`. The inverse of the projection gives noise far away.
- The directions turn in a pattern of 5×5, so a 5×5 blur cancels it exactly.

Limits: perspective cameras only; low-poly meshes show their facets; a blended surface takes the
occlusion of what is behind it.

## Fog

One pass over the finished scene, before the exposure and the bloom (`FogRenderer`). Its settings are the
`fog` of the main sky of the world. Without fog there is no pass.

- An exponential height fog in closed form: no march, no noise.
- **It has no color of its own.** It takes the sky just over the horizon in the direction of the view, so
  a far thing dissolves into the sky behind it at any hour. The sun adds a glow around itself
  (`sunScatter`).
- Under a canopy it is dark: it asks the Occlusion Volume along the ray.

Limits: no shafts of light; a room is as bright as the outside; lamps do not light it; blended surfaces
are fogged as what is behind them. The haze of kilometers of air is another thing: `atmosphere.md`.

## The sky

**The sky of a world is a material.** Its shader gives the light that comes from a direction, and the
engine draws it twice: as the background, and into the map surfaces reflect and are lit by. So the light
follows the sky, whatever the sky is. The look is the content of a project; the engine has one sky, a
picture.

- `SkyComponent::material` of the main sky names it; 0 is the built-in Sky Picture. A world without a sky
  has no background, no map and no ambient. The stages of the editor set their own (`setStageSky`).
- **A sky shader returns two values**: `skyOutput(light, glow)` of `panda/sky.hlsli`. The glow is what
  only the eye sees, the disc of the sun. It is left out of the map, or the sun would light the world
  twice.
- A sky too costly for every pixel computes itself into the map only and shows the map in the view.
- The map (`SkyMap`, one per view of a world) is drawn again when the material or the light of the sun
  changed, or the sun moved a twentieth of a degree. Not with the time: a sky that stands costs nothing,
  and the light of one with drifting clouds keeps what the map last held.
- The layout of every environment map: the top row is the zenith,
  `u = atan2(d.z, d.x) / 2π + 0.5`, `v = asin(−d.y) / π + 0.5`.
- A sample keeps half a texel away from the poles (`environmentPoleClamp`), and its mip comes from the
  angle of a pixel, not from the derivatives of `uv`: they break at the seam.

A picture of the sky may be `.hdr`: it is cooked as RGBA16F.

### The light of the sky

`EnvironmentLighting` bakes the map into a small atlas: five blurs for reflections and one for matte
surfaces.

- The bake reads the mips of the map, so it comes a frame after the map. It runs again when the sun has
  moved half a degree; under 10° with every redraw.
- The sun of a photograph smears instead of sparkling: the mip of a sample follows its solid angle.
- Until the first bake, or without the `environment` feature, the functions return black and the flat
  ambient lights the scene.
- Grass takes the light of the vertical: a blade stands among others, and its own normal looks sideways.
  Leaves also take what comes through from behind (`foliageAmbientLight`); without it the shade of a
  forest is one dark color.

## Open items

- **Static meshes as occluders of the volume.** `IsStaticComponent` waits for it. One solid box per
  static entity, from the bounds of its meshes; the version is a hash of their places. Doors, fences and
  thin walls are smaller than a cell and cannot be occluders. Comes with the first scene of buildings.
- The terrain, vegetation and modules do not call `screenOcclusion` yet.
- Lamp shadows: more tiles, a size per lamp, the soft edge.
- A sky that asks to be drawn again with the time; the light of a slow GPU baked over several frames.
- Sky Picture cannot be turned, and its sun does not aim the light of the world.
- The soft shadow reads the raw depth next to the comparison; it was never run on OpenGL.

Rejected: shadows past the shadow distance by a far map (the sun moves all the time); a mask of clouds
over the sun; a map of "no sun here" for rooms (boxes in `PANDA_LIGHTS`, if ever); a wider filter for
shadows on vegetation.
