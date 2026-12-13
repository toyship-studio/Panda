// The leaves a crown drops, on their way down — the fragment stage (the vertex stage says what
// the pass is: veg_leaf_fall.vert). A blade is one leaf: an outline cut out of the quad, the
// autumn color the leaf had on the tree, and the light of a leaf of the crown — the sun on the
// face turned to it, through the blade when it is behind it, the sky from both sides. The shadow
// of everything is taken at the leaf: a leaf under its crown is in its shade, and flashes where
// it crosses a ray of the sun.

#include "panda/fields/veg_crown.hlsli"

#define PANDA_SHADOW_SINGLE_TAP // vegetation: a single compare tap (see panda/shadows.hlsli)
#include "panda/lighting.hlsli"
#include "panda/brdf.hlsli"

struct PSInput {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 bladeNormal : TEXCOORD1; // of the plane of the blade
    float3 bladeAcross : TEXCOORD2; // the unit direction across it
    float2 blade : TEXCOORD3;       // the place on the blade: x across, y from the stalk to the tip, −1..1
    nointerpolation float3 leafColor : TEXCOORD4;
};

struct PSOutput {
    float4 color : SV_Target0;
    float4 emissive : SV_Target1;
};

PSOutput main(PSInput input) {
    // The outline: a pointed oval, widest below its middle, on a short stalk.
    const float along = saturate(input.blade.y * 0.5 + 0.5); // 0 — the end of the stalk, 1 — the tip
    const float across = abs(input.blade.x);
    const float onBlade = saturate((along - 0.12) / 0.88);
    const float outline = 2.2 * pow(onBlade, 0.6) * pow(1.0 - onBlade, 0.9);
    if (across > max(outline, along < 0.2 ? 0.07 : 0.0)) { discard; }

    const float3 viewDirection = normalize(cameraPosition.xyz - input.worldPos);
    // A leaf has two faces, and its blade is folded a little about the midrib.
    float3 normal = normalize(input.bladeNormal);
    if (dot(normal, viewDirection) < 0.0) { normal = -normal; }
    normal = normalize(normal + normalize(input.bladeAcross) * (input.blade.x * 0.35));

    // The midrib is darker, the blade lightens towards its edge.
    const float3 albedo = input.leafColor * (0.78 + 0.3 * saturate(across / max(outline, 0.05)));
    const float metallic = saturate(metallicFactor);
    const float roughness = clamp(roughnessFactor, 0.04, 1.0);
    const float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);

    const float2 volume = sceneOcclusion(input.worldPos);
    float3 color = foliageAmbientLight(normal, translucency) * albedo * ambientOcclusion(volume);
    if (sunDirectionIntensity.w > 0.0) {
        const float3 lightDirection = normalize(sunDirectionIntensity.xyz);
        const float3 sunRadiance = sunColor.rgb * sunDirectionIntensity.w;
        const float sunLit = sunVisibility(input.worldPos, normal, volume.y);
        color += shadeLight(normal, viewDirection, lightDirection, sunRadiance, albedo, metallic, roughness, f0) * sunLit;
        [branch]
        if (translucency > 0.001) {
            // Light through the blade: the sun is behind the leaf — it glows, most of it forward.
            const float backLit = saturate(-dot(normal, lightDirection));
            const float lobe = pow(saturate(dot(viewDirection, -lightDirection)), 3.0);
            color += sunRadiance * albedo * float3(1.0, 0.95, 0.6) * (translucency * backLit * (0.3 + 0.7 * lobe) * sunLit);
        }
    }
    const int lampCount = localLightCount();
    [loop]
    for (int i = 0; i < lampCount; ++i) {
        float3 lightDirection;
        const float3 lightRadiance = localLight(i, input.worldPos, lightDirection);
        color += shadeLight(normal, viewDirection, lightDirection, lightRadiance, albedo, metallic, roughness, f0);
    }

    PSOutput output;
    output.color = float4(color, 1.0);
    output.emissive = float4(0.0, 0.0, 0.0, 1.0);
    return output;
}
