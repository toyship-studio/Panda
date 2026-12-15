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
    float3 worldPos : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float2 fragTexCoord : TEXCOORD2;
    float4 fragColor : TEXCOORD3;
    float fragLight : TEXCOORD4;
    nointerpolation uint fragId : TEXCOORD5;
};

VSOutput main(VSInput input) {
    VSOutput output;
    // The rows of the instance matrix are its columns (panda/instance.hlsli): mul(row-vector, M^T)
    // is equivalent to M * v.
    const float4x4 instMtx = instanceMatrix(input);
    float4 localPos = mul(float4(input.position, 1.0), instMtx);
    float3 localNormal = mul(input.normal, (float3x3) instMtx);
    float4 worldPos = mul(modelMtx, localPos);
    output.position = mul(projViewMtx, worldPos);
    output.worldPos = worldPos.xyz;
    output.worldNormal = normalize(mul((float3x3) modelMtx, localNormal));
    output.fragTexCoord = input.texCoord;
    output.fragColor = input.color;
    output.fragLight = input.light;
    output.fragId = input.id;
    return output;
}
