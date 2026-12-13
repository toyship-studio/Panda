// Cascade depth pass of a crown: the coverage of veg_crown.frag — the alpha of the tile with
// the boost by mip, and of it the leaves that are on the tree at this time of its year
// (panda/season.hlsli). A crown that has dropped its leaves casts the shadow of its wood.
#include "panda/fields/veg_crown.hlsli"

#include "panda/season.hlsli"
#include "panda/coverage.hlsli"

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
    const float alpha = baseColorTexture.Sample(baseColorTextureSampler, input.fragTexCoord).a * baseColorFactor.a;
    // The mask at the mip of the pixel (panda/coverage.hlsli): the texels of a cascade are
    // coarse, the sample falls into the deep mips.
    float2 texSize;
    baseColorTexture.GetDimensions(texSize.x, texSize.y);
    const float seasonCoverage = leafSeason(
        leafMapTexture, baseColorTexture, input.fragTexCoord, uvDx, uvDy, input.fragCard, input.fragYear
    ).coverage;
    if (maskAlpha(alpha, textureMip(uvDx, uvDy, texSize)) * seasonCoverage < alphaCutoff) {
        discard;
    }
}
