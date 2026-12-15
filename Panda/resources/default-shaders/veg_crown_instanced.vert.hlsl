// Instanced variant of the crown vertex shader (terrain flora draws trees as instances):
// default_lit_instanced.vert + the same scene wind as in veg_crown.vert — see the comments
// there (the energy is shared with the frag, the weight is in COLOR_0.a, the card is displaced
// as a whole, windStrength = 0 disables the branch).

#include "panda/draw.hlsli"
#include "panda/instance.hlsli"

#include "panda/fields/veg_crown.hlsli"

#if PANDA_FEATURE_WIND
#include "panda/wind.hlsli"
#endif
#include "panda/season.hlsli"
#include "panda/foliage.hlsli"
#include "panda/flora.hlsli"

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
    float fragLight : TEXCOORD4;
    // Per-instance tone jitter (the vertex color is no longer a color but parameters —
    // the tint rides in a separate varying, the frag multiplies the albedo).
    nointerpolation float3 fragTint : TEXCOORD6;
    // Gust energy (wind layers 1+2) — smooth over the world, computed here once
    // per card, not per pixel (the frag keeps only the per-leaf flutter for itself).
    float fragGust : TEXCOORD7;
    // The card: a leaf of the tile has a lot of its own on every card that shows it (seasons).
    nointerpolation uint fragCard : TEXCOORD8;
    // The year of this tree: the year of the world shifted by the lot of its place.
    nointerpolation float fragYear : TEXCOORD9;
    // The crown as a volume (panda/foliage.hlsli): the place of the vertex in the space of the
    // crown and the radii of the crown (m; zero — the mesh has no box, no volume).
    float3 crownPoint : TEXCOORD3;
    nointerpolation float2 crownRadii : TEXCOORD5;
};

#if PANDA_FEATURE_WIND
float3 crownWindOffset(float gust, float windWeight, uint id) {
    const float cardSway =
        windNoise(sceneWind.w * 2.0 + (float)(id % 512u) * 7.31, 6006.0) * 2.0 - 1.0;
    const float swing = (gust - 0.3) + cardSway * 0.3 * (0.3 + 0.7 * gust);
    return float3(sceneWind.x, 0.0, sceneWind.y) * (swing * 0.1 * windStrength * windWeight);
}
#endif

VSOutput main(VSInput input) {
    VSOutput output;
    // The rows of the instance matrix are its columns (panda/instance.hlsli): mul(row-vector, M^T)
    // is equivalent to M * v.
    const float4x4 instMtx = instanceMatrix(input);
    float4 localPos = mul(float4(input.position, 1.0), instMtx);
    float3 localNormal = mul(input.normal, (float3x3) instMtx);
    float4 worldPos = mul(modelMtx, localPos);
    // The crown stands still in its volume: the place is taken before the wind moves the card.
    const float2 radii = crownRadiiOf(
        meshBoxHalf, mul(modelMtx, float4(instMtx[0].xyz, 0.0)).xyz, mul(modelMtx, float4(instMtx[1].xyz, 0.0)).xyz,
        mul(modelMtx, float4(instMtx[2].xyz, 0.0)).xyz
    );
    output.crownRadii = radii;
    output.crownPoint = crownPlace(
        worldPos.xyz, mul(modelMtx, mul(float4(meshBoxCenter.xyz, 1.0), instMtx)).xyz, radii
    );
    float gust = 0.0;
#if PANDA_FEATURE_WIND
    [branch]
    if (windStrength > 0.001) {
        gust = windGustEnergy(worldPos.xz, windGustiness);
        worldPos.xyz += crownWindOffset(gust, input.color.a, input.id);
    }
#endif
    output.position = mul(projViewMtx, worldPos);
    output.worldPos = worldPos.xyz;
    output.worldNormal = normalize(mul((float3x3) modelMtx, localNormal));
    output.fragTexCoord = input.texCoord;
    // The tone jitter is for the trees a system scatters; trees that are entities drawn together
    // keep the tone they have alone (DrawUbo::instanceCopies).
    output.fragTint = instanceCopies.x > 0.5 ? instanceTint(mul(modelMtx, float4(instMtx[3].xyz, 1.0)).xz)
                                             : float3(1.0, 1.0, 1.0);
    output.fragLight = input.light;
    output.fragGust = gust;
    output.fragCard = input.id;
    output.fragYear = seasonTreeYear(mul(modelMtx, float4(instMtx[3].xyz, 1.0)).xz);
    return output;
}
