// The leaves a crown drops, on their way down (context/vegetation.md, "Leaf fall"): a pass of
// its own over the crown material — its block of fields — so the leaves fall by the year of the
// crown, at the times its own leaves leave it, and in their colors.
//
// A leaf is a blade of four vertices. The mesh (FloraLeafFall) holds the blades a tree may have
// in the air at once: POSITION — the place in the crown the leaf of the blade is born at (the
// space of the tree), TEXCOORD0 — the corner of the blade (−1..1 across and along), id — the
// blade, COLOR0.r — the ground under the crown a blade stands for (m²). It is drawn as instances
// of the trees, with the stream the trees themselves stand by.
//
// Nothing is simulated and nothing is kept: where a leaf is, is a function of the time, the tree
// and the blade. A blade falls again and again, each time from another place of the crown, and
// on each fall it carries a leaf or stays empty: as many carry one as fast as the crown sheds at
// the year of the tree (seasonShedding — the same lots the leaves of the crown leave it by). So
// the fall begins when the first leaves go from the crown, is thickest when it sheds fastest —
// seasonFallDensity leaves over a square meter of its ground then — and ends with the last one.
//
// The ground is not known here, and needs not be: a leaf goes on falling under the origin of its
// tree — the ground the tree stands on — and the land hides it where it really is, on a slope
// as on the level.

#include "panda/draw.hlsli"
#include "panda/frame.hlsli"
#include "panda/view.hlsli"

#include "panda/fields/veg_crown.hlsli"

#if PANDA_FEATURE_WIND
#include "panda/wind.hlsli"
#endif
#include "panda/season.hlsli"
#include "panda/flora.hlsli"

// How far from the camera a falling leaf is drawn, per meter of its length: it goes out while it
// is still a pixel or two of the picture (two at the far end in a picture of 1080 lines and a
// view of 60°) — farther it would twinkle. The leaves go out one by one over the last third of
// it, each at a distance of its own. FloraLeafFall::reach() gathers the trees by the same rule.
static const float LEAF_FALL_RANGE = 500.0;
// How far under the origin of the tree a leaf goes on falling, per meter of the size of the tree:
// the ground of a slope is lower than the origin on one side of the crown.
static const float LEAF_FALL_SINK = 3.0;
// How fast the wind carries a leaf at the full strength of the wind and its mean energy (m/s),
// and how far from its place in the crown it may take it (m): FloraLeafFall::DRIFT, the trees of
// the pass are gathered with that margin.
static const float LEAF_FALL_DRIFT = 3.0;
static const float LEAF_FALL_DRIFT_REACH = 20.0;
// The width of a blade against its length.
static const float LEAF_FALL_WIDTH = 0.7;

struct VSInput {
    float3 position : POSITION;
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float light : TEXCOORD1;
    uint id : TEXCOORD2;
    // Instance data (second vertex stream, per-instance step): the columns of the transform of
    // the tree (glm column-major). The locations continue the vertex ones.
    float4 iModel0 : TEXCOORD3;
    float4 iModel1 : TEXCOORD4;
    float4 iModel2 : TEXCOORD5;
    float4 iModel3 : TEXCOORD6;
};

struct VSOutput {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 bladeNormal : TEXCOORD1; // of the plane of the blade
    float3 bladeAcross : TEXCOORD2; // the unit direction across it: the blade is bent about its midrib
    float2 blade : TEXCOORD3;       // the place on the blade: x across, y from the stalk to the tip, −1..1
    nointerpolation float3 leafColor : TEXCOORD4;
};

// Four lots, each uniform in 0..1, from two words.
float4 lotsOf(uint first, uint second) {
    return float4(float(first & 65535u), float(first >> 16u), float(second & 65535u), float(second >> 16u)) / 65535.0;
}

VSOutput main(VSInput input) {
    VSOutput output;
    // A blade that is not in the air: all its corners at one point out of the view.
    output.position = float4(2.0, 2.0, 2.0, 1.0);
    output.worldPos = float3(0.0, 0.0, 0.0);
    output.bladeNormal = float3(0.0, 1.0, 0.0);
    output.bladeAcross = float3(1.0, 0.0, 0.0);
    output.blade = input.texCoord;
    output.leafColor = float3(0.0, 0.0, 0.0);
    if (seasonal == 0u || seasonFallDensity <= 0.0) { return output; }

    // The rows of the assembled matrix = the glm columns → this is the transposed instance matrix;
    // mul(row-vector, M^T) is equivalent to M * v.
    const float4x4 instMtx = float4x4(input.iModel0, input.iModel1, input.iModel2, input.iModel3);
    // The tree: where it stands — its origin is on the ground — and its size.
    const float3 base = mul(modelMtx, float4(input.iModel3.xyz, 1.0)).xyz;
    const float treeScale = length(mul(modelMtx, float4(input.iModel1.xyz, 0.0)).xyz);

    // How fast the tree sheds at its year — a grove does not shed in step — and how many of its
    // blades carry a leaf at the fastest: the density asked for over the ground a blade stands for,
    // the tree as large as it stands.
    float shareB;
    const float shedding = seasonShedding(frac(seasonTreeYear(base.xz)), shareB);
    const float carry = shedding * saturate(seasonFallDensity * input.color.r * treeScale * treeScale);
    if (carry <= 0.0) { return output; }

    const uint tree =
        seasonHash((uint(int(floor(base.x * 8.0))) * 73856093u) ^ (uint(int(floor(base.z * 8.0))) * 19349663u));
    const uint bladeWord = seasonHash(input.id * 2246822519u + tree);
    const float4 lots = lotsOf(bladeWord, seasonHash(bladeWord));

    // One fall: from the place in the crown down past the origin of the tree, at the steady speed
    // of a thing the air holds. The falls of a blade follow one another.
    float3 born = input.position;
    const float height = mul(modelMtx, mul(float4(born, 1.0), instMtx)).y - base.y;
    const float speed = lerp(0.9, 1.5, lots.x);
    const float duration = (max(height, 0.0) + LEAF_FALL_SINK * treeScale) / speed;
    const float falls = frameTime.x / duration + lots.y;
    const float fall = floor(falls);
    const float age = (falls - fall) * duration; // seconds since the leaf left its twig
    const uint fallWord = seasonHash(bladeWord ^ (uint(fall) * 2654435769u));
    const float4 fallLots = lotsOf(fallWord, seasonHash(fallWord));
    // This fall the blade carries a leaf of the tree, or none; the leaf is of color B by the
    // share of those among the leaves that fall now.
    const uint leafWord = seasonHash(fallWord ^ 0x9E3779B9u);
    const float4 leafLots = lotsOf(leafWord, seasonHash(leafWord));
    if (leafLots.x >= carry) { return output; }
    const float3 leafColor = (leafLots.y < shareB ? seasonColorB.rgb : seasonColorA.rgb) * (0.8 + 0.4 * leafLots.z);

    // Each fall begins at another place: the place of the blade turned about the vertical through
    // the middle of the crown (the box of the mesh is the box of the places).
    const float turn = fallLots.x * 6.2831853;
    const float2 fromMiddle = born.xz - meshBoxCenter.xz;
    born.xz = meshBoxCenter.xz + float2(
        fromMiddle.x * cos(turn) - fromMiddle.y * sin(turn), fromMiddle.x * sin(turn) + fromMiddle.y * cos(turn)
    );
    float3 place = mul(modelMtx, mul(float4(born, 1.0), instMtx)).xyz;
    place.y -= speed * age;

    // It rocks from side to side as it goes and wanders off: two swings across each other, of
    // lengths of their own, from nothing at the twig; a swing lifts the leaf a little at its ends.
    const float sway = age * lerp(1.6, 2.6, fallLots.y) + fallLots.z * 6.2831853;
    const float reach = lerp(0.25, 0.6, lots.z) * saturate(age / 1.2);
    const float heading = fallLots.w * 6.2831853 + age * 0.5;
    const float2 swing = float2(cos(heading), sin(heading));
    place.xz += (swing * sin(sway) + float2(-swing.y, swing.x) * (0.6 * sin(sway * 0.43 + lots.w * 6.2831853))) * reach;
    place.y += 0.3 * reach * sin(sway) * sin(sway);

#if PANDA_FEATURE_WIND
    // The wind carries it — the farther, the longer it has been in the air; faster in a gust.
    [branch]
    if (windStrength > 0.001) {
        const float gust = windGustEnergy(place.xz, windGustiness);
        const float drift = windStrength * LEAF_FALL_DRIFT * (0.4 + 1.2 * gust) * age;
        // Far in a gale, never past the reach.
        place.xz += sceneWind.xy * (LEAF_FALL_DRIFT_REACH * (1.0 - exp(-drift / LEAF_FALL_DRIFT_REACH)));
    }
#endif

    // The leaves go out with the distance one by one, each whole: a leaf that shrank to a part of
    // a pixel would flicker.
    const float leafLength = seasonLeafSize * treeScale * lerp(0.75, 1.25, lots.z);
    const float range = LEAF_FALL_RANGE * leafLength * lerp(0.65, 1.0, fallLots.y);
    const float3 toCamera = cameraPosition.xyz - place;
    if (dot(toCamera, toCamera) > range * range) { return output; }

    // The blade lies along a level line that slowly turns, and rolls about it: most leaves rock
    // with their swings, the rest spin all the way down.
    const float3 along = normalize(float3(swing.x, 0.35 * sin(sway * 0.7), swing.y));
    const float3 level = normalize(cross(float3(0.0, 1.0, 0.0), along));
    const float3 upward = cross(along, level);
    const float roll = lots.w < 0.35 ? age * lerp(3.0, 8.0, fallLots.z) : 1.1 * sin(sway);
    const float3 across = level * cos(roll) + upward * sin(roll);

    // It comes out of the crown small and goes under the ground small: no leaf pops.
    const float shown = saturate(age / 0.3) * saturate((duration - age) / 0.3);
    const float halfLength = 0.5 * leafLength * shown;
    place += along * (input.texCoord.y * halfLength) + across * (input.texCoord.x * halfLength * LEAF_FALL_WIDTH);

    output.position = mul(projViewMtx, float4(place, 1.0));
    output.worldPos = place;
    output.bladeNormal = cross(across, along);
    output.bladeAcross = across;
    output.leafColor = leafColor * instanceTint(base.xz);
    return output;
}
