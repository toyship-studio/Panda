# Particle shaders

A particle is a function of time: the vertex shader computes it from the record of its birth. A material on
your own shader changes how particles move and look.

```hlsl
#include "panda/draw.hlsli"
#include "panda/particles.hlsli"

struct VSInput {
    float3 position : POSITION; // the quad: x and y in [-0.5, 0.5], the normal +Z
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float light : TEXCOORD1;
    uint id : TEXCOORD2;
    uint instanceId : PANDA_PARTICLE_ID; // the record and the slot in it
};

struct VSOutput {
    float4 position : SV_POSITION;
    float4 color : TEXCOORD0;
    float2 texCoord : TEXCOORD1;
};

VSOutput main(VSInput input) {
    Particle particle = particleOf(input.instanceId);
    // A motion of its own: a sway around the classic path, each particle on its own phase.
    const float phase = particleRandom(particle.key, 16u) * 6.2831853;
    particle.position.x += 0.3 * sin(particle.age * 2.0 + phase);
    VSOutput output;
    // A slot without a living particle puts every vertex at one point: nothing is drawn.
    const float4 worldPos = mul(modelMtx, mul(float4(input.position, 1.0), particleMatrix(particle)));
    output.position = mul(projViewMtx, worldPos);
    output.color = particle.color;
    output.texCoord = particle.rect.xy + input.texCoord * particle.rect.zw;
    return output;
}
```

- **`particleOf(id)`** is the particle by the settings of the emitter: `alive`, `age`, `lifetime`, `life` (0
  to 1), `position`, `velocity`, `right`, `up`, `forward`, `size`, `color`, `rect` (a part of the texture),
  `index`, `key`. Replace what you want to be different.
- **`particleRandom(key, channel)`** is the same in every frame. Take the channels from 16 on.
- **`particleRecord(input.instanceId / particleMode.x)`** is the birth itself: `source0…2`, `from`,
  `time`.
- The settings of the emitter: `particleLife`, `particleShape`, `particleGravity`, `particleSize`,
  `particleStartColor`, `particleEndColor`, `particleMode`.
- Name the index `PANDA_PARTICLE_ID`, not `SV_InstanceID`: OpenGL ES needs it.
- `alphaMode` 2 is drawn after the opaque world. For light and shadows use the template Lit or PBR.

The sample to start from: `particles-shaders/particles.*.hlsl` in the resources of the editor.
