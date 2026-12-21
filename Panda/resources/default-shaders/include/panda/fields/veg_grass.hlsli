// MATERIAL_FIELDS of the Vegetation Grass template (vegGrassMaterial in StaticResources.cpp): the
// lit set, then the fields of the grass. Every shader a grass material is bound to declares the
// block through this file — veg_grass.frag, veg_grass.vert and veg_grass_instanced.vert — so the
// stages of a program cannot disagree about it.
cbuffer MATERIAL_FIELDS {
#include "panda/fields/lit.hlsli"
    // Dissolve of the cards turned edge-on to the camera (0 — off). The name is the shared muting
    // contract: the impostor bake zeroes viewFade by name.
    float viewFade;
    // Wind (the vertex shader). Strength and gustiness are SYSTEM fields (the engine sets the
    // same-named fields of every material from the wind of the world, SceneWind); the direction
    // and the phases come from PANDA_WIND. The three-layer model is shared with the foliage and
    // the terrain grass.
    float windStrength;
    float windGustiness;
    // The gradient of a tuft from the root to the tip (a dark root gives volume), by the height
    // fraction COLOR_0.a (COLOR fields: linear here).
    float4 rootColor;
    float4 tipColor;
    // Per-tuft dissolve towards the far boundary of the flora layer (x — start, y — end, m from the
    // camera). The template default is "do not fade out"; the terrain sets it as a runtime field.
    float4 grassFade;
    float4 grassSeasonTint; // runtime, shared with the distant field (panda/flora.hlsli)
};
