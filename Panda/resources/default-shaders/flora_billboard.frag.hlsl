// Impostor plant billboard: color from the color atlas, silhouette and normal from the normal atlas
// (for a crown — the normal of EACH leaf, as in veg_crown; the normal is rotated by the instance
// yaw) → Cook-Torrance from the sun: the distance stays lit, not a flat sticker. Adjacent views are
// crossfaded (the weight comes from the vert): both atlases are linear, the color is premultiplied
// — the lerp is correct.
//
// The sun comes to the billboard the way it comes to a leaf of the mesh crown (veg_crown): through
// the crown of the tree as a volume (panda/foliage.hlsli) and, before that, through what stands
// between the crown and the sun. A cylindrical billboard has no depth, so where in the crown the
// leaf of a pixel is, is a matter of chance told by the picture itself (crownSunSeen): at the face
// of the crown ball where the picture is solid, deeper where the sky shows through it — a thin
// crown seen against the sun glows as its mesh does. What the ball does not cover (the trunk under
// the crown, a branch beside it) stays on the plane of the quad and is shaded by the ball over it.
// The light of the outside is read where the way to the sun leaves the crown: the cascade there
// never holds the tree's own shadow, so the plane of the billboard and the plane of its shadow have
// nothing to flicker about, and the same crown is shaded the same at every distance.
// Fading at the impostor end — a dissolve by raising the silhouette alpha threshold.
// Runtime material fields (floraBillboardMaterial); the composition is the same as in the vert.
cbuffer MATERIAL_FIELDS {
    float4 sizeParams;
    float4 cameraLocal;
    float4 fadeParams;   // x — fade-out start (m), y — end
    uint doubleSided;
    float4 surfaceParams; // x — species crown metallic, y — roughness (Cook-Torrance), z — leaf translucency
    float4 crownCenter;   // read by the vert
    float4 crownShape;    // z — how much of the sun a meter of the crown takes (the vert reads the radii)
};

#define PANDA_SHADOW_SINGLE_TAP // vegetation: a single compare tap (see panda/shadows.hlsli)
#include "panda/lighting.hlsli"
#include "panda/brdf.hlsli"
#include "panda/foliage.hlsli"
#include "panda/coverage.hlsli"

Texture2D imposterColorTexture;
SamplerState imposterColorTextureSampler;
Texture2D imposterNormalTexture;
SamplerState imposterNormalTextureSampler;

struct PSInput {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float2 atlasUV0 : TEXCOORD1;
    float2 atlasUV1 : TEXCOORD2;
    nointerpolation float2 yawBlend : TEXCOORD3; // x — yaw, y — crossfade weight
    nointerpolation float3 tint : TEXCOORD4;     // per-instance tone jitter (vert)
    nointerpolation float3 crownMiddle : TEXCOORD5; // the middle of the crown ball (world)
    nointerpolation float2 crownRadii : TEXCOORD6;  // its horizontal and vertical radii (world, m)
};

struct PSOutput {
    float4 color : SV_Target0;
    float4 emissive : SV_Target1;
};

PSOutput main(PSInput input) {
    // The silhouette is the ALPHA OF THE COLOR ATLAS: the pbr frag writes 1 on everything drawn
    // (opaque/mask), the clear background is 0. The mask and the color live in one atlas, so
    // filtering (bilinear and mips) interpolates them consistently: at the edges the color fades
    // to the black background by exactly the same fraction as the alpha — the division restores
    // the color without a dark halo. The normal atlas alpha is not suitable as a mask: its
    // silhouette is wider than the color one. The view crossfade uses the same premultiplied lerp
    // (the weight is constant across the quad).
    const float blend = input.yawBlend.y;
    float4 colorSample = lerp(
        imposterColorTexture.Sample(imposterColorTextureSampler, input.atlasUV0),
        imposterColorTexture.Sample(imposterColorTextureSampler, input.atlasUV1),
        blend
    );
    float cameraDistance = distance(input.worldPos, cameraPosition.xyz);
    float fadeT =
        saturate((cameraDistance - fadeParams.x) / max(fadeParams.y - fadeParams.x, 0.001));
    // The cut keeps the coverage. The alpha of the atlas is the share of the pixel the foliage
    // covers, and a fixed threshold turns every share above it into a whole pixel: the picture
    // of a thin crown filled in, and the billboard stood denser than the mesh it replaces. The
    // threshold is a lot of the texel of the atlas at the mip of the pixel instead (a cell is
    // about a screen pixel at any distance, pinned to the picture — it does not swim when the
    // camera moves): a pixel is there as often as the picture says. The same lots cross-dissolve
    // two views and, the threshold raised with the distance, take the billboard apart at the end
    // of its range.
    float2 atlasSize;
    imposterColorTexture.GetDimensions(atlasSize.x, atlasSize.y);
    const float atlasMip = textureMip(ddx(input.atlasUV0), ddy(input.atlasUV0), atlasSize);
    const float2 lotCell = floor(input.atlasUV0 * atlasSize * exp2(-floor(atlasMip)));
    const float lot = frac(52.9829189 * frac(dot(lotCell, float2(0.06711056, 0.00583715))));
    const float threshold = lerp(lerp(0.1, 0.9, lot), 1.01, fadeT);
    if (colorSample.a < threshold) { discard; }
    float3 albedo = colorSample.rgb / max(colorSample.a, 0.0001) * input.tint;
    float4 normalSample = lerp(
        imposterNormalTexture.Sample(imposterNormalTextureSampler, input.atlasUV0),
        imposterNormalTexture.Sample(imposterNormalTextureSampler, input.atlasUV1),
        blend
    );

    // Normals in the atlas are "premultiplied" by coverage (the clear background is zeros, what is
    // drawn writes α=1): filtering and mips average the encoded value with the zero background, and
    // raw decoding pulled the normal towards (−1,−1,−1) on edges and sparse foliage — the
    // billboard crown systematically got darker than the mesh. Dividing by α restores the
    // average normal; the view crossfade lerps the samples BEFORE the division — the same algebra.
    float3 raw = (normalSample.xyz / max(normalSample.a, 0.0001)) * 2.0 - 1.0;
    // Degenerate normal (an empty sample decodes to ~0) — vertical:
    // the pixel is lit like the ground, without a NaN from normalize(0).
    float rawLength = length(raw);
    float3 normal = rawLength > 0.1 ? raw / rawLength : float3(0.0, 1.0, 0.0);
    // Normals are baked in the mesh coordinate system (identity): rotation by the instance yaw
    // into the world.
    float cosYaw = cos(input.yawBlend.x);
    float sinYaw = sin(input.yawBlend.x);
    normal = float3(
        normal.x * cosYaw + normal.z * sinYaw,
        normal.y,
        -normal.x * sinYaw + normal.z * cosYaw
    );

    const float metallic = saturate(surfaceParams.x);
    const float roughness = clamp(surfaceParams.y, 0.04, 1.0);
    const float3 f0 = lerp(float3(0.04, 0.04, 0.04), albedo, metallic);
    const float3 viewDirection = normalize(cameraPosition.xyz - input.worldPos);
    // The fragment in the space of the crown: on the plane of the quad first, then — where the ball
    // of the crown covers it — moved towards the camera onto the face of the ball, where the line
    // of sight enters the crown. The ball is round about the vertical, so a horizontal direction
    // stays a unit one in its space.
    const float3 radii = max(float3(input.crownRadii.x, input.crownRadii.y, input.crownRadii.x), 0.01);
    const float3 toCameraH =
        float3(cameraPosition.x - input.crownMiddle.x, 0.0, cameraPosition.z - input.crownMiddle.z);
    const float3 forward =
        dot(toCameraH, toCameraH) > 1.0e-6 ? normalize(toCameraH) : float3(0.0, 0.0, 1.0);
    float3 place = (input.worldPos - input.crownMiddle) / radii;
    const float along = dot(place, forward);
    const float front2 = along * along - dot(place, place) + 1.0;
    const bool inCrown = front2 > 0.0;
    // How far the line of sight goes on inside the ball (m): the depths its leaf may be at.
    const float span = inCrown ? 2.0 * sqrt(front2) * radii.x : 0.0;
    if (inCrown) { place += forward * (sqrt(front2) - along); }
    // Volume normal: on the ball — from its middle, beside it (the trunk) — a cylinder about the
    // vertical.
    const float3 beside = float3(place.x, 0.0, place.z) - forward * along;
    const float3 volumeNormal = normalize(
        inCrown ? place : beside + forward * sqrt(saturate(1.0 - dot(beside, beside)))
    );
    // Occlusion volume: the volume is sampled one cell outward along the volume normal, LIKE A MESH
    // (along the crown normal): the lit shell reads the volume outside itself, the interior gets
    // darker; without the shift, at the zone junction the billboard darkened by the visibility
    // difference inside its own crown.
    const float2 volume = sceneOcclusion(input.worldPos + volumeNormal * occlusionSurfaceOffset());
    // The light of the sky — as in veg_crown: from the side a leaf faces and, through the blade,
    // from behind it.
    float3 color = foliageAmbientLight(normal, surfaceParams.z) * albedo * ambientOcclusion(volume);
    if (sunDirectionIntensity.w > 0.0) {
        const float3 lightDirection = normalize(sunDirectionIntensity.xyz);
        const float3 sunRadiance = sunColor.rgb * sunDirectionIntensity.w;
        // The way to the sun: through the crown, then — from where it leaves the crown — past the
        // neighbors and the land.
        const float3 ray = lightDirection / radii;
        // How solid the picture of the crown is around the pixel: the coarsest level of the atlas.
        const float covered =
            imposterColorTexture.SampleLevel(imposterColorTextureSampler, input.atlasUV0, 16.0).a;
        const float2 through = crownSunSeen(place, -forward / radii.x, span, covered, ray, crownShape.z);
        const float3 entry = input.crownMiddle + place * radii + lightDirection * crownExit(place, ray);
        const float outside = sunVisibility(entry, lightDirection, sceneOcclusion(entry).y);
        const float sunLit = through.x * outside;
        color += shadeLight(normal, viewDirection, lightDirection, sunRadiance, albedo, metallic, roughness, f0) *
                 sunLit;
        // Leaf translucency — as in veg_crown: the sun behind the leaf relative to the camera, a
        // forward lobe, and the light the leaves between pass on (the crown against the sun glows
        // on the billboard too).
        [branch]
        if (surfaceParams.z > 0.001) {
            const float backLit = saturate(-dot(normal, lightDirection));
            const float lobe = pow(saturate(dot(viewDirection, -lightDirection)), 3.0);
            const float passedOn = through.y * crownPhase(viewDirection, lightDirection) * outside;
            color += sunRadiance * albedo * float3(1.0, 0.95, 0.6) *
                     (surfaceParams.z * (backLit * (0.3 + 0.7 * lobe) * sunLit + passedOn));
        }
    }

    PSOutput output;
    output.color = float4(color, 1.0);
    output.emissive = float4(0.0, 0.0, 0.0, 1.0);
    return output;
}
