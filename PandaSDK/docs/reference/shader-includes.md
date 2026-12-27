# Shader includes

What the engine tells a shader. The names never change; a block only grows at its end.

## Always there

| Include | Gives |
|---|---|
| `panda/draw.hlsli` | `projViewMtx`, `modelMtx`; the box of the mesh, `meshBoxCenter`, `meshBoxHalf`; `instanceCopies.x`: 1 for scattered copies (trees, particles) |
| `panda/frame.hlsli` | `frameTime.x`: seconds |
| `panda/view.hlsli` | `cameraPosition.xyz` |
| `panda/instance.hlsli` | `PANDA_INSTANCE_INPUTS`, `instanceMatrix(input)` |
| `panda/lighting.hlsli` | everything of light: `ambientLight(normal)`, `foliageAmbientLight(normal, through)`, `sunVisibility(pos, normal, t)`, `lampLight(i, pos, normal, out direction)`, `screenOcclusion(pos)`, `sceneOcclusion(pos)`, `ambientOcclusion(occlusion)`, `occlusionSurfaceOffset()` |
| `panda/brdf.hlsli` | `shadeLight`, `shadeAmbient`, `environmentBrdf`, `specularOcclusion`, `filterRoughness` |
| `panda/normal.hlsli` | `mappedNormal(worldPos, worldNormal, uv, texel, scale)`: a normal map, without tangents |
| `panda/coverage.hlsli` | cutouts: `textureMip`, `maskAlpha`, `viewFadeDissolves` |
| `panda/flora.hlsli` | `instanceTint(worldXZ)`: the tone of a plant by its place |
| `panda/foliage.hlsli` | a crown as a volume: `crownRadiiOf`, `crownPlace`, `crownSun`, `crownChord`, `crownExit`, `crownPhase` |
| `panda/particles.hlsli` | [particles](particle-shaders.md) |
| `panda/sky.hlsli` | [a sky](sky-shaders.md) |
| `panda/post.hlsli` | an effect over the frame: `resolutionTime`, `cameraNearFar`, `sunScreen`, `tonemapParams` (the curve, the exposure) |

## With a feature

Include these only under the macro of their [feature](budget.md): `#if PANDA_FEATURE_SHADOWS`.

| Include | Gives |
|---|---|
| `panda/lights.hlsli` | `ambientColorIntensity`, `sunDirectionIntensity` (to the sun; `w` is the intensity), `sunColor`; `localLightCount()`, `localLight(i, pos, out direction)` |
| `panda/shadows.hlsli` | `sampleShadow(pos, normal, out weight)`, `sampleLampShadow(i, pos, normal)` |
| `panda/occlusion.hlsli` | `volumeOcclusion(pos)`: how much of the sky and of the sun gets there |
| `panda/environment.hlsli` | `environmentDiffuse(normal)`, `environmentSpecular(reflected, roughness)`, `environmentUv(direction)`, `environmentPoleClamp(v, rows, mip)` |
| `panda/ssao.hlsli` | `sampleScreenOcclusion(pos)` |
| `panda/wind.hlsli` | `sceneWind`, `windGustEnergy(worldXZ, gustiness)`, `windNoise(t, period)` |

Never declare a `PANDA_…` block or a texture of the engine (`shadowMap`, `lampShadowMap`,
`occlusionVolume`, `environmentMap`, `environmentLighting`, `ssaoMap`) by hand.
