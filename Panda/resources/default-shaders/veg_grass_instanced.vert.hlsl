// Instanced variant of the grass vertex shader (the Lab Field preview and the mesh layers of the
// terrain flora): default_lit_instanced.vert + the same scene wind as in veg_grass.vert — see the
// comments there (three strength layers, the weight in COLOR_0.a, windStrength=0 disables the
// branch).

#include "panda/draw.hlsli"

#include "panda/fields/veg_grass.hlsli"

#if PANDA_FEATURE_WIND
#include "panda/wind.hlsli"
#endif
#include "panda/view.hlsli" // the camera: the per-tuft dissolve by distance
#include "panda/flora.hlsli"

struct VSInput {
    float3 position : POSITION;
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float light : TEXCOORD1;
    uint id : TEXCOORD2;
    // Instance data (second vertex stream, per-instance step): the columns of the instance
    // transform matrix (glm column-major). The locations continue the vertex ones.
    float4 iModel0 : TEXCOORD3;
    float4 iModel1 : TEXCOORD4;
    float4 iModel2 : TEXCOORD5;
    float4 iModel3 : TEXCOORD6;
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
float3 grassWindOffset(float3 worldPos, float windWeight) {
    const float gust = windGustEnergy(worldPos.xz, windGustiness);
    const float flutterPhase = dot(worldPos.xz, float2(1.7, 2.3));
    const float flutter =
        (windNoise(sceneWind.w * 2.0 + flutterPhase, 6006.0) * 2.0 - 1.0) +
        (windNoise(sceneWind.w * 5.0 + flutterPhase * 1.7 + 11.3, 15015.0) * 2.0 - 1.0) * 0.5;
    const float lean = 0.22 * windStrength / (1.0 + windStrength);
    const float swing = lean * (0.55 + 0.9 * gust) + flutter * lean * (0.12 + 0.88 * gust) * 0.45;
    return float3(sceneWind.x, 0.0, sceneWind.y) * (swing * windWeight);
}
#endif

VSOutput main(VSInput input) {
    VSOutput output;
    // The rows of the assembled matrix = the glm columns → this is the transposed instance matrix;
    // mul(row-vector, M^T) is equivalent to M * v.
    float4x4 instMtx = float4x4(input.iModel0, input.iModel1, input.iModel2, input.iModel3);
    float4 localPos = mul(float4(input.position, 1.0), instMtx);
    float3 localNormal = mul(input.normal, (float3x3) instMtx);
    // Tuft root (instance position) in world space: the CSM shadow in the fragment shader + the
    // per-tuft dissolve.
    const float3 instanceRoot = float3(input.iModel3.x, input.iModel3.y, input.iModel3.z);
    const float3 rootWorld = mul(modelMtx, float4(instanceRoot, 1.0)).xyz;
    // Per-tuft dissolve towards the far boundary of the layer (as in Tuft): a stable threshold
    // from the world position of the root — tufts leave one by one, without a block step; each
    // one shrinks into its root over 15% of the fade zone before its threshold (no popping), the
    // remaining ones get smaller smoothly. The grassFade default is "do not fade out" (the Lab
    // preview, ordinary worlds); the distances are set by the terrain as a runtime field.
    float heightColor = input.color.a; // height fraction of the root→tip gradient
    [branch]
    if (grassFade.y > 0.001 && grassFade.y < 1.0e5) {
        const float cameraDistance = distance(rootWorld, cameraPosition.xyz);
        const float fadeT =
            saturate((cameraDistance - grassFade.x) / max(grassFade.y - grassFade.x, 0.001));
        const float threshold =
            frac(sin(dot(rootWorld.xz, float2(12.9898, 78.233))) * 43758.5453);
        const float sink = smoothstep(threshold - 0.15, threshold, fadeT);
        const float shrink = (1.0 - 0.35 * fadeT) * (1.0 - sink);
        localPos = float4(instanceRoot + (localPos.xyz - instanceRoot) * shrink, 1.0);
        // The shrink "sinks" the tuft into the ground: the upper part of the blade is what stays
        // visible, so the gradient is read by the ORIGINAL height (1 − shrink .. 1), not by the
        // compressed one — otherwise the shrink band darkens with the root color.
        heightColor = lerp(1.0 - shrink, 1.0, input.color.a);
    }
    float4 worldPos = mul(modelMtx, localPos);
#if PANDA_FEATURE_WIND
    [branch]
    if (windStrength > 0.001) {
        worldPos.xyz += grassWindOffset(worldPos.xyz, input.color.a);
    }
#endif
    output.position = mul(projViewMtx, worldPos);
    output.worldPos = worldPos.xyz;
    output.worldNormal = normalize(mul((float3x3) modelMtx, localNormal));
    output.fragTexCoord = input.texCoord;
    // fragColor.rgb is the TINT CHANNEL (the grass fragment shader does not read the vertex rgb):
    // jitter per tuft by the root; a is the height fraction of the gradient, as before.
    output.fragColor = float4(instanceTint(rootWorld.xz), heightColor);
    output.fragLight = input.light;
    output.fragId = input.id;
    output.rootPos = rootWorld;
    return output;
}
