// The seasons of deciduous foliage (context/vegetation.md, "Seasons"): a leaf opens in spring,
// turns into one of two autumn colors and falls, every leaf at its own time of the year.
// The season fields are material fields, so the block that has them is declared before this file
// (the crown: panda/fields/veg_crown.hlsli — seasonPhase, seasonal and the times, shares and
// colors named season*; their meaning is written there). The shader also binds a leaf map
// laid out as its foliage tile: r — the id of the leaf a texel belongs to (1..255), 0 — wood,
// which no season touches. A material without a map binds white: the whole card is one leaf, so
// a tree of plain cutout cards sheds them card by card.

// What the season leaves of a pixel of foliage.
struct LeafSeason {
    float coverage;   // the share of what the pixel shows that is on the tree now: it scales the alpha
    float turned;     // 0 — green .. 1 — in the autumn color (the leaves that are there)
    float3 color;     // their autumn color (linear)
    float wood;       // how far the filtered color goes to the wood: the share the fallen leaves had in it
    float3 woodColor; // the color of the wood in the footprint of the pixel (linear)
};

uint seasonHash(uint value) {
    const uint state = value * 747796405u + 2891336453u;
    const uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

// The year of one tree (a vertex shader passes it on, the same for the whole tree): the year of the
// world, shifted by the lot of the place the tree stands at — a grove does not turn in step.
float seasonTreeYear(float2 baseXZ) {
    // fmod keeps the sin argument small (fast-math sin lies at large coordinates).
    const float angle = fmod(dot(baseXZ, float2(41.3171, 17.9263)), 6.2831853);
    const float lot = frac(sin(angle) * 24634.6345);
    return seasonPhase + (lot - 0.5) * seasonTreeSpread;
}

// One leaf at `year` (0..1): x — 1 when it is on the tree, y — how far it has turned; `color` — its
// autumn color. The same leaf of a tile lives on every card that shows the tile and has its own
// lots on each.
float2 seasonLeafState(uint id, uint card, float year, out float3 color) {
    // Four lots of the leaf, each uniform in 0..1.
    const uint first = seasonHash(id ^ (card * 2654435769u));
    const uint second = seasonHash(first);
    const float4 lots = float4(
        float(first & 65535u), float(first >> 16u), float(second & 65535u), float(second >> 16u)
    ) / 65535.0;
    const bool colorB = lots.y < seasonColorBShare;
    const float turnAt = lerp(seasonTurnStart, seasonTurnEnd, lots.x);
    const float turnLength = max(seasonTurnLength, 1.0e-4);
    const float hold = (colorB ? seasonHoldB : seasonHoldA) * (1.0 + seasonHoldSpread * (lots.z * 2.0 - 1.0));
    const float fallAt = turnAt + turnLength + max(hold, 0.0);
    const float openAt = lerp(seasonLeafOutStart, seasonLeafOutEnd, lots.w);
    color = (colorB ? seasonColorB.rgb : seasonColorA.rgb) * (0.8 + 0.4 * lots.z);
    // The leaf of this year: from the day it opens to the day it falls.
    if (year >= openAt) { return float2(year < fallAt ? 1.0 : 0.0, saturate((year - turnAt) / turnLength)); }
    // Before that the leaf of the last year may still hold on, turned; the new one pushes it off.
    return float2(year + 1.0 < fallAt ? 1.0 : 0.0, 1.0);
}

// colorMap — the color tile of the foliage (the wood between fallen leaves takes its color from
// it); uvDx, uvDy — the derivatives of uv, taken before any discard; card — the id of the card;
// treeYear — seasonTreeYear of the tree.
LeafSeason leafSeason(
    Texture2D leafMap, Texture2D colorMap, float2 uv, float2 uvDx, float2 uvDy, uint card, float treeYear
) {
    LeafSeason season;
    season.coverage = 1.0;
    season.turned = 0.0;
    season.color = float3(1.0, 1.0, 1.0);
    season.wood = 0.0;
    season.woodColor = float3(0.0, 0.0, 0.0);
    if (seasonal == 0u) { return season; } // an evergreen
    // Summer: every leaf is open and none has begun to turn — there is nothing to read.
    const float year = frac(treeYear);
    if (year >= seasonLeafOutEnd && year < seasonTurnStart) { return season; }
    // The ids are read unfiltered, at texels of the mip the pixel sees: a leaf comes and goes as
    // a whole, and the pattern is pinned to the foliage at any distance. Near, a pixel is one
    // texel — one leaf or the wood. Far, it is several leaves and the wood between them, and the
    // filtered color and alpha hold them all: four texels of the footprint say what share of
    // that is still on the tree.
    float2 mapSize;
    leafMap.GetDimensions(mapSize.x, mapSize.y);
    const float2 dx = uvDx * mapSize;
    const float2 dy = uvDy * mapSize;
    const float mip = 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1.0));
    const float cell = exp2(floor(mip));
    const float2 origin = floor(uv * mapSize / cell) * cell;
    const int tapCount = cell < 2.0 ? 1 : 4;
    float leaves = 0.0;
    float present = 0.0;
    float turned = 0.0;
    float3 color = float3(0.0, 0.0, 0.0);
    float2 woodTexel = float2(0.0, 0.0);
    for (int tap = 0; tap < tapCount; tap++) {
        // The centers of the four quarters of the footprint (of the texel itself when it is one).
        const float2 quarter = float2(float(tap & 1), float(tap >> 1)) * 0.5 + 0.25;
        const float2 texel = clamp(origin + quarter * cell, float2(0.0, 0.0), mapSize - 1.0);
        const uint id = uint(leafMap.Load(int3(int2(texel), 0)).r * 255.0 + 0.5);
        if (id == 0u) {
            woodTexel = texel;
            continue;
        }
        float3 leafColor;
        const float2 state = seasonLeafState(id, card, year, leafColor);
        leaves += 1.0;
        present += state.x;
        turned += state.x * state.y;
        color += state.x * leafColor;
    }
    if (leaves == 0.0) { return season; } // wood only
    const float taps = float(tapCount);
    const float wood = taps - leaves;
    season.coverage = (wood + present) / taps;
    if (present > 0.0) {
        season.turned = turned / present;
        season.color = color / present;
    }
    // The filtered color still holds the green of the leaves that have fallen: it goes to the
    // wood by the share they had in it (wood / taps of it was wood, wood / (wood + present) is).
    if (wood > 0.0 && present < leaves) {
        float2 colorSize;
        colorMap.GetDimensions(colorSize.x, colorSize.y);
        season.wood = 1.0 - present * taps / ((present + wood) * leaves);
        season.woodColor = colorMap.Load(int3(int2((woodTexel + 0.5) / mapSize * colorSize), 0)).rgb;
    }
    return season;
}
