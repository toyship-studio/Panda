// What the plants of a flora share, whatever draws them — the mesh of a tree, its billboard, a
// tuft of grass, the leaves a crown drops (context/vegetation.md).
#ifndef PANDA_FLORA_HLSLI
#define PANDA_FLORA_HLSLI

// The tone of one plant among its kind (brightness ±14% and a warm-cold shift of the green): a
// forest of one species does not read as clones. The lot is the place the plant stands at — the
// world XZ of its origin — so every pass that draws the plant gives it the same tone, and it
// does not jump where the mesh gives way to the billboard.
float3 instanceTint(float2 worldXZ) {
    // fmod keeps the sin argument small: fast-math sin lies at large coordinates.
    const float angle = fmod(dot(worldXZ, float2(12.9898, 78.233)), 6.2831853);
    const float h = frac(sin(angle) * 43758.5453);
    const float h2 = frac(h * 41.317 + 0.137);
    return (0.86 + 0.28 * h) * lerp(float3(1.08, 1.0, 0.86), float3(0.90, 1.0, 1.10), h2);
}

// The dormant color of a field replaces middle grey (18% linear). Preserve variations in
// brightness, including the dark roots under the tips. This is linear in albedo: the same
// operation on a baked average of a field gives the average of its tinted blades.
float3 tintGrass(float3 albedo, float4 tint) {
    [branch]
    if (tint.a <= 0.0) { return albedo; }
    const float light = dot(albedo, float3(0.2126, 0.7152, 0.0722));
    return lerp(albedo, tint.rgb * (light / 0.18), tint.a);
}

#endif
