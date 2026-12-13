// Vegetation grass vertex shader: default_lit.vert + scene wind. The card bends by the
// baked wind weight (COLOR_0.a: 0 root → 1 tip — the roots are pinned to the ground).
// Wind strength is THREE LAYERS (the model is shared with the veg_crown foliage and terrain grass):
//   1) global envelope — the whole scene strengthens and calms together;
//   2) local wave — a gust runs across the world along the flow (windGustEnergy = layers 1+2);
//   3) per-blade flutter — the phase drifts across the field, neighbors wave out of sync; a gust
//      boosts the amplitude (in a lull the field is almost still).
// Strength drives the ENERGY, not the lean: the mean bend saturates — the grass does not lie down.
// Strength/gustiness are system material fields (set by the engine, SceneWind); direction
// and phases come from PANDA_WIND (the wind feature; without it the grass stands still).
// windStrength=0 disables the branch — parity with default_lit.
// The fields are the block of the fragment shader (one declaration for the stages of a program:
// panda/fields/veg_grass.hlsli).

#include "panda/draw.hlsli"

#include "panda/fields/veg_grass.hlsli"

#if PANDA_FEATURE_WIND
#include "panda/wind.hlsli"
#endif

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
    float3 worldPos : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float2 fragTexCoord : TEXCOORD2;
    float4 fragColor : TEXCOORD3;
    float fragLight : TEXCOORD4;
    nointerpolation uint fragId : TEXCOORD5;
    float3 rootPos : TEXCOORD6; // tuft root in world space — the CSM shadow is sampled here
};

#if PANDA_FEATURE_WIND
// Horizontal displacement of a vertex by the wind (world coordinates).
float3 grassWindOffset(float3 worldPos, float windWeight) {
    const float gust = windGustEnergy(worldPos.xz, windGustiness);
    // Layer 3 — per-blade flutter: the phase drifts across the field (the position is unique for
    // each blade), two incommensurate octaves; a gust boosts the amplitude.
    const float flutterPhase = dot(worldPos.xz, float2(1.7, 2.3));
    const float flutter =
        (windNoise(sceneWind.w * 2.0 + flutterPhase, 6006.0) * 2.0 - 1.0) +
        (windNoise(sceneWind.w * 5.0 + flutterPhase * 1.7 + 11.3, 15015.0) * 2.0 - 1.0) * 0.5;
    // The mean bend is small and saturates — the grass leans but does not lie down.
    const float lean = 0.22 * windStrength / (1.0 + windStrength);
    const float swing = lean * (0.55 + 0.9 * gust) + flutter * lean * (0.12 + 0.88 * gust) * 0.45;
    return float3(sceneWind.x, 0.0, sceneWind.y) * (swing * windWeight);
}
#endif

VSOutput main(VSInput input) {
    VSOutput output;
    float4 worldPos = mul(modelMtx, float4(input.position, 1.0));
#if PANDA_FEATURE_WIND
    [branch]
    if (windStrength > 0.001) {
        worldPos.xyz += grassWindOffset(worldPos.xyz, input.color.a);
    }
#endif
    output.position = mul(projViewMtx, worldPos);
    output.worldPos = worldPos.xyz;
    output.worldNormal = normalize(mul((float3x3) modelMtx, input.normal));
    output.fragTexCoord = input.texCoord;
    // fragColor.rgb is the per-instance tint channel (written by the instanced variant); a single
    // tuft is white, a is the height fraction of the gradient.
    output.fragColor = float4(1.0, 1.0, 1.0, input.color.a);
    output.fragLight = input.light;
    output.fragId = input.id;
    // The tuft is built from the root at the model origin.
    output.rootPos = mul(modelMtx, float4(0.0, 0.0, 0.0, 1.0)).xyz;
    return output;
}
