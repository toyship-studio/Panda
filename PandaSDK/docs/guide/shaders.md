# A shader of your own

Two HLSL files side by side. Save them, and every material on them changes before your eyes.

```hlsl
// glow.vert.hlsl
#include "panda/draw.hlsli"

float4 main(float3 position : POSITION) : SV_POSITION {
    return mul(projViewMtx, mul(modelMtx, float4(position, 1.0)));
}
```

```hlsl
// glow.frag.hlsl
#include "panda/frame.hlsli"

cbuffer MATERIAL_FIELDS {
    float4 tint; // @color
    float speed;
};

float4 main(float4 position : SV_POSITION) : SV_TARGET {
    return tint * (0.6 + 0.4 * sin(frameTime.x * speed));
}
```

Choose it in the **Shader** row of a material: `tint` and `speed` are its fields now.

Write it once: the export makes it for Metal, Direct3D and OpenGL. Next:
[how a pair is made](../reference/shaders.md), [a sky](../reference/sky-shaders.md),
[particles](../reference/particle-shaders.md).
