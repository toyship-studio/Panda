cbuffer MATERIAL_FIELDS {
    float4 colorRoot;
    float4 colorTip;
    float4 colorExtra;
    float4 windParams;
    float4 timeFade;
    float4 fadeCamera;
    float4 grainParams; // x — share of the blades of the extra color
    float4 grassSeasonTint;
    uint doubleSided;
};

#define PANDA_SHADOW_SINGLE_TAP // vegetation: a single compare tap (see panda/shadows.hlsli)
#include "panda/lighting.hlsli"
#include "panda/flora.hlsli"

// Tiling fbm: G — large-scale color patches of the field (moisture/soil).
Texture2D noiseTexture;
SamplerState noiseTextureSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float3 hTint : TEXCOORD2; // x — vertex h, y — tuft tint, z — blade random
    float3 rootPos : TEXCOORD3; // tuft root in world space
    float2 patchUV : TEXCOORD4; // of the color patches of the field, at the tuft root
};

// Scene MRT: the second output is the emissive buffer (grass does not emit light).
struct PSOutput {
    float4 color : SV_Target0;
    float4 emissive : SV_Target1;
};

PSOutput main(PSInput input) {
    const float h = input.hTint.x;
    // Root → tip gradient + a slight per-tuft tone variation (±12%).
    float3 albedo = lerp(colorRoot.rgb, colorTip.rgb, h) * (0.88 + 0.24 * input.hTint.y);
    // Blades of the extra color (dry ones, flowers): the share of them the grain of the layer
    // names, by a stable blade×tuft random; the gradient towards the root is kept — the stem
    // stays dark.
    const float extraMask = step(1.0 - grainParams.x, input.hTint.z);
    albedo = lerp(albedo, colorExtra.rgb * (0.45 + 0.55 * h), extraMask * 0.85);
    // Large patches of the field (moisture/soil): a smooth brightness modulation over the
    // terrain. The far grass of the ground has the same tone baked in (GrassPatches::toneAt).
    const float patch = noiseTexture.Sample(noiseTextureSampler, input.patchUV).g;
    albedo = tintGrass(albedo, grassSeasonTint) * (0.84 + 0.32 * patch);

    float3 surfaceNormal = normalize(input.worldNormal);
    // point lights shine under a tree as well.
    // Occlusion volume: grass under the canopy gets darker (sampled at the tuft root).
    const float2 volume = sceneOcclusion(input.rootPos);
    // The light of the sky falls on the field from above: a blade stands among its neighbors,
    // its own normal looks sideways.
    float3 lighting = ambientLight(float3(0.0, 1.0, 0.0)) * ambientOcclusion(volume);

    if (sunDirectionIntensity.w > 0.0) {
        float3 lightDirection = normalize(sunDirectionIntensity.xyz);
        // Half-Lambert: grass is thin double-sided petals, hard Lambert yields
        // black turned-away blades.
        float diffuse = saturate(dot(surfaceNormal, lightDirection) * 0.5 + 0.5);
        // CSM shadow — at the tuft ROOT (a blade swaying in the wind would pass through shadow
        // edges and flicker); normal offset — upward (the blade is thin, its normal faces
        // sideways; the acne comes from the ground under the grass).
        lighting += sunColor.rgb * sunDirectionIntensity.w * diffuse *
                    sunVisibility(input.rootPos, float3(0.0, 1.0, 0.0), volume.y);
    }

    // The lamps of the world (panda/lighting.hlsli): what of each reaches the point, and from where.
    const int lampCount = localLightCount();
    [loop]
    for (int i = 0; i < lampCount; ++i) {
        float3 lightDirection;
        const float3 lightRadiance = localLight(i, input.worldPos, lightDirection);
        float diffuse = saturate(dot(surfaceNormal, lightDirection) * 0.5 + 0.5);
        lighting += lightRadiance *
                    diffuse;
    }

    // Darkening towards the root ties the grass to the ground (a cheap root AO).
    lighting *= 0.55 + 0.45 * h;

    PSOutput output;
    output.color = float4(albedo * lighting, 1.0);
    output.emissive = float4(0.0, 0.0, 0.0, 1.0);
    return output;
}
