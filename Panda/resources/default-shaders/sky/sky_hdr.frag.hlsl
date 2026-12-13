// The default sky draws the environment map of the world — the system texture environmentMap
// (the map the Sky of the world names, or the sky of the air the engine draws for a sky that
// names none): equirect, the top of the image is the zenith, u = atan2(z, x). The exposure is
// environmentParams.x of the environment feature (panda/environment.hlsli).
// A map shows its own sun. The sky of the air has none in it — the sun is the light of the
// world — so its disc is drawn here, where that light comes from (environmentSunDirection,
// environmentSunRadiance), and written to the emissive target: the bloom makes it glow. A
// project without the environment feature gets a plain gradient computed here: the sky never
// goes black because a feature is off.
#if PANDA_FEATURE_ENVIRONMENT
#include "panda/environment.hlsli"
#endif

// The PS input mirrors the VS output including SV_POSITION: DXBC links the stages by registers.
struct PSInput {
    float4 position : SV_POSITION;
    float3 texCoord : TEXCOORD0;
};

// Scene MRT: the second output is the emissive buffer (what the bloom makes glow: the sun).
struct PSOutput {
    float4 color : SV_Target0;
    float4 emissive : SV_Target1;
};

static const float2 invAtan = float2(0.1591549, 0.3183099);

PSOutput main(PSInput input) {
    const float3 direction = normalize(input.texCoord);
#if PANDA_FEATURE_ENVIRONMENT
    float2 uv = float2(atan2(direction.z, direction.x), asin(clamp(-direction.y, -1.0, 1.0))) * invAtan + 0.5;
    // The mip is derived from the angle per pixel, not from the uv derivatives: atan2 has a
    // discontinuity at the ±π seam, and the hardware mip selection would draw a line there.
    float2 mapSize;
    environmentMap.GetDimensions(mapSize.x, mapSize.y);
    const float radiansPerPixel = max(length(ddx(direction)), length(ddy(direction)));
    const float lod = max(log2(max(radiansPerPixel * mapSize.x * 0.15915, 1.0e-6)), 0.0);
    uv.y = environmentPoleClamp(uv.y, mapSize.y, lod);
    // The sample is linear (an sRGB texture is decoded by the hardware, .hdr is already linear
    // light): into the HDR buffer as is, the final pass does the tonemapping.
    const float3 color = environmentMap.SampleLevel(environmentMapSampler, uv, lod).rgb * environmentParams.x;
    // The disc of the sun: an edge of one pixel, a limb darker than the middle (the light of the
    // rim leaves the sun at a slant), the part under the horizon behind the land.
    float3 sun = float3(0.0, 0.0, 0.0);
    [branch]
    if (environmentSunDirection.w < 1.0) {
        const float radius = acos(environmentSunDirection.w);
        const float angle = acos(clamp(dot(direction, environmentSunDirection.xyz), -1.0, 1.0));
        const float edge = max(radiansPerPixel, 1.0e-5);
        const float inside = saturate((radius - angle) / edge + 0.5);
        [branch]
        if (inside > 0.0) {
            const float fromMiddle = saturate(angle / radius);
            const float limb = 1.0 - 0.6 * (1.0 - sqrt(1.0 - fromMiddle * fromMiddle));
            const float above = saturate(direction.y / edge + 0.5);
            sun = environmentSunRadiance.rgb * (inside * limb * above * environmentParams.x);
        }
    }
#else
    // A plain gradient (authored colors in sRGB): zenith → horizon → ground by the elevation of
    // the direction, in linear light.
    const float3 sun = float3(0.0, 0.0, 0.0);
    const float3 zenith = pow(float3(0.20, 0.42, 0.78), 2.2);
    const float3 horizon = pow(float3(0.74, 0.83, 0.92), 2.2);
    const float3 ground = pow(float3(0.34, 0.32, 0.30), 2.2);
    const float t = saturate(abs(direction.y));
    const float3 color = direction.y >= 0.0 ? lerp(horizon, zenith, sqrt(t)) : lerp(horizon * 0.8, ground, sqrt(t));
#endif

    PSOutput output;
    output.color = float4(color + sun, 1.0);
    output.emissive = float4(sun, 0.0);
    return output;
}
