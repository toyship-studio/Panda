// PANDA_WIND — the scene wind (shader feature `wind`, SceneWind): sceneWind.xy — the unit direction
// in XZ (world), z — the travel of the gust wave (m), w — the flutter phase. The phases accumulate
// on the CPU with a wrap of 3003 — a shader periodizes its noise to that (windNoise). The
// strength and the gustiness are the system material fields windStrength / windGustiness. The
// block is generated from Panda::WindUbo; with the feature off the include is a compile error.
//
// The strength of the wind at a place is three layers, the same for everything that moves in it
// — crowns, grass, the leaves a crown drops: the envelope of the whole scene (it picks up and
// dies down together), a wave of gusts that runs across the world along the flow, and the
// flutter of each thing on a phase of its own. windGustEnergy is the first two; the flutter is
// the shader's own, built from windNoise.
#include "panda/blocks/wind.hlsli"

// 1D value noise with a PERIOD of `period` cells: random nodes, a smoothstep between them — smooth
// but not periodic to the eye: a pure sine reads as machine-made waves, a white hash over time
// as jitter. The period makes the wrap of the phases seamless (it divides 3003 for a phase taken
// as is, and 3003 × the rate for a scaled one) and keeps the sin argument small.
float windNoise(float t, float period) {
    const float f = frac(t);
    const float cell = fmod(floor(t), period);
    const float a = frac(sin(cell * 12.9898) * 43758.5453);
    const float b = frac(sin(fmod(cell + 1.0, period) * 12.9898) * 43758.5453);
    return lerp(a, b, f * f * (3.0 - 2.0 * f));
}

// The energy of the wind at a place of the world, 0..1: the envelope of the whole scene (periods
// of about 6 and 15 s) and the wave of gusts that runs along the flow (11 and 21 m long), which
// deflects the strength around the envelope. `gustiness` (the system field windGustiness) sets
// both the depth of the lulls and the range of the local deviations: 0 — a steady flow of 0.5.
float windGustEnergy(float2 worldXZ, float gustiness) {
    const float envelope = lerp(0.5, smoothstep(0.15, 0.85,
        windNoise(sceneWind.w / 13.0, 231.0) * 0.65 +
        windNoise(sceneWind.w / 33.0 + 7.7, 91.0) * 0.35), gustiness);
    const float along = dot(worldXZ, sceneWind.xy) - sceneWind.z;
    const float wave = windNoise(along / 11.0, 273.0) * 0.6 +
                       windNoise(along / 21.0 + 61.8, 143.0) * 0.4;
    const float local = (smoothstep(0.2, 0.9, wave) - 0.5) * (0.4 + 0.6 * gustiness);
    return saturate(envelope + local);
}
