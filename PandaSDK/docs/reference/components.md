# Components

What an entity may have, by its key in a [world file](world-file.md), with the defaults.

```json
"pointLightComponent": { "color": {"x": 1, "y": 0.9, "z": 0.7, "w": 1}, "intensity": 4 }
```

The physics ones have a card of their own: [Bodies and joints](physics.md).

## One of a kind

A world uses **one** camera, sun, sky, wind and season: the one with `isMain`. It is `true` when you do
not write it, so a second one needs `"isMain": false`. Without a main camera the game shows nothing;
without a main sky it is black behind the lamps.

## `cameraComponent`

| | |
|---|---|
| `camera` | `projectionType` 0 (perspective; 1 orthographic), `fieldOfView` 70, `orthoSize` 1, `zNear`, `zFar` |
| exposure | `exposure` 0 (stops), `autoExposureEnabled` false, `autoExposureKey` 0.18, `…Speed` 2, `…Min` 0.25, `…Max` 4 |
| colors | `tonemap` `"agx"`; `"aces"`, `"neutral"`, `"reinhard"`, `"none"` |
| bloom | `bloomEnabled` false, `bloomIntensity` 1, `bloomRadius` 1 |
| occlusion | `ambientOcclusion` true, `ambientOcclusionRadius` 0.6 (m), `ambientOcclusionIntensity` 1 |
| edges | `antialiasing` true |
| effects | `postprocessing` (the id of a `.postfx`), `postprocessingEnabled` true |

## `directionalLightComponent`: the sun

`color`, `intensity` 1, `isEnabled` true, `castShadows` true, `shadowStrength` 1 (0 is no shadow),
`shadowSoftness` 1.5 (the size of the sun in degrees; 0 is a hard edge). It shines along −Z.

## `pointLightComponent`: a lamp

`color`, `intensity` 1 (at 1 m), `radius` 10 (where it ends), `isEnabled` true, `castShadows` false.
`coneAngle` 0 shines all around; more is a spot along −Z, with `coneSoftness` 0.25.

A spot with shadows draws the world once more, a lamp without a cone six times. At most eight such
draws a frame, the nearest lamps first.

## `skyComponent`

| | |
|---|---|
| `material` | the sky: a material on a [sky shader](sky-shaders.md); 0 is a studio picture |
| `ambientColor`, `ambientIntensity` 0.12 | a flat light from everywhere |
| `fog` | `enabled` false, `density` 0.01 (0.002 haze, 0.1 thick), `heightFalloff` 20 (m; 0 is the same at every height), `baseHeight` 0, `startDistance` 0, `maxOpacity` 1, `tint`, `sunScatter` 0.25, `affectSky` true |

## `windComponent`, `seasonComponent`

- Wind: `strength` 0.25, `speed` 1.6, `gustiness` 0.6, `directionDegrees` 0 (along +X).
- Season: `year` 0.25. 0 is spring, 0.25 summer, 0.5 autumn, 0.75 winter. Plants follow it when their
  material does.

## Shapes

| Key | Fields |
|---|---|
| `primitiveMeshComponent` | `kind`: 0 cube, 1 sphere, 2 capsule, 3 plane, 4 cylinder; `material` |
| `importedSubmeshComponent` | a part of a model: `importedMesh`, `submeshIndex`, `primitiveIndex`, `overrideMaterial` 0 |
| `spriteRendererComponent` | `texture`, `color`, `material`; a picture of an atlas: `cols` 1, `rows` 1, `index` 0 |

A model placed in a world is an entity with the name of its file; under it an entity for every node.

## Sound

- `audioSourceComponent`: `clip`, `bus` `"sfx"` (`"master"`, `"music"`, `"ui"`), `volume` 1, `pitch` 1,
  `loop` false, `playOnStart` false, `spatial` true, `minDistance` 1, `maxDistance` 50, `attenuation` 1
  (0 none, 1 inverse, 2 linear, 3 exponential), `dopplerFactor` 0.
- `"audioListenerComponent": true`: where the sound is heard from.

## `particleEmitterComponent`

| | |
|---|---|
| birth | `playing` true, `rate` 20 (a second), `maxParticles` 500, `emitRadius` 0 |
| life | `lifetime` 2, `lifetimeVariation` 0.3 |
| motion | `speed` 2 (along +Y), `speedVariation` 0.3, `spreadDegrees` 25, `gravity` `[0, -1, 0]`, `turbulence` 0, `worldSpace` true |
| look | `startSize` 0.25, `endSize` 0.05, `startColor`, `endColor`, `material` |
| a world as the particle | `world`, `orientation` 3 (0 along its flight, 1 random, 2 as the emitter, 3 to the camera), `spinDegrees` 90 |
| cost | `reach` 0 (how far they fly; 0 is found from the motion), `drawDistance` 0 (no limit) |

## `terrainComponent`

`terrain` (the id of a `.terrain`), `material`, `physicsEnabled` true.
