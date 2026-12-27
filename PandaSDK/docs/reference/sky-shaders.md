# Sky shaders

A sky is a material: its shader says what light comes from a direction. The engine draws it as the
background and into the map the world is lit by.

```hlsl
// sky.vert.hlsl
#include "panda/sky.hlsli"

SkyPixel main(SkyVertex input) {
    return skyVertex(input);
}
```

```hlsl
// sky.frag.hlsl
#include "panda/sky.hlsli"

cbuffer MATERIAL_FIELDS {
    float4 zenith;  // @color
    float4 horizon; // @color
};

SkyOutput main(SkyPixel input) {
    const float3 direction = skyDirection(input.ray);
    const float day = smoothstep(-0.1, 0.15, skySun.y);
    const float3 light = lerp(horizon.rgb, zenith.rgb, saturate(direction.y)) * day;
    return skyOutput(light, float3(0.0, 0.0, 0.0));
}
```

| Given | |
|---|---|
| `skyDirection(input.ray)` | the direction |
| `skySun.xyz`, `.w` | to the main sun; 1 when there is one |
| `skySunLight.rgb`, `.w` | its light, its intensity |
| `frameTime.x` | the time |

- **`skyOutput(light, glow)`**: the light, linear, as bright as it is; and what only the eye sees, such as
  the disc of the sun.
- **The map is drawn again** when the sky or its sun changes, not with the time: clouds that drift move in
  the view, their light stays.
- **A costly sky** computes itself only while the map is drawn, `skyDrawsMap()`, and shows the map in the
  view: `environmentMap` at `environmentUv(direction)`.
- A picture of a sky needs no shader: a material on the built-in **Sky Picture**.
- An output of your own keeps `position` and `ray` of `SkyPixel` first.
