// Depth-only shadow map pass with an alpha-mask: foliage/grass punch holes in the shadow too.
// The renderer reads the threshold and the alpha multiplier from the caster material's fields on
// the CPU (alphaCutoff, baseColorFactor.a — the lit template's name convention) and passes them
// via its own UBO: the material's MATERIAL_FIELDS layout is not needed here, the shader reads
// only baseColorTexture.
#include "panda/coverage.hlsli"

cbuffer SHADOW_MASK {
    float4 shadowMask; // x — alphaCutoff, y — alpha multiplier (baseColorFactor.a)
};

Texture2D baseColorTexture;
SamplerState baseColorTextureSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float2 fragTexCoord : TEXCOORD0;
};

void main(PSInput input) {
    const float alpha = baseColorTexture.Sample(baseColorTextureSampler, input.fragTexCoord).a * shadowMask.y;
    // The mask at the mip of the pixel (panda/coverage.hlsli): on the coarse texels of a cascade
    // (a large Shadow Distance) the sample falls into the deep mips, and without the
    // compensation ALL the foliage was discarded — the shadow of a crown was a bare trunk.
    float2 texSize;
    baseColorTexture.GetDimensions(texSize.x, texSize.y);
    const float mip = textureMip(ddx(input.fragTexCoord), ddy(input.fragTexCoord), texSize);
    if (maskAlpha(alpha, mip) < shadowMask.x) {
        discard;
    }
}
