// Vegetation grass: a tuft of intersecting billboards, cutout of the user texture × a MATERIAL
// root→tip gradient by height fraction (wind weight COLOR_0.a: 0 root → 1 tip — which is also the
// height by construction). The gradient is in the material, not in the vertices: the tool and the
// editor turn the SAME controls (a dark root gives the tuft volume without baking); the vertex
// COLOR_0.rgb is not read by the shader — it stays baked into the glTF for external viewers.
// View fade — the cards seen edge-on to the camera dissolve, as the cards of a crown do
// (panda/coverage.hlsli).
// The fields are the lit set with the fields of the grass after it (panda/fields/veg_grass.hlsli):
// template merge and the passes that know only the lit set are compatible.

#include "panda/fields/veg_grass.hlsli"

#define PANDA_SHADOW_SINGLE_TAP // vegetation: a single compare tap (see panda/shadows.hlsli)
#include "panda/lighting.hlsli"
#include "panda/coverage.hlsli"
#include "panda/flora.hlsli"

Texture2D baseColorTexture;
SamplerState baseColorTextureSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float2 fragTexCoord : TEXCOORD2;
    float4 fragColor : TEXCOORD3;
    float fragLight : TEXCOORD4;
    nointerpolation uint fragId : TEXCOORD5;
    float3 rootPos : TEXCOORD6; // tuft root in world space — the CSM shadow is sampled here
    bool isFrontFace : SV_IsFrontFace;
};

struct PSOutput {
    float4 color : SV_Target0;
    float4 emissive : SV_Target1;
};

PSOutput main(PSInput input) {
    const float4 tex = baseColorTexture.Sample(baseColorTextureSampler, input.fragTexCoord);
    const float3 viewDirection = normalize(cameraPosition.xyz - input.worldPos);
    // What of the fragment is there (panda/coverage.hlsli), decided once: the cutout of the
    // texture, and a card seen edge-on dissolves.
    if (tex.a < alphaCutoff ||
        viewFadeDissolves(
            viewFade, viewDirection, ddx(input.worldPos), ddy(input.worldPos), baseColorTexture,
            input.fragTexCoord, ddx(input.fragTexCoord), ddy(input.fragTexCoord)
        )) {
        discard;
    }

    // The card normal does NOT take part in lighting: the billboards of a tuft are turned in all
    // directions, and a per-card dot(N, L) tinted them in different shades — the eye picked out
    // separate planes. Grass is lit as a FIELD — with the world vertical as the normal (terrain
    // grass with its almost vertical normal reads the same way): the turn of a card towards the
    // sun does not affect the shade, only the height of the light above the horizon remains.
    const float3 fieldNormal = float3(0.0, 1.0, 0.0);
    // The gradient is a material one (fragColor.a = height fraction); fragColor.rgb is the
    // per-instance tint channel (field jitter, white for a single tuft); the vertex rgb takes no
    // part: it is baked by the export for external glTF viewers.
    const float3 gradient = lerp(rootColor.rgb, tipColor.rgb, input.fragColor.a);
    const float3 albedo = tintGrass(baseColorFactor.rgb * gradient * tex.rgb * input.fragColor.rgb, grassSeasonTint);

    float3 lighting = float3(0.0, 0.0, 0.0);
    // Occlusion volume: a tuft under the canopy darkens (sampled at the root).
    const float2 volume = sceneOcclusion(input.rootPos);
    if (sunDirectionIntensity.w > 0.0) {
        // Soft half-filled diffuse: grass without harsh light and shade, the shadowed side does
        // not go black. The CSM shadow is taken at the tuft ROOT (a card swaying in the wind would
        // pass through shadow edges and flicker); the normal offset points up, as for the terrain
        // grass (the card normal faces sideways, the acne comes from the ground under the tuft).
        const float shade =
            0.25 + 0.75 * saturate(dot(fieldNormal, normalize(sunDirectionIntensity.xyz)));
        // The sample is taken 0.2 m ABOVE the root: the root lies on the terrain caster, the
        // depths coincide at the edge of an atlas texel — requantization on camera movement would
        // blink the whole tuft (acne). The lift takes the point out of the depth fight.
        lighting += sunColor.rgb * sunDirectionIntensity.w * albedo * shade *
                    sunVisibility(input.rootPos + float3(0.0, 0.2, 0.0), fieldNormal, volume.y);
    }
    // The lamps of the world (panda/lighting.hlsli): what of each reaches the point, and from where.
    const int lampCount = localLightCount();
    [loop]
    for (int i = 0; i < lampCount; ++i) {
        float3 lightDirection;
        const float3 lightRadiance = localLight(i, input.worldPos, lightDirection);
        const float shade = 0.25 + 0.75 * saturate(dot(fieldNormal, lightDirection));
        lighting += lightRadiance * albedo * shade;
    }

    // The light of the sky falls on the field from above, like the sun.
    const float3 ambient = ambientLight(fieldNormal) * albedo * ambientOcclusion(volume);
    const float3 color = (ambient + lighting) * input.fragLight;

    PSOutput output;
    output.color = float4(color, 1.0);
    output.emissive = float4(0.0, 0.0, 0.0, 1.0);
    return output;
}
