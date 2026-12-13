// The fog of a world (Panda::FogRenderer, "skyComponent.fog" of .world): an exponential height
// fog over the finished scene, in linear HDR. The density of the air falls with the height
// (halving every heightFalloff meters), so the amount of air along the view ray has a closed
// form. The fog is lit by the world: it shows the sky of the world just over the horizon in the
// direction of the view and glows around the sun, and it is dark where the light of the world
// does not come — under a canopy, as the Occlusion Volume tells.

#if PANDA_FEATURE_LIGHTS
#    include "panda/lights.hlsli"
#endif
#if PANDA_FEATURE_ENVIRONMENT
#    include "panda/environment.hlsli"
#endif
#if PANDA_FEATURE_OCCLUSION
#    include "panda/occlusion.hlsli"
#endif
#include "panda/view.hlsli"

cbuffer FOG_PASS {
    float4x4 inverseViewProj;
    float4 density;  // x — density at the base height (1/m), y — ln 2 / heightFalloff (0 — uniform), z — base height, w — start distance
    float4 fogColor; // rgb — tint, a — sun scatter
    float4 params;   // x — max opacity, y — 1: the sky is fogged, z — 1: depth is -1..1, w — 1: rows go bottom-up
};

Texture2D inputTexture;
SamplerState inputTextureSampler;
Texture2D depthTexture;
SamplerState depthTextureSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float2 fragTexCoord : TEXCOORD0;
};

static const float SKY_DISTANCE = 1.0e5; // the sky is behind this much air (m)
// The sky the fog shows: this high over the horizon (the cosine and the sine of 5 degrees).
static const float2 HORIZON = float2(0.9962, 0.0872);
static const int SHADE_STEPS = 8; // the places along a ray where the Occlusion Volume is asked

// The Henyey-Greenstein phase: how much of the sun's light the fog turns towards the eye.
float phase(float cosine, float g) {
    const float g2 = g * g;
    return (1.0 - g2) / (12.5663706 * pow(max(1.0 + g2 - 2.0 * g * cosine, 1.0e-4), 1.5));
}

// How much of what is behind it the fog between the eye and a distance along a ray hides.
// The air along the ray: density(h) = d0 * exp(-k (h - base)), integrated over the distance.
float fogTo(float3 origin, float3 direction, float distance) {
    const float way = max(distance - density.w, 0.0);
    const float k = density.y;
    const float startHeight = origin.y + direction.y * density.w - density.z;
    const float slope = k * direction.y * way;
    // (1 - exp(-x)) / x, with its limit 1 at x = 0 (a level ray, a uniform fog).
    const float along = abs(slope) > 1.0e-4 ? (1.0 - exp(-slope)) / slope : 1.0 - slope * 0.5;
    return 1.0 - exp(-density.x * exp(-clamp(k * startHeight, -40.0, 40.0)) * way * along);
}

float4 main(PSInput input) : SV_Target0 {
    const float2 uv = input.fragTexCoord;
    const float4 scene = inputTexture.SampleLevel(inputTextureSampler, uv, 0.0);
    const float depth = depthTexture.SampleLevel(depthTextureSampler, uv, 0.0).r;
    const bool sky = (params.z > 0.5 ? depth * 0.5 + 0.5 : depth) >= 0.99999;
    if (sky && params.y < 0.5) { return scene; }

    // The point of the world behind the pixel.
    const float2 ndc = float2(uv.x * 2.0 - 1.0, (params.w > 0.5 ? uv.y : 1.0 - uv.y) * 2.0 - 1.0);
    const float4 clip = float4(ndc, params.z > 0.5 ? depth * 2.0 - 1.0 : depth, 1.0);
    // A point of the near plane gives the direction of the ray also for the sky, whose own point
    // is at the limit of the depth.
    const float4 nearPoint = mul(inverseViewProj, float4(ndc, params.z > 0.5 ? -1.0 : 0.0, 1.0));
    const float4 farPoint = mul(inverseViewProj, clip);
    const float3 origin = cameraPosition.xyz;
    const float3 toPoint = farPoint.xyz / farPoint.w - origin;
    const float3 direction = sky ? normalize(nearPoint.xyz / nearPoint.w - origin) : normalize(toPoint);
    const float distance = sky ? SKY_DISTANCE : length(toPoint);

    const float hidden = fogTo(origin, direction, distance);
    const float opacity = min(hidden, params.x);
    if (opacity <= 0.0) { return scene; }

    // How much of the light of the sky (x) and of the sun (y) comes to the fog of the ray: every
    // stretch of the ray weighs as much as its fog hides. The steps grow with the distance — the
    // air next to the eye is the one seen in detail — and past the volume the air is open.
    float2 reached = float2(1.0, 1.0);
#if PANDA_FEATURE_OCCLUSION
    if (occlusionWindow.w > 0.0) {
        const float reach = min(distance, occlusionFocus.z + length(origin.xz - occlusionFocus.xy));
        float2 sum = float2(0.0, 0.0);
        float before = 0.0;
        for (int index = 0; index < SHADE_STEPS; ++index) {
            const float begin = float(index) / float(SHADE_STEPS);
            const float end = float(index + 1) / float(SHADE_STEPS);
            const float upTo = fogTo(origin, direction, reach * end * end);
            const float3 place = origin + direction * (reach * 0.5 * (begin * begin + end * end));
            sum += volumeOcclusion(place) * (upTo - before);
            before = upTo;
        }
        reached = (sum + (hidden - before)) / max(hidden, 1.0e-6);
    }
#endif

    // The light the fog scatters towards the eye. From the sky: the sky of the world just over
    // the horizon in the direction of the view (the narrowest lobe of the baked environment
    // light), so a far thing dissolves into the sky that is behind it. A ray that goes steeply up
    // or down has no direction along the horizon: it takes the sky as a whole (the widest lobe,
    // from above).
    float3 light = float3(0.5, 0.5, 0.5);
#if PANDA_FEATURE_LIGHTS
    light = ambientColorIntensity.rgb * ambientColorIntensity.a;
#endif
#if PANDA_FEATURE_ENVIRONMENT
    if (environmentParams.z > 0.5) {
        const float2 heading = direction.xz / max(length(direction.xz), 1.0e-4);
        const float3 low = float3(heading.x * HORIZON.x, HORIZON.y, heading.y * HORIZON.x);
        const float3 whole = environmentTile(4, float2(0.5, 0.0));
        light = lerp(environmentTile(0, environmentUv(low)), whole, smoothstep(0.7, 1.0, abs(direction.y))) * environmentParams.x;
    }
#endif
    light *= fogColor.rgb * reached.x;
#if PANDA_FEATURE_LIGHTS
    // From the sun: forward scattering, a glow around the sun that widens with the fog.
    const float towardsSun = dot(direction, normalize(sunDirectionIntensity.xyz));
    light += sunColor.rgb * sunDirectionIntensity.w * phase(towardsSun, 0.6) * fogColor.a * reached.y;
#endif
    return float4(lerp(scene.rgb, light, opacity), scene.a);
}
