// Crown vertex shader of foliage clusters: default_lit.vert + a weak gust sway of the
// tuft cards (the same windGustEnergy energy that drives the flutter in the veg_crown frag:
// the crown breathes in unison, the strength layers are shared).
// The sway weight is baked into COLOR_0.a (the branch base is static, the tips move);
// the card is displaced AS A WHOLE (the tuft seed id is shared by its vertices) — the quad
// does not tear.
// There is NO high-frequency flutter in the vertices (it is per-leaf and lives in the frag);
// there is also no static "lean" from the wind strength — the sway is around a slightly
// blown-off neutral (the previous vertex wind "laid down" the vegetation with a static offset).
// The fields are the block of the fragment shader (one declaration for the stages of a program:
// panda/fields/veg_crown.hlsli). windStrength = 0 (calm, impostor bake) disables the branch:
// parity with default_lit.vert.

#include "panda/draw.hlsli"

#include "panda/fields/veg_crown.hlsli"

#if PANDA_FEATURE_WIND
#include "panda/wind.hlsli"
#endif
#include "panda/season.hlsli"
#include "panda/foliage.hlsli"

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
    float fragLight : TEXCOORD4;
    // Per-instance tone jitter: written by the instanced variant, white for a single tree.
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
// Card displacement by wind (world coordinates). The normal is not touched: the card
// is displaced as a rigid body, the leaf tilt is done by the frag.
float3 crownWindOffset(float gust, float windWeight, uint id) {
    // Layer 3 is a per-card oscillation (the phase from the tuft seed): the crown does not move
    // as a monolith, the swing is larger in a gust. Wrapping the id is hash precision hygiene on
    // large trees.
    const float cardSway =
        windNoise(sceneWind.w * 2.0 + (float)(id % 512u) * 7.31, 6006.0) * 2.0 - 1.0;
    // The amplitude is SMALL (at most ~10 cm × weight): a sway around the neutral with a drift
    // along the flow; in a lull the cards spring back slightly against the wind.
    const float swing = (gust - 0.3) + cardSway * 0.3 * (0.3 + 0.7 * gust);
    return float3(sceneWind.x, 0.0, sceneWind.y) * (swing * 0.1 * windStrength * windWeight);
}
#endif

VSOutput main(VSInput input) {
    VSOutput output;
    float4 worldPos = mul(modelMtx, float4(input.position, 1.0));
    // The crown stands still in its volume: the place is taken before the wind moves the card.
    const float2 radii = crownRadiiOf(
        meshBoxHalf, mul(modelMtx, float4(1.0, 0.0, 0.0, 0.0)).xyz, mul(modelMtx, float4(0.0, 1.0, 0.0, 0.0)).xyz,
        mul(modelMtx, float4(0.0, 0.0, 1.0, 0.0)).xyz
    );
    output.crownRadii = radii;
    output.crownPoint = crownPlace(worldPos.xyz, mul(modelMtx, float4(meshBoxCenter.xyz, 1.0)).xyz, radii);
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
    output.worldNormal = normalize(mul((float3x3) modelMtx, input.normal));
    output.fragTexCoord = input.texCoord;
    output.fragTint = float3(1.0, 1.0, 1.0);
    output.fragLight = input.light;
    output.fragGust = gust;
    output.fragCard = input.id;
    output.fragYear = seasonTreeYear(mul(modelMtx, float4(0.0, 0.0, 0.0, 1.0)).xz);
    return output;
}
