// The sky of the air, table 1 (Panda::AtmosphereSky): what is left of light on the way from a
// point of the air to its top — the air only, the body of the planet is asked about apart
// (atmosphereSun). A texel is a ray (the height of its start, its angle); the air along it is
// summed in steps. The table follows the haze of the world and nothing else.
#include "panda/atmosphere.hlsli"

cbuffer ATMOSPHERE_PASS {
    float4 airParams;    // x — the haze, y — the height of the eye over the ground, km
    float4 groundAlbedo; // rgb — what the ground gives back
    float4 toSun;        // xyz — toward the sun
    float4 sunLight;     // rgb — the sun above the air
    float4 groundLight;  // rgb — what the ground under the horizon sends to the eye
};

struct PSInput {
    float4 position : SV_POSITION;
    float2 fragTexCoord : TEXCOORD0;
};

static const int STEPS = 40;

float4 main(PSInput input) : SV_Target0 {
    float r;
    float mu;
    atmosphereTransmittanceRay(input.fragTexCoord, r, mu);
    const float stride = atmosphereToTop(r, mu) / float(STEPS);
    float3 depth = float3(0.0, 0.0, 0.0);
    for (int index = 0; index < STEPS; ++index) {
        const float way = (float(index) + 0.5) * stride;
        const float height = sqrt(max(r * r + way * way + 2.0 * r * mu * way, 0.0)) - ATMOSPHERE_GROUND;
        depth += atmosphereAir(max(height, 0.0), airParams.x).extinction * stride;
    }
    return float4(exp(-depth), 1.0);
}
