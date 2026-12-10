// Cascade depth pass of a crown: the coverage of veg_crown.frag — the alpha of the tile with
// the boost by mip, and of it the leaves that are on the tree at this time of its year
// (panda/season.hlsli). A crown that has dropped its leaves casts the shadow of its wood.
#include "panda/fields/veg_crown.hlsli"

#include "panda/season.hlsli"

Texture2D baseColorTexture;
SamplerState baseColorTextureSampler;
Texture2D leafMapTexture;
SamplerState leafMapTextureSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float2 fragTexCoord : TEXCOORD0;
    nointerpolation uint fragCard : TEXCOORD1;
    nointerpolation float fragYear : TEXCOORD2;
};

void main(PSInput input) {
    const float2 uvDx = ddx(input.fragTexCoord);
    const float2 uvDy = ddy(input.fragTexCoord);
    float alpha = baseColorTexture.Sample(baseColorTextureSampler, input.fragTexCoord).a * baseColorFactor.a;
    // Mip compensation (Castano, as in veg_crown.frag and shadow_depth_masked): on the coarse
    // texels of a cascade the sample falls into the deep mips, where the average coverage of a
    // binary mask is below the cutoff — without the boost the shadow of the crown vanished.
    float2 texSize;
    baseColorTexture.GetDimensions(texSize.x, texSize.y);
    const float2 dx = uvDx * texSize;
    const float2 dy = uvDy * texSize;
    const float mip = 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1.0));
    alpha *= 1.0 + mip * 0.25;
    alpha *= leafSeason(
        leafMapTexture, baseColorTexture, input.fragTexCoord, uvDx, uvDy, input.fragCard, input.fragYear
    ).coverage;
    if (alpha < alphaCutoff) {
        discard;
    }
}
