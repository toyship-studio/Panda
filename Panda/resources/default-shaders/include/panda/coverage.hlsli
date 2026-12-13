// The coverage of a cutout surface — foliage cards, tufts, masked shadow casters: what of a
// fragment is there. The texture of such a surface is a mask, and besides its alpha the mip the
// pixel sees, the season (panda/season.hlsli) and the angle a card is seen at decide about a
// fragment.
//
// A fragment shader gathers all of it into ONE condition and discards at one point, before the
// shading: the include expander refuses a second discard (context/rendering.md, "Includes").

// The mip level of a texture at a pixel (0 — the finest, and everything nearer), from the
// derivatives of its uv; texSize — the size of the texture in texels. The derivatives are taken
// before the discard: after it the implicit ones are undefined.
float textureMip(float2 uvDx, float2 uvDy, float2 texSize) {
    const float2 dx = uvDx * texSize;
    const float2 dy = uvDy * texSize;
    return 0.5 * log2(max(max(dot(dx, dx), dot(dy, dy)), 1.0));
}

// The alpha of a mask as its cutoff has to see it at a mip (the compensation of Castano):
// averaged with the emptiness around, the alpha of thin foliage drops below the cutoff in the
// deep mips — a crown went bald with distance, and on the coarse texels of a shadow cascade it
// cast the shadow of a bare trunk.
float maskAlpha(float alpha, float mip) {
    return alpha * (1.0 + mip * 0.25);
}

// View fade: a card seen edge-on dissolves — whether this fragment of it is gone. viewFade is
// the material field (0 — off): the facing, |plane normal · view|, below which a card begins to
// dissolve; at a quarter of it the card is gone whole. The plane of the card comes from the
// derivatives of the world position (the vertex normal of foliage is the normal of the crown or
// the vertical, it does not describe the plane); a triangle seen as a line is edge-on.
// The dissolve is a dither over the texels of the card's texture at the mip of the pixel: a
// cell is about a screen pixel at any distance (a fixed grid read as squares on large cards), the
// pattern is pinned to the foliage and does not reshuffle when the camera moves — it is
// rearranged only at a whole-mip boundary, which is not noticeable inside the dissolve band.
// Transparency instead of a dither is impossible: masked foliage has no sorting, semi-transparent
// cards read as ghosts.
// viewDirection — the unit vector to the camera; cardTexture — the texture uv addresses. With
// the fade off nothing here is computed.
bool viewFadeDissolves(
    float viewFade, float3 viewDirection, float3 positionDx, float3 positionDy,
    Texture2D cardTexture, float2 uv, float2 uvDx, float2 uvDy
) {
    if (viewFade <= 0.001) { return false; }
    const float3 faceCross = cross(positionDx, positionDy);
    const float facing = abs(dot(faceCross, viewDirection)) * rsqrt(max(dot(faceCross, faceCross), 1.0e-20));
    float2 texSize;
    cardTexture.GetDimensions(texSize.x, texSize.y);
    const float2 ditherCell = floor(uv * max(texSize * exp2(-floor(textureMip(uvDx, uvDy, texSize))), 8.0));
    const float ditherNoise = frac(52.9829189 * frac(dot(ditherCell, float2(0.06711056, 0.00583715))));
    return facing < viewFade * 0.25 || smoothstep(viewFade * 0.25, viewFade, facing) < ditherNoise;
}
