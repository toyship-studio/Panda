# The look of a landscape: what is ahead

The target: a forest that reads as a lit mass at any distance, in the air of a real place, as in Kingdom
Come: Deliverance 2. Ideas come from the Minecraft shader packs Photon and Bliss. Both are "all rights
reserved": approaches are borrowed, code is not. What is finished moves to `lighting.md`, `rendering.md`
or `vegetation.md`; a look becomes the content of an example project.

What makes simple trees read as a mass is not the trees. It is one source for the color of the light
(warm sun, cool shade), a level of sky light everywhere, leaves without a dark side, fog as light, and a
slow change of hue over the land.

## The air

- **The haze of kilometers.** The fog of a world is set by hand. Mountains want the transmittance and the
  scattered light of the air by distance and direction: a small volume over the view, made when the sun
  or the camera turns and read by the fog pass (Hillaire 2020).
- The height of the eye, for flights and mountains.
- The night: stars, a moon with phases and its light.
- The light of the sky baked over several frames, for a day cycle on a phone.
- Auto exposure by a histogram: dark foliage rules the average.

## Foliage as a mass

1. **Light through a leaf** takes the color of the leaf: `exp2(−coeff(albedo) · thickness)` instead of
   one warm hue. The ambient of a leaf is that of a translucent cloud. Tall grass gets a rim against the
   sun.
2. **The light a canopy passes on.** Under crowns the shade is nearly black. A share of the sun times the
   transmittance of the canopy, as a term of the Occlusion Volume; to be tried against pictures of a
   forest.
3. **Slow variation of color** over the land: two octaves of noise at about 90 and 270 meters, ±10 %, in
   `instanceTint`, so every zone of distance takes it.
4. **A far map of the canopy.** Past the window of the Occlusion Volume, 448 meters at the defaults, a
   forest is lit flat. A 2D map over the terrain with a column of 32 meters holds the density of the
   trees; a background job sweeps it toward the sun. `volumeOcclusion()` returns the far values there, so
   no shader changes.

## Light in the air

Shafts through crowns need the shadow map along the ray. Froxels first: a volume over the frustum with
the density, the shade and the light, read by the fog pass. A march per pixel needs a temporal resolve,
which the engine does not have. This comes last.

## Smaller things to borrow

In the order of their value: the sun as an area light in highlights; fog on reflected things; ambient by
how open a point is; color grading and a bloom that follows the fog; a weather that drives haze, fog and
wind; plants that bend away from the player; temporal upscaling; puddles.

## Not planned

Volumetric clouds and their shadows; light by flood fill of voxels; depth of field and motion blur as a
part of a landscape.

## Order

The variation of color at any time; then the leaves and the canopy, the air, and the shafts of light.
Look at a meadow and a forest with the sun at the zenith, at 30°, at 10°, at the horizon and at night: in
the open, at the edge, and under the crowns.
