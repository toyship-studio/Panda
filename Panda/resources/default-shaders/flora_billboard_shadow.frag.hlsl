// Cascade depth pass for impostor flora billboards: the silhouette is the color atlas alpha
// (premultiplied: α = coverage), below the threshold — a hole in the shadow. The MATERIAL_FIELDS
// layout is the floraBillboardMaterial contract (bindFields binds the blob as a whole).
#include "panda/coverage.hlsli"

cbuffer MATERIAL_FIELDS {
    float4 sizeParams;
    float4 cameraLocal;
    float4 fadeParams;
    uint doubleSided;
};

Texture2D imposterColorTexture;
SamplerState imposterColorTextureSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float2 atlasUV : TEXCOORD0;
};

void main(PSInput input) {
    const float alpha = imposterColorTexture.Sample(imposterColorTextureSampler, input.atlasUV).a;
    // The mask at the mip of the pixel (panda/coverage.hlsli): on the coarse texels of a cascade
    // the sample falls into the deep mips of the atlas — without the compensation the shadow of
    // a billboard thinned out as Shadow Distance grew.
    float2 texSize;
    imposterColorTexture.GetDimensions(texSize.x, texSize.y);
    const float mip = textureMip(ddx(input.atlasUV), ddy(input.atlasUV), texSize);
    // The threshold is below the classic 0.5 — as in the main billboard: the atlas blurs thin
    // foliage into semi-transparent pixels, a 0.5 threshold would leave only the trunk's shadow.
    if (maskAlpha(alpha, mip) < 0.3) {
        discard;
    }
}
