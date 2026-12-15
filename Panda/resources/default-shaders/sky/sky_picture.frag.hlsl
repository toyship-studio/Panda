// The sky of a picture (panda/sky.hlsli): an equirectangular texture — the top of the image is the
// zenith, u = atan2(z, x) — a photograph of the sky, LDR or .hdr, with its own sun in it, times its
// exposure. The sample is linear (an sRGB texture is decoded by the hardware, .hdr is linear light):
// into the HDR buffer as is, the final pass does the tonemapping. The default sky is this shader
// with the studio picture (BuiltinAsset::SKY_MATERIAL).
#include "panda/sky.hlsli"

cbuffer MATERIAL_FIELDS {
    float exposure;
};

Texture2D picture;
SamplerState pictureSampler;

SkyOutput main(SkyPixel input) {
    const float3 direction = skyDirection(input.ray);
    const float2 uv =
        float2(atan2(direction.z, direction.x), asin(clamp(-direction.y, -1.0, 1.0))) * float2(0.1591549, 0.3183099) + 0.5;
    // The mip is derived from the angle per pixel, not from the uv derivatives: atan2 has a
    // discontinuity at the ±π seam, and the hardware mip selection would draw a line there.
    float2 size;
    picture.GetDimensions(size.x, size.y);
    const float radiansPerPixel = max(length(ddx(direction)), length(ddy(direction)));
    const float lod = max(log2(max(radiansPerPixel * size.x * 0.1591549, 1.0e-6)), 0.0);
    // Half a texel of its mip away from the poles: the picture wraps along u, and a sample at the
    // very zenith would blend in the row of the nadir.
    const float margin = min(0.5 * exp2(lod) / size.y, 0.5);
    const float3 light = picture.SampleLevel(pictureSampler, float2(uv.x, clamp(uv.y, margin, 1.0 - margin)), lod).rgb;
    return skyOutput(light * exposure, float3(0.0, 0.0, 0.0));
}
