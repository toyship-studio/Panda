// MATERIAL_FIELDS of the Vegetation Crown template (vegCrownMaterial in StaticResources.cpp): the
// lit set, then the fields of the crown. Every shader a crown material is bound to declares the
// block through this file — veg_crown.frag, veg_crown.vert, veg_crown_instanced.vert, the shadow
// variants, the normal pass of the impostor bake (flora_imposter_normal_crown.frag) and the pass
// of the falling leaves (veg_leaf_fall) — so the stages of a program cannot disagree about it.
cbuffer MATERIAL_FIELDS {
#include "panda/fields/lit.hlsli"
    // Dissolve of the cards turned edge-on to the camera (0 — off): without it the edge reads as
    // a "glowing line". The name is a contract with the impostor bake, which mutes viewFade (8
    // ortho views would bake holes into the atlas for good).
    float viewFade;
    // Wind: a flutter of the leaf NORMAL in the fragment shader and a sway of the whole card in
    // the vertex shader. Strength and gustiness are SYSTEM fields (the engine sets the same-named
    // fields of every material from the wind of the world, SceneWind); the impostor bake mutes
    // windStrength (0 switches the branch off).
    float windStrength;  // the flutter share in calm and the amplitude in a gust
    float windGustiness; // the gust contrast: 0 — a steady flow, 1 — lulls and squalls
    float canopyNormal;  // the leaf lighting basis: 0 — the card plane, 1 — the crown volume normal
    float translucency;  // the share of the sun that comes through a blade when the sun is behind the leaf
    // Seasons (panda/season.hlsli). A time is a phase of the year: 0 — spring begins, 0.25 —
    // summer, 0.5 — autumn, 0.75 — winter; a length is a share of the year. seasonPhase is a SYSTEM
    // field: the year of the world.
    float seasonPhase;
    uint seasonal;            // 1 — the leaves live by the year, 0 — an evergreen: the year does not touch the crown
    float seasonLeafOutStart; // the first leaf opens
    float seasonLeafOutEnd;   // the last one opens
    float seasonTurnStart;    // the first leaf begins to turn
    float seasonTurnEnd;      // the last one begins
    float seasonTurnLength;   // how long a leaf takes from green to its autumn color
    float seasonColorBShare;  // the share of the leaves that take color B
    float seasonHoldA;        // how long a leaf of color A holds on once it has turned
    float seasonHoldB;        // one of color B
    float seasonHoldSpread;   // how much the hold of one leaf differs from that: 0 — none, 1 — from no hold to twice as long
    // How far the years of two trees may be apart (a tree is early or late by half of it, by the
    // lot of the place it stands at). The impostor bake mutes it: the atlas is the tree of the
    // mean year.
    float seasonTreeSpread;
    float4 seasonColorA; // the autumn colors (COLOR fields: linear here)
    float4 seasonColorB;
    // The crown as a volume of leaves (panda/foliage.hlsli): how much of the sun a meter of the
    // depth of the crown takes (1/m). The shoots that stand out towards the sun are lit, the light
    // fades on its way into the crown, and what the leaves on the way pass on (translucency) is
    // the soft light of its far side. A look, not a count of the leaves: a crown of cards has
    // several times fewer of them than the tree it stands for, and is lit as that tree is.
    // 0 — the crown is no volume: its leaves shade one another by the shadow map alone.
    float crownDensity;
    // Leaf fall (veg_leaf_fall, context/vegetation.md): the leaves the crown drops are drawn on
    // their way down, near the camera, as many as it sheds at the time. seasonFallDensity — how
    // many leaves are in the air over a square meter of the ground under the crown when it sheds
    // fastest (a crown has three per square meter of its model, spread wider on a larger tree);
    // 0 — no falling leaves. seasonLeafSize — the length of a falling leaf (m).
    float seasonFallDensity;
    float seasonLeafSize;
};
