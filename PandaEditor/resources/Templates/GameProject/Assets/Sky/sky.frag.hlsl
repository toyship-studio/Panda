// The sky of the project: a gradient from the horizon to the zenith over a ground, lit by the sun
// of the world. It follows the sun: the day is as bright as the sun is high, the horizon around a
// low sun takes the color of a sunset, a sun under the horizon leaves the night. The colors are
// fields of sky.mat; the light itself is this file — the project's own, to change or to replace
// (panda/sky.hlsli tells what a sky is given and what it gives).
#include "panda/sky.hlsli"

cbuffer MATERIAL_FIELDS {
    float4 zenith;    // @color the sky overhead
    float4 horizon;   // @color the sky at the horizon
    float4 ground;    // @color under the horizon
    float4 sunset;    // @color the horizon around a low sun
    float4 night;     // @color the sky when the sun has set
    float brightness; // the sky beside its sun: 0.3 — a clear day
    float sunSize;    // the disc of the sun across, degrees; 0 — none
};

SkyOutput main(SkyPixel input) {
    const float3 direction = skyDirection(input.ray);
    const float3 toSun = skySun.xyz;
    // A world without a sun has the sky of a white one, high.
    const float3 sunLight = skySun.w > 0.5 ? skySunLight.rgb : float3(1.0, 1.0, 1.0);
    const float day = smoothstep(-0.1, 0.15, toSun.y); // 1 — the sun is up, 0 — the night
    const float low = 1.0 - smoothstep(0.0, 0.4, toSun.y);
    const float facing = saturate(dot(direction, toSun));
    const float up = saturate(direction.y);
    const float aboveGround = smoothstep(-0.02, 0.0, direction.y);
    const float3 sunColor = lerp(float3(1.0, 1.0, 1.0), sunset.rgb, low); // the air reddens a low sun

    float3 sky = lerp(horizon.rgb, zenith.rgb, pow(up, 0.5));
    sky = lerp(sky, sunset.rgb, low * pow(facing, 2.0) * (1.0 - pow(up, 0.35)));
    sky += sunColor * (pow(facing, 8.0) * 0.3 + pow(facing, 64.0) * 0.8); // the bright air around the sun
    sky = lerp(ground.rgb, sky, aboveGround);
    const float3 dark = night.rgb * lerp(0.3, 1.0, aboveGround); // the ground of a night is darker than its sky
    const float3 light = sky * brightness * day * sunLight + dark * (1.0 - day);

    // The disc: only the eye sees it and the bloom takes it (the map leaves it out — the sun
    // lights the world by its light component).
    float3 disc = float3(0.0, 0.0, 0.0);
    [branch]
    if (sunSize > 0.0 && skySun.w > 0.5) {
        const float radius = radians(sunSize * 0.5);
        const float angle = acos(clamp(dot(direction, toSun), -1.0, 1.0));
        disc = sunColor * sunLight * 30.0 * (1.0 - smoothstep(radius * 0.8, radius, angle)) *
               smoothstep(-0.01, 0.01, direction.y);
    }
    return skyOutput(light, disc);
}
