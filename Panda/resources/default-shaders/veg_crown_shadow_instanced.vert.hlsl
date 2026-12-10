// Cascade depth pass of a crown drawn as instances (the shadow variant of veg_crown_instanced):
// shadow_depth_instanced.vert plus what the seasons read — see veg_crown_shadow.vert.
#include "panda/draw.hlsli"

#include "panda/fields/veg_crown.hlsli"

#include "panda/season.hlsli"

struct VSInput {
    float3 position : POSITION;
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float light : TEXCOORD1;
    uint id : TEXCOORD2;
    float4 iModel0 : TEXCOORD3;
    float4 iModel1 : TEXCOORD4;
    float4 iModel2 : TEXCOORD5;
    float4 iModel3 : TEXCOORD6;
};

struct VSOutput {
    float4 position : SV_POSITION;
    float2 fragTexCoord : TEXCOORD0;
    nointerpolation uint fragCard : TEXCOORD1;
    nointerpolation float fragYear : TEXCOORD2;
};

VSOutput main(VSInput input) {
    VSOutput output;
    float4x4 instMtx = float4x4(input.iModel0, input.iModel1, input.iModel2, input.iModel3);
    float4 localPos = mul(float4(input.position, 1.0), instMtx);
    float4 worldPos = mul(modelMtx, localPos);
    output.position = mul(projViewMtx, worldPos);
    // The pancake is for the orthographic eye of the sun (w is exactly 1 there): the eye of a
    // lamp is a perspective, and a caster behind it must be clipped, not pressed to the plane.
    if (output.position.w == 1.0) { output.position.z = max(output.position.z, 0.0); }
    output.fragTexCoord = input.texCoord;
    output.fragCard = input.id;
    // The base of the plant, as veg_crown_instanced takes it: the shadow and the crown are of
    // one year.
    output.fragYear = seasonTreeYear(mul(modelMtx, float4(input.iModel3.xyz, 1.0)).xz);
    return output;
}
