// The sky of the air (Panda::AtmosphereSky): the map of the sky of a world that shows no map of
// its own, in the layout of every environment map — equirectangular, the top row is the zenith,
// u = atan2(z, x) / 2pi + 0.5. A texel is a ray from the eye: the light of the sun the air
// scatters into it is summed along the ray — scattered once (the sun as the point sees it, by
// the angle to the sun) and scattered more than once (the table) — each step with what the air
// before it lets through. Under the horizon the ray ends on the ground, which sends back the
// light it gets, and the air on the way hazes it: the lower half of the sky is the land seen
// from a hill, and it meets the upper half in the haze of the horizon. The sun itself is not in
// the map: it is the light of the world, and the sky shader draws its disc.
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
Texture2D scatteringTable;
SamplerState scatteringTableSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float2 fragTexCoord : TEXCOORD0;
};

static const int STEPS = 32;

float4 main(PSInput input) : SV_Target0 {
    const float around = (input.fragTexCoord.x - 0.5) * 2.0 * ATMOSPHERE_PI;
    const float elevation = (0.5 - input.fragTexCoord.y) * ATMOSPHERE_PI;
    const float3 direction = float3(cos(elevation) * cos(around), sin(elevation), cos(elevation) * sin(around));
    const float3 sun = normalize(toSun.xyz);
    const float r = ATMOSPHERE_GROUND + airParams.y;
    const float3 origin = float3(0.0, r, 0.0);
    const float toGround = atmosphereToGround(r, direction.y);
    const float way = toGround >= 0.0 ? toGround : atmosphereToTop(r, direction.y);
    const float towardsSun = dot(direction, sun);
    const float byMolecules = atmosphereRayleighPhase(towardsSun);
    const float byHaze = atmosphereMiePhase(towardsSun);

    float3 radiance = float3(0.0, 0.0, 0.0);
    float3 through = float3(1.0, 1.0, 1.0);
    for (int index = 0; index < STEPS; ++index) {
        // The steps grow with the distance: the air next to the eye is the densest, and it is
        // where a ray along the ground spends its light.
        const float begin = float(index) / float(STEPS);
        const float end = float(index + 1) / float(STEPS);
        const float stride = way * (end * end - begin * begin);
        const float3 position = origin + direction * (way * begin * begin + stride * 0.3);
        const float distance = length(position);
        const float height = max(distance - ATMOSPHERE_GROUND, 0.0);
        const float muSun = dot(position, sun) / distance;
        const AtmosphereAir air = atmosphereAir(height, airParams.x);
        const float3 sunlight = atmosphereSun(transmittanceTable, transmittanceTableSampler, distance, muSun);
        const float3 again = scatteringTable.SampleLevel(scatteringTableSampler, atmosphereScatteringUv(height, muSun), 0.0).rgb;
        const float3 source = sunlight * (air.rayleigh * byMolecules + air.mie * byHaze) + again * (air.rayleigh + air.mie);
        const float3 segment = exp(-air.extinction * stride);
        radiance += through * source * (1.0 - segment) / air.extinction;
        through *= segment;
    }
    // The light of a sun of 1 is pi of irradiance (context/lighting.md, "The unit of light").
    radiance *= sunLight.rgb * ATMOSPHERE_PI;
    if (toGround >= 0.0) { radiance += through * groundLight.rgb; }
    return float4(radiance, 1.0);
}
