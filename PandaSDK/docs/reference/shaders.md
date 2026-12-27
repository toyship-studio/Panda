# Shaders

A shader is two HLSL files next to each other: `<name>.vert.hlsl` and `<name>.frag.hlsl`.

The editor compiles them when they change, the export for every platform of the game. An error stands in
Output with its file and line.

## Fields

What a material may set is one block and the textures of the fragment shader:

```hlsl
cbuffer MATERIAL_FIELDS {
    float4 tint;      // @color
    float roughness;
    float4 windowSize; // four numbers
};
Texture2D noiseTexture;
SamplerState noiseTextureSampler;
```

- Members are `float`, `uint` and `float4`. A vertex shader that needs them declares the same block.
- The editor reads the fields from the shader: a new one appears in every material with a default, a
  removed one goes. A renamed field is a new one.
- `windStrength`, `windGustiness` and `seasonPhase` are filled by the engine.

## Input of a mesh

`POSITION` float3, `TEXCOORD0` float2, `NORMAL` float3, `COLOR0` float4, `TEXCOORD1` float (light),
`TEXCOORD2` uint (id). Drawn as instances: `PANDA_INSTANCE_INPUTS` after them.

Copy the structures from `default-shaders/default_lit.vert.hlsl` in the resources of the editor: the
engine's own shaders are the best samples.

## Light

One include gives all of it: `panda/lighting.hlsli`. It works whatever the project has
[switched off](budget.md).

```hlsl
#include "panda/lighting.hlsli"

// A matte surface: the light of the surroundings, dimmed by what hides them, and the sun.
float3 shade(float3 worldPos, float3 normal, float3 albedo) {
    const float2 occlusion = sceneOcclusion(worldPos + normal * (0.5 * occlusionSurfaceOffset()));
    float3 color = ambientLight(normal) * albedo * ambientOcclusion(occlusion) * screenOcclusion(worldPos);
    if (sunDirectionIntensity.w > 0.0) {
        const float facing = saturate(dot(normal, normalize(sunDirectionIntensity.xyz)));
        // The shadow lookup is the costly part of a lit pixel: only where the sun shows.
        [branch]
        if (facing > 0.0) {
            color += sunColor.rgb * sunDirectionIntensity.w * facing * albedo * sunVisibility(worldPos, normal, occlusion.y);
        }
    }
    for (int i = 0; i < localLightCount(); ++i) {
        float3 toLamp;
        const float3 light = lampLight(i, worldPos, normal, toLamp); // the lamp, with its shadow
        color += light * saturate(dot(normal, toLamp)) * albedo;
    }
    return color;
}
```

- `ambientLight` is the light of the sky; the two occlusions dim it and nothing else.
- A surface with highlights takes `shadeLight` and `shadeAmbient` of `panda/brdf.hlsli`;
  `default-shaders/default_pbr.frag.hlsl` shows how.

The rest of what the engine gives: [Includes](shader-includes.md).

To do without a feature by yourself: `PANDA_FEATURE_LIGHTS`, `_LAMPS`, `_SHADOWS`, `_ENVIRONMENT`,
`_SSAO`, `_OCCLUSION`, `_WIND` are `1` or `0` in every shader.

## One discard

A shader has one `discard` (or `clip`), before the shading: gather the reasons into one condition. A
second one does not compile.

```hlsl
// #include "panda/coverage.hlsli"
const float mip = textureMip(ddx(uv), ddy(uv), texSize);
if (maskAlpha(color.a, mip) < alphaCutoff || dissolved) {
    discard;
}
```
