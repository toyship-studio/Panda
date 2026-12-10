// Cascade depth pass of a crown (the shadow variant of veg_crown): shadow_depth.vert plus what
// the seasons read — the card and the year of the tree, so the shadow of a crown thins out and
// goes with its leaves. The cards do not sway here, as in shadow_depth.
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
};

struct VSOutput {
    float4 position : SV_POSITION;
    float2 fragTexCoord : TEXCOORD0;
    nointerpolation uint fragCard : TEXCOORD1;
    nointerpolation float fragYear : TEXCOORD2;
};

VSOutput main(VSInput input) {
    VSOutput output;
    float4 worldPos = mul(modelMtx, float4(input.position, 1.0));
    output.position = mul(projViewMtx, worldPos);
    // The pancake is for the orthographic eye of the sun (w is exactly 1 there): the eye of a
    // lamp is a perspective, and a caster behind it must be clipped, not pressed to the plane.
    if (output.position.w == 1.0) { output.position.z = max(output.position.z, 0.0); }
    output.fragTexCoord = input.texCoord;
    output.fragCard = input.id;
    output.fragYear = seasonTreeYear(mul(modelMtx, float4(0.0, 0.0, 0.0, 1.0)).xz);
    return output;
}
