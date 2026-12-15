// Depth-only shadow map pass (CSM) for instances (mat4 stream, like default_lit_instanced).
#include "panda/draw.hlsli"
#include "panda/instance.hlsli"

struct VSInput {
    float3 position : POSITION;
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float light : TEXCOORD1;
    uint id : TEXCOORD2;
    PANDA_INSTANCE_INPUTS // the instance: a matrix of the stream, or a particle (panda/instance.hlsli)
};

struct VSOutput {
    float4 position : SV_POSITION;
    float2 fragTexCoord : TEXCOORD0;
};

VSOutput main(VSInput input) {
    VSOutput output;
    // The rows of the instance matrix are its columns (panda/instance.hlsli): mul(row-vector, M^T)
    // is equivalent to M * v.
    const float4x4 instMtx = instanceMatrix(input);
    float4 localPos = mul(float4(input.position, 1.0), instMtx);
    float4 worldPos = mul(modelMtx, localPos);
    output.position = mul(projViewMtx, worldPos);
    // The pancake is for the orthographic eye of the sun (w is exactly 1 there): the eye of a
    // lamp is a perspective, and a caster behind it must be clipped, not pressed to the plane.
    if (output.position.w == 1.0) { output.position.z = max(output.position.z, 0.0); }
    output.fragTexCoord = input.texCoord;
    return output;
}
