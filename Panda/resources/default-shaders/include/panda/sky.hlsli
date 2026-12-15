// A sky shader — the material a Sky component names (context/lighting.md, "The sky") — answers
// one question: the light that comes from a direction. The engine draws it twice, with one
// program: as the background of a view (a cube around the camera) and into the environment map
// of the world — what surfaces reflect, and the light of the sky baked for the lit shaders.
// skyDrawsMap() tells which. A sky shader is a pair of files like any shader of a project:
//
//   sky.vert.hlsl                              sky.frag.hlsl
//   #include "panda/sky.hlsli"                 #include "panda/sky.hlsli"
//   SkyPixel main(SkyVertex input) {           cbuffer MATERIAL_FIELDS { float4 zenith; }; // @color
//       return skyVertex(input);               SkyOutput main(SkyPixel input) {
//   }                                              const float3 direction = skyDirection(input.ray);
//                                                  ...
//                                                  return skyOutput(light, glow);
//                                              }
//
// What a sky is given (the block PANDA_SKY, generated from Panda::SkyUbo, and the time):
//   skyDirection(ray) — the unit direction (world) of the pixel;
//   skySun.xyz        — toward the main sun (unit, world), also when it is off or under the
//                       horizon: a sky of the night follows it too; skySun.w — 1 when the world
//                       has a main sun, else 0 (and xyz is straight up);
//   skySunLight.rgb   — the light of the sun: its color × intensity, linear; skySunLight.w — its
//                       intensity alone, the color aside (a sky that colors its sun by its own
//                       air, as the sun is seen through it, takes the strength from here); 0 when
//                       the sun is off;
//   frameTime.x       — seconds (panda/frame.hlsli); and its own fields.
// What it gives (skyOutput): the light from the direction — linear, as bright as it is: a sun
// of 1 lights a white surface facing it with 1 — and a glow: what only the eye sees and the
// bloom takes, the disc of a sun. The map leaves the glow out: the light of the sun comes to the
// world from its light component, and a disc in the map would light everything once more.
//
// The map is the same light at a third of a degree per texel, drawn again only when the sky has
// changed (its fields, its textures, its shader) or its sun has moved — not with the time. A sky
// too costly for every pixel of every frame (one that sums the air along a ray) computes itself
// only into the map and shows the map in a view (environmentMap of panda/environment.hlsli, with
// the environment feature), drawing in the view only what must be sharp — the disc. While the
// map is drawn, the scene gives a sky nothing: the environment map and its light are black.
#include "panda/blocks/sky.hlsli"
#include "panda/draw.hlsli"
#include "panda/frame.hlsli"

struct SkyVertex {
    float3 position : POSITION;
};

// The PS input mirrors the VS output including SV_POSITION: DXBC links the stages by registers. A
// sky with an output of its own (values its vertex computes once per draw) passes `ray` on
// unchanged and adds its own after it.
struct SkyPixel {
    float4 position : SV_POSITION;
    float3 ray : TEXCOORD0; // a direction in a view; while the map is drawn — the place (u, v) of the texel
};

// The scene MRT: the second target is what glows — the bloom reads it.
struct SkyOutput {
    float4 color : SV_Target0;
    float4 glow : SV_Target1;
};

// True while the environment map of the world is drawn, false in a view.
bool skyDrawsMap() {
    return skyParams.x > 0.5;
}

SkyPixel skyVertex(SkyVertex input) {
    SkyPixel output;
    output.position = mul(projViewMtx, mul(modelMtx, float4(input.position, 1.0)));
    output.ray = input.position;
    return output;
}

// The direction a pixel looks along: through the cube in a view; of the texel while the map is
// drawn (the layout of every environment map: the top row is the zenith, u = atan2(z, x) / 2π +
// 0.5).
float3 skyDirection(float3 ray) {
    [branch]
    if (skyDrawsMap()) {
        const float around = (ray.x - 0.5) * 6.28318530718;
        const float elevation = (0.5 - ray.y) * 3.14159265359;
        return float3(cos(elevation) * cos(around), sin(elevation), cos(elevation) * sin(around));
    }
    return normalize(ray);
}

// The light from the direction and the glow of the pixel (both linear).
SkyOutput skyOutput(float3 light, float3 glow) {
    SkyOutput output;
    const float3 seen = skyDrawsMap() ? float3(0.0, 0.0, 0.0) : glow;
    output.color = float4(light + seen, 1.0);
    output.glow = float4(seen, 0.0);
    return output;
}
