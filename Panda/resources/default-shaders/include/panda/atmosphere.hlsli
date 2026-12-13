// The air of the Earth: the model behind the sky of a world that shows no map (Panda::AtmosphereSky,
// context/lighting.md, "The sky of the air"). The passes of the engine that draw that sky share
// it; nothing here declares a block or a texture of its own.
//
// Lengths are kilometers. The planet is a sphere around the origin: a point is known by its
// distance from the center `r`, a direction by the cosine `mu` of its angle with the vertical of
// the point. What a kilometer of the air does to light is the published data of the Earth
// (Bruneton and Neyret 2008, Hillaire 2020). The molecules scatter the blue most (Rayleigh) and
// thin out with the height, by half every 5.5 km. The haze — dust, moisture — scatters every
// color alike and mostly forward (Mie), takes some of the light for itself, and lies low. The
// ozone, a layer around 25 km, only takes light away, the green most: it keeps the sky of a low
// sun blue. The same numbers live in Panda/Renderer/Atmosphere.cpp, which tells the scene what
// is left of the sun on its way down.

static const float ATMOSPHERE_PI = 3.14159265359;
static const float ATMOSPHERE_GROUND = 6360.0; // the radius of the planet
static const float ATMOSPHERE_TOP = 6460.0;    // … and of the top of its air
static const float3 ATMOSPHERE_RAYLEIGH = float3(5.802e-3, 13.558e-3, 33.1e-3); // scattered per km at the ground
static const float ATMOSPHERE_RAYLEIGH_HEIGHT = 8.0; // the density falls e times every this many km
static const float ATMOSPHERE_MIE_SCATTERING = 3.996e-3;
static const float ATMOSPHERE_MIE_ABSORPTION = 4.40e-3;
static const float ATMOSPHERE_MIE_HEIGHT = 1.2;
static const float ATMOSPHERE_MIE_FORWARD = 0.8; // how much of the haze's light keeps its way
static const float3 ATMOSPHERE_OZONE = float3(0.650e-3, 1.881e-3, 0.085e-3); // absorbed per km in the middle of the layer
static const float ATMOSPHERE_OZONE_CENTER = 25.0;
static const float ATMOSPHERE_OZONE_HALF_WIDTH = 15.0;

// The tables of the sky (Panda::AtmosphereSky), in texels.
static const float2 ATMOSPHERE_TRANSMITTANCE_SIZE = float2(256.0, 64.0);
static const float2 ATMOSPHERE_SCATTERING_SIZE = float2(32.0, 32.0);

// What a kilometer of the air at a height does to a ray.
struct AtmosphereAir {
    float3 rayleigh;   // the share the molecules scatter
    float mie;         // the share the haze scatters
    float3 extinction; // the share the ray loses in all
};

// haze — how much of the standard haze the air carries (AtmosphereSettings::haze).
AtmosphereAir atmosphereAir(float height, float haze) {
    const float molecules = exp(-height / ATMOSPHERE_RAYLEIGH_HEIGHT);
    const float particles = exp(-height / ATMOSPHERE_MIE_HEIGHT) * haze;
    const float ozone = max(1.0 - abs(height - ATMOSPHERE_OZONE_CENTER) / ATMOSPHERE_OZONE_HALF_WIDTH, 0.0);
    AtmosphereAir air;
    air.rayleigh = ATMOSPHERE_RAYLEIGH * molecules;
    air.mie = ATMOSPHERE_MIE_SCATTERING * particles;
    air.extinction = air.rayleigh + (ATMOSPHERE_MIE_SCATTERING + ATMOSPHERE_MIE_ABSORPTION) * particles + ATMOSPHERE_OZONE * ozone;
    return air;
}

// The way along a ray to the top of the air.
float atmosphereToTop(float r, float mu) {
    const float discriminant = r * r * (mu * mu - 1.0) + ATMOSPHERE_TOP * ATMOSPHERE_TOP;
    return max(-r * mu + sqrt(max(discriminant, 0.0)), 0.0);
}

// The way along a ray to the ground; negative — the ray passes over it.
float atmosphereToGround(float r, float mu) {
    const float discriminant = r * r * (mu * mu - 1.0) + ATMOSPHERE_GROUND * ATMOSPHERE_GROUND;
    return mu < 0.0 && discriminant >= 0.0 ? max(-r * mu - sqrt(discriminant), 0.0) : -1.0;
}

// A table holds its first and its last value in the middles of its edge texels.
float2 atmosphereTableUv(float2 unit, float2 size) {
    return 0.5 / size + unit * (1.0 - 1.0 / size);
}

float2 atmosphereTableUnit(float2 uv, float2 size) {
    return saturate((uv - 0.5 / size) / (1.0 - 1.0 / size));
}

// The place of a ray in the table of transmittance — what is left of light that goes from a
// point to the top of the air: v by the height of the point, u by the length of the way, which
// spreads the angles so that the horizon, where the air along a ray changes fastest, keeps its
// detail (the parametrization of Bruneton).
float2 atmosphereTransmittanceUv(float r, float mu) {
    const float tangent = sqrt(ATMOSPHERE_TOP * ATMOSPHERE_TOP - ATMOSPHERE_GROUND * ATMOSPHERE_GROUND);
    const float rho = sqrt(max(r * r - ATMOSPHERE_GROUND * ATMOSPHERE_GROUND, 0.0));
    const float shortest = ATMOSPHERE_TOP - r;
    const float longest = rho + tangent;
    const float2 unit = float2((atmosphereToTop(r, mu) - shortest) / max(longest - shortest, 1.0e-6), rho / tangent);
    return atmosphereTableUv(saturate(unit), ATMOSPHERE_TRANSMITTANCE_SIZE);
}

// The ray of a place in the table of transmittance.
void atmosphereTransmittanceRay(float2 uv, out float r, out float mu) {
    const float2 unit = atmosphereTableUnit(uv, ATMOSPHERE_TRANSMITTANCE_SIZE);
    const float tangent = sqrt(ATMOSPHERE_TOP * ATMOSPHERE_TOP - ATMOSPHERE_GROUND * ATMOSPHERE_GROUND);
    const float rho = tangent * unit.y;
    r = sqrt(rho * rho + ATMOSPHERE_GROUND * ATMOSPHERE_GROUND);
    const float shortest = ATMOSPHERE_TOP - r;
    const float longest = rho + tangent;
    const float way = shortest + unit.x * (longest - shortest);
    mu = way > 0.0 ? clamp((tangent * tangent - rho * rho - way * way) / (2.0 * r * way), -1.0, 1.0) : 1.0;
}

// What is left of the sun at a point, the body of the planet included: the table knows the air
// only, a ray that meets the ground carries nothing.
float3 atmosphereSun(Texture2D transmittance, SamplerState transmittanceSampler, float r, float muSun) {
    if (atmosphereToGround(r, muSun) >= 0.0) { return float3(0.0, 0.0, 0.0); }
    return transmittance.SampleLevel(transmittanceSampler, atmosphereTransmittanceUv(r, muSun), 0.0).rgb;
}

// The place of a point in the table of the light scattered more than once: u by the height of
// the sun over the horizon of the point, v by the height of the point.
float2 atmosphereScatteringUv(float height, float muSun) {
    const float2 unit = float2(muSun * 0.5 + 0.5, height / (ATMOSPHERE_TOP - ATMOSPHERE_GROUND));
    return atmosphereTableUv(saturate(unit), ATMOSPHERE_SCATTERING_SIZE);
}

// How the molecules spread the light they scatter over the angle between the ray of the light
// and the ray of the eye, per steradian.
float atmosphereRayleighPhase(float cosine) {
    return 3.0 / (16.0 * ATMOSPHERE_PI) * (1.0 + cosine * cosine);
}

// … and the haze: a forward lobe (Cornette and Shanks).
float atmosphereMiePhase(float cosine) {
    const float g = ATMOSPHERE_MIE_FORWARD;
    const float scale = 3.0 / (8.0 * ATMOSPHERE_PI) * (1.0 - g * g) / (2.0 + g * g);
    return scale * (1.0 + cosine * cosine) / pow(max(1.0 + g * g - 2.0 * g * cosine, 1.0e-4), 1.5);
}
