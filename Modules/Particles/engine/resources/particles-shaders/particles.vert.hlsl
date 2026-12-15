// The particle of the module's shader: a [-0.5..0.5]² quad by the classic motion of
// panda/particles.hlsli — turned as the emitter says (facing the camera by default), its color the
// colors of the emitter over the life × the tint of its record, showing the part of the texture its
// record names. A particle shader of a project may start from this one.
#include "panda/draw.hlsli"
#include "panda/particles.hlsli"

struct VSInput {
    float3 position : POSITION;
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float light : TEXCOORD1;
    uint id : TEXCOORD2;
    uint instanceId : PANDA_PARTICLE_ID; // the record and the slot in it (panda/particles.hlsli)
};

struct VSOutput {
    float4 position : SV_POSITION;
    float4 fragColor : TEXCOORD0;
    float2 fragTexCoord : TEXCOORD1;
};

VSOutput main(VSInput input) {
    VSOutput output;
    const Particle particle = particleOf(input.instanceId);
    const float4 worldPos = mul(modelMtx, mul(float4(input.position, 1.0), particleMatrix(particle)));
    output.position = mul(projViewMtx, worldPos);
    output.fragColor = input.color * particle.color;
    output.fragTexCoord = particle.rect.xy + input.texCoord * particle.rect.zw;
    return output;
}
