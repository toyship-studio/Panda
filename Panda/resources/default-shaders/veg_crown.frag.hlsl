// Crown cards carry a GPU-baked shoot tile: baseColorTexture is sRGB albedo and a coverage
// mask (baseColorFactor tints, instances add a per-tree tone variation); normalTexture (the
// regular slot, as in any PBR) is RGB: the normal of EACH leaf/needle from the baker's 3D mesh
// in card space (X right, Y up, Z outward), A is the stable random of the leaf (wind phases).
// Tuft variability is a per-card rotation/UV mirroring baked into the vertices.
// The fields are the lit set with the fields of the crown after it (panda/fields/veg_crown.hlsli):
// a pass that knows only the lit set — the normal pass of the impostor bake — binds the block as
// is and cuts out the silhouette by the same alpha.
// Lighting: the normal of EACH leaf is the baked tile normal through the tangent basis of the
// card PLANE (strength — the regular normalScale) at any distance: damping the per-leaf detail
// by mip (leafDetail) made distant groves flat — the leaf mottling in the distance is exactly
// the look of the crown (removing the damping adds no noise, verified). Diffuse/specular —
// Cook-Torrance from the material's metallic/roughness, the per-leaf wind flutter —
// independently. The impostor bakes the same leaf normal (flora_imposter_normal_crown.frag is a
// copy of this branch).
// The sun: the crown is a volume of leaves (panda/foliage.hlsli; the box of the drawn mesh is
// the box of the foliage). The light fades on its way through the crown to the leaf, what the
// leaves on the way pass on lights the far side, and the shadows of everything else — the
// neighbors, the land — are read where that way leaves the crown: the tree is one thing to
// them. The billboard of the tree does the same, so the two do not differ. A material with
// crownDensity 0, or a mesh without a box, is no volume: its leaves shade one another by the
// shadow map alone, at the leaf.

#include "panda/fields/veg_crown.hlsli"

#define PANDA_SHADOW_SINGLE_TAP // vegetation: a single compare tap (see panda/shadows.hlsli)
#include "panda/lighting.hlsli"
#include "panda/brdf.hlsli"
#include "panda/coverage.hlsli"
#if PANDA_FEATURE_WIND
#include "panda/wind.hlsli"
#endif
#include "panda/season.hlsli"
#include "panda/foliage.hlsli"

Texture2D baseColorTexture;
SamplerState baseColorTextureSampler;
// The shoot normal tile is in the REGULAR normalTexture slot of the material (as in all PBR):
// RGB is the leaf/needle normal in card space, A is the random of the leaf.
Texture2D normalTexture;
SamplerState normalTextureSampler;
// The leaf map of the tile: which leaf a texel belongs to (panda/season.hlsli); read unfiltered.
Texture2D leafMapTexture;
SamplerState leafMapTextureSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float2 fragTexCoord : TEXCOORD2;
    float fragLight : TEXCOORD4;
    nointerpolation float3 fragTint : TEXCOORD6; // per-instance tone jitter (vert)
    float fragGust : TEXCOORD7; // gust energy — from the vertex shader (smooth over the world)
    nointerpolation uint fragCard : TEXCOORD8; // the id of the card (the lots of its leaves)
    nointerpolation float fragYear : TEXCOORD9; // the year of this tree (seasonTreeYear)
    float3 crownPoint : TEXCOORD3; // the place in the space of the crown (panda/foliage.hlsli)
    nointerpolation float2 crownRadii : TEXCOORD5; // the radii of the crown, m; zero — no volume
};

float3 hash3(float n) {
    return frac(sin(float3(n, n + 1.7, n + 2.8)) * float3(43758.5453, 22578.145, 19642.349));
}

struct PSOutput {
    float4 color : SV_Target0;
    float4 emissive : SV_Target1;
};

// Tangent basis of the card from derivatives (cotangent frame, Schüler): the vertices carry
// only the CROWN normal — the basis of the card plane is reconstructed in place
// (it also accounts for the per-card UV mirroring).
float3x3 cotangentFrame(float3 normal, float3 dp1, float3 dp2, float2 duv1, float2 duv2) {
    const float3 dp2perp = cross(dp2, normal);
    const float3 dp1perp = cross(normal, dp1);
    const float3 tangent = dp2perp * duv1.x + dp1perp * duv2.x;
    const float3 bitangent = dp2perp * duv1.y + dp1perp * duv2.y;
    const float invMax = rsqrt(max(dot(tangent, tangent), dot(bitangent, bitangent)) + 1.0e-12);
    return float3x3(tangent * invMax, bitangent * invMax, normal);
}

PSOutput main(PSInput input) {
    // The derivatives are taken before the discard: they give the mip and the plane of the card.
    const float3 positionDx = ddx(input.worldPos);
    const float3 positionDy = ddy(input.worldPos);
    const float2 uvDx = ddx(input.fragTexCoord);
    const float2 uvDy = ddy(input.fragTexCoord);
    const float4 tile = baseColorTexture.Sample(baseColorTextureSampler, input.fragTexCoord);
    float2 tileTexSize;
    baseColorTexture.GetDimensions(tileTexSize.x, tileTexSize.y);
    const float mip = textureMip(uvDx, uvDy, tileTexSize);
    // The season: the leaves that have not opened yet or have fallen are not in the coverage.
    const LeafSeason season = leafSeason(
        leafMapTexture, baseColorTexture, input.fragTexCoord, uvDx, uvDy, input.fragCard, input.fragYear
    );
    const float3 viewDirection = normalize(cameraPosition.xyz - input.worldPos);
    // What of the fragment is there (panda/coverage.hlsli), decided once: the mask at the mip of
    // the pixel, the leaves the season left of it, and a card seen edge-on dissolves.
    if (maskAlpha(tile.a, mip) * season.coverage < alphaCutoff ||
        viewFadeDissolves(
            viewFade, viewDirection, positionDx, positionDy, baseColorTexture, input.fragTexCoord, uvDx, uvDy
        )) {
        discard;
    }

    // The crown VOLUME normal (the tree ellipsoid, baked by TreeBuilder): the shadow normal
    // offset and the fallback for a degenerate plane; the lighting uses the leaf normal (below).
    // Not flipped — a volume has no back side.
    const float3 crownNormal = normalize(input.worldNormal);
    // The card PLANE normal comes from derivatives (the vertex one is the CROWN normal, it does
    // not describe the plane); flipped towards the camera: foliage is two-sided, the back side
    // is lit symmetrically.
    const float3 faceCross = cross(positionDx, positionDy);
    const float faceLength2 = dot(faceCross, faceCross);
    float3 faceNormal = faceLength2 > 1.0e-20 ? faceCross * rsqrt(faceLength2) : crownNormal;
    if (dot(faceNormal, viewDirection) < 0.0) { faceNormal = -faceNormal; }

    // Leaf/needle normal: the normal tile in card space (X along +u, Y is card UP = −v of the
    // texture, Z out of the plane) → world through the tangent basis of the card plane; the
    // strength is the regular normalScale (XY, as in PBR). The mip is the real one, from the UV
    // derivatives taken before discard (after it the implicit derivatives are undefined):
    // normals are averaged over the pixel footprint. A clamp at level 2 (for the sake of relief
    // in the distance) read the 512 px tile 3–10 times finer than a pixel over the whole mesh
    // zone — the leaf lighting flickered when the camera moved.
    const float4 normalSample =
        normalTexture.SampleGrad(normalTextureSampler, input.fragTexCoord, uvDx, uvDy);
    float3 tileNormal = normalSample.rgb * 2.0 - 1.0;
    tileNormal.xy *= normalScale;
    tileNormal.y = -tileNormal.y;
    // Leaf lighting basis: the card plane (two-sided, towards the camera) ↔ the crown VOLUME
    // normal by canopyNormal — at 1 the foliage is lit as one common mass (branch cards
    // do not read individually after baking), the tile relief is laid on top.
    const float3 mixedBasis = lerp(faceNormal, crownNormal, saturate(canopyNormal));
    const float3 shadingBasis = dot(mixedBasis, mixedBasis) > 1.0e-6 ? normalize(mixedBasis) : faceNormal;
    const float3x3 cardFrame = cotangentFrame(shadingBasis, positionDx, positionDy, uvDx, uvDy);
    float3 leafNormal = normalize(mul(tileNormal, cardFrame));
    // Wind: a per-leaf flutter of the normal (the geometry is static), the phase is the leaf
    // random from the tile alpha; the gust energy (layers 1+2) comes from the vertex shader —
    // only layer 3 here.
#if PANDA_FEATURE_WIND
    [branch]
    if (windStrength > 0.001) {
        const float leafRand = normalSample.a;
        const float gust = saturate(input.fragGust);
        const float flutterPhase = leafRand * 157.0;
        const float flutter =
            (windNoise(sceneWind.w * 2.0 + flutterPhase, 6006.0) * 2.0 - 1.0) +
            (windNoise(sceneWind.w * 5.0 + flutterPhase * 1.7, 15015.0) * 2.0 - 1.0) * 0.5;
        const float swing = windStrength * (0.12 + 0.88 * gust);
        const float3 flutterAxis = hash3(leafRand * 431.7) * 2.0 - 1.0;
        leafNormal = normalize(leafNormal + flutterAxis * (flutter * swing * 0.45));
    }
#endif
    // Undo the shoot tile's brightness normalization (CROWN_BRIGHTNESS_GAIN).
    float3 albedo = baseColorFactor.rgb * input.fragTint * tile.rgb * 1.28;
    // The autumn color takes the place of the green and keeps the light and the dark of the blade
    // (its veins, the shade baked into the tile): the luminance of the tile, about 0.2 on a lit
    // green leaf, scales it.
    [branch]
    if (season.turned > 0.0) {
        const float blade = min(dot(tile.rgb, float3(0.2126, 0.7152, 0.0722)) * 1.28 * 4.0, 1.4);
        albedo = lerp(albedo, season.color * input.fragTint * blade, season.turned);
    }
    // Far away, where a pixel is leaves and the wood between them: what the fallen leaves held
    // of its color is the wood now.
    albedo = lerp(albedo, baseColorFactor.rgb * input.fragTint * season.woodColor * 1.28, season.wood);
    const float metallic = saturate(metallicFactor);
    const float roughness = clamp(roughnessFactor, 0.04, 1.0);
    const float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);

    // Occlusion volume: sky visibility attenuates ambient, transmittance attenuates the sun. The
    // volume is sampled one CELL outward along the crown normal (starting from the surface, like
    // a DFAO cone): the lit shell of the crown reads the volume outside itself — only neighbors
    // cut the sky and the sun for it, while the leaves in the interior stay inside and darken.
    // Without the shift the cell is larger than the shell, and the crown's own density attenuated
    // the sunlit leaves along with the shaded ones.
    const float2 volume = sceneOcclusion(input.worldPos + crownNormal * occlusionSurfaceOffset());
    float3 lighting = float3(0.0, 0.0, 0.0);
    if (sunDirectionIntensity.w > 0.0) {
        const float3 lightDirection = normalize(sunDirectionIntensity.xyz);
        const float3 sunRadiance = sunColor.rgb * sunDirectionIntensity.w;
        // What of the sun comes through the crown to the leaf (x — straight, y — passed on by
        // the leaves on the way), and what of it the rest of the world lets through to the crown.
        float2 through = float2(1.0, 0.0);
        float outside;
        [branch]
        if (crownDensity > 0.0 && input.crownRadii.x > 0.0) {
            const float3 ray = lightDirection / float3(input.crownRadii.x, input.crownRadii.y, input.crownRadii.x);
            through = crownSun(crownChord(input.crownPoint, ray), crownDensity);
            // Where the way to the sun leaves the crown: in the open, so only what is not this
            // tree hides the sun there.
            const float3 entry = input.worldPos + lightDirection * crownExit(input.crownPoint, ray);
            outside = sunVisibility(entry, lightDirection, sceneOcclusion(entry).y);
        } else {
            // No volume: the shadow map at the leaf — the leaves of the crown shade one another;
            // the normal offset is the crown normal.
            outside = sunVisibility(input.worldPos, crownNormal, volume.y);
        }
        const float sunLit = through.x * outside;
        lighting += shadeLight(
            leafNormal, viewDirection, lightDirection, sunRadiance, albedo, metallic, roughness, f0
        ) * sunLit;
        [branch]
        if (translucency > 0.001) {
            // Light through the blade itself: the sun is behind the leaf relative to the camera
            // — a thin blade passes it on with a warm hue, most of it forward. It needs the
            // straight light: the silhouette against the sun and the thin places of a crown glow.
            const float backLit = saturate(-dot(shadingBasis, lightDirection));
            const float lobe = pow(saturate(dot(viewDirection, -lightDirection)), 3.0);
            // Light the leaves on the way passed on: the soft light inside a lit crown and on
            // its far side, whichever way the leaf is turned.
            const float passedOn = through.y * crownPhase(viewDirection, lightDirection) * outside;
            lighting += sunRadiance * albedo * float3(1.0, 0.95, 0.6) *
                        (translucency * (backLit * (0.3 + 0.7 * lobe) * sunLit + passedOn));
        }
    }
    // The lamps of the world (panda/lighting.hlsli): what of each reaches the point, and from where.
    float3 lamps = float3(0.0, 0.0, 0.0);
    const int lampCount = localLightCount();
    [loop]
    for (int i = 0; i < lampCount; ++i) {
        float3 lightDirection;
        const float3 lightRadiance = localLight(i, input.worldPos, lightDirection);
        lamps += shadeLight(
            leafNormal, viewDirection, lightDirection,
            lightRadiance,
            albedo, metallic, roughness, f0
        );
    }

    // The light of the sky: from the side a leaf faces and, through the blade, from behind it.
    // The light baked into the vertex is how open the card is to the sky, and to a lamp among
    // the trees. In a crown that is a volume the sun has its own way through the leaves; in one
    // that is not, the baked light stands for that too.
    const float3 ambient = foliageAmbientLight(leafNormal, translucency) * albedo * ambientOcclusion(volume);
    const bool isVolume = crownDensity > 0.0 && input.crownRadii.x > 0.0;
    const float3 color = (ambient + lamps) * input.fragLight + lighting * (isVolume ? 1.0 : input.fragLight);

    PSOutput output;
    output.color = float4(color, 1.0);
    output.emissive = float4(0.0, 0.0, 0.0, 1.0);
    return output;
}
