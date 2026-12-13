// The sky of the air, table 2 (Panda::AtmosphereSky): the light that reaches a point after it
// was scattered more than once. Once-scattered light is what the sky pass sums along a ray; the
// rest — light scattered again and again, and light the ground sent back up — is most of the
// brightness of a horizon and all of the brightness of a sky whose sun has set. It has no
// direction worth keeping, so it is held as one color per point, for a sun of 1 (the
// approximation of Hillaire, 2020): what arrives after two scatterings is summed over the
// sphere around the point, and every scattering after that takes the same share of the one
// before — a geometric series. A texel is a point (its height) and a sun (its height over the
// horizon of the point). The table follows the haze and the ground of the world.
#include "panda/atmosphere.hlsli"

cbuffer ATMOSPHERE_PASS {
    float4 airParams;    // x — the haze, y — the height of the eye over the ground, km
    float4 groundAlbedo; // rgb — what the ground gives back
    float4 toSun;        // xyz — toward the sun
    float4 sunLight;     // rgb — the sun above the air
    float4 groundLight;  // rgb — what the ground under the horizon sends to the eye
};

Texture2D transmittanceTable;
SamplerState transmittanceTableSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float2 fragTexCoord : TEXCOORD0;
};

static const int DIRECTIONS = 8; // squared: the directions around a point
static const int STEPS = 20;

float4 main(PSInput input) : SV_Target0 {
    const float2 unit = atmosphereTableUnit(input.fragTexCoord, ATMOSPHERE_SCATTERING_SIZE);
    const float muSun = unit.x * 2.0 - 1.0;
    // Inside the air, off its two edges.
    const float r = ATMOSPHERE_GROUND + clamp(unit.y * (ATMOSPHERE_TOP - ATMOSPHERE_GROUND), 0.01, ATMOSPHERE_TOP - ATMOSPHERE_GROUND - 0.01);
    const float3 sun = float3(sqrt(max(1.0 - muSun * muSun, 0.0)), muSun, 0.0);
    const float3 origin = float3(0.0, r, 0.0);

    float3 arrived = float3(0.0, 0.0, 0.0); // the light scattered twice, towards the point
    float3 passedOn = float3(0.0, 0.0, 0.0); // the share of a light at the point that comes back to it scattered
    for (int row = 0; row < DIRECTIONS; ++row) {
        for (int column = 0; column < DIRECTIONS; ++column) {
            // Evenly over the sphere: the cosine of the polar angle is spread evenly.
            const float cosine = 1.0 - 2.0 * (float(row) + 0.5) / float(DIRECTIONS);
            const float sine = sqrt(max(1.0 - cosine * cosine, 0.0));
            const float around = 2.0 * ATMOSPHERE_PI * (float(column) + 0.5) / float(DIRECTIONS);
            const float3 direction = float3(sine * cos(around), cosine, sine * sin(around));
            const float toGround = atmosphereToGround(r, direction.y);
            const float way = toGround >= 0.0 ? toGround : atmosphereToTop(r, direction.y);
            const float stride = way / float(STEPS);
            float3 through = float3(1.0, 1.0, 1.0);
            for (int index = 0; index < STEPS; ++index) {
                const float3 position = origin + direction * ((float(index) + 0.3) * stride);
                const float distance = length(position);
                const AtmosphereAir air = atmosphereAir(max(distance - ATMOSPHERE_GROUND, 0.0), airParams.x);
                const float3 scattering = air.rayleigh + air.mie;
                const float3 segment = exp(-air.extinction * stride);
                // What a step sends to the point, with the loss inside the step itself.
                const float3 sent = (1.0 - segment) / air.extinction;
                const float3 sunlight = atmosphereSun(transmittanceTable, transmittanceTableSampler, distance, dot(position, sun) / distance);
                arrived += through * scattering * sunlight * sent / (4.0 * ATMOSPHERE_PI);
                passedOn += through * scattering * sent;
                through *= segment;
            }
            if (toGround >= 0.0) {
                // The ground at the end of the ray is lit by the sun and sends its share back.
                const float3 position = origin + direction * way;
                const float sunHeight = dot(normalize(position), sun);
                const float3 sunlight = atmosphereSun(transmittanceTable, transmittanceTableSampler, ATMOSPHERE_GROUND, sunHeight);
                arrived += through * sunlight * saturate(sunHeight) * groundAlbedo.rgb / ATMOSPHERE_PI;
            }
        }
    }
    const float directions = float(DIRECTIONS * DIRECTIONS);
    arrived /= directions;
    passedOn /= directions;
    return float4(arrived / max(1.0 - passedOn, 1.0e-3), 1.0);
}
