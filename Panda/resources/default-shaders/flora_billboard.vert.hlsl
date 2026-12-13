// Impostor plant billboard: a quad driven by the mat4 instance (the same stream as the mesh —
// the lit_instanced contract), rotated cylindrically towards the camera. The atlas view is
// selected by the "camera → plant" angle minus the instance yaw — the billboard shows the side
// of the mesh that an observer would see. At the border of the view sectors the content is
// CROSSFADED between two adjacent tiles (the weight goes to the frag): rotating around the tree
// does not make the image pop.
#include "panda/draw.hlsli"
#include "panda/flora.hlsli"

// Billboard parameters are runtime fields of the material (floraBillboardMaterial), fed by the
// owner per species before submit. The MATERIAL_FIELDS composition is the same as in the frag
// (one program buffer).
cbuffer MATERIAL_FIELDS {
    float4 sizeParams;  // x — mesh width (m), y — height, z — AABB minY, w — number of views
    float4 cameraLocal; // xyz — camera in terrain local space; w — near threshold (mesh zone)
    float4 fadeParams;  // x — fade-out start (m), y — end (read by the frag)
    uint doubleSided;   // the quad always faces the camera (culling off) — read by the render state
    float4 surfaceParams; // crown surface (metallic/roughness/translucency) — read by the frag
    float4 crownCenter; // xyz — the middle of the crown of the species in the space of its model
    float4 crownShape;  // x — its horizontal radius, y — its vertical one (m); z — its density (frag)
};

struct VSInput {
    float2 corner : POSITION;    // x ∈ [-0.5..0.5], y ∈ [0..1]
    float2 texCoord : TEXCOORD0; // tile uv (v=0 — top of the atlas)
    // Instance (second vertex stream): the columns of the transform matrix (glm column-major),
    // the locations continue the vertex ones.
    float4 iModel0 : TEXCOORD1;
    float4 iModel1 : TEXCOORD2;
    float4 iModel2 : TEXCOORD3;
    float4 iModel3 : TEXCOORD4;
};

struct VSOutput {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float2 atlasUV0 : TEXCOORD1;              // nearest view
    float2 atlasUV1 : TEXCOORD2;              // neighbor in the viewing direction
    // x — yaw (rotation of the baked normal into the world), y — crossfade weight uv0→uv1
    // (0 — pure nearest view, 0.5 — sector border, 50/50).
    nointerpolation float2 yawBlend : TEXCOORD3;
    // Per-instance tone jitter (the crown/grass formula) — multiplies the frag's albedo.
    nointerpolation float3 tint : TEXCOORD4;
    // The crown of this tree as a volume (panda/foliage.hlsli): the middle of its ball in the
    // world and its radii there (x — horizontal, y — vertical, m).
    nointerpolation float3 crownMiddle : TEXCOORD5;
    nointerpolation float2 crownRadii : TEXCOORD6;
};

static const float TWO_PI = 6.28318530718;
// Half-width of the crossfade band as a fraction of a sector: the transition takes the outer
// 25% of a sector on each side of the border (the central half is a pure, sharp view).
static const float BLEND_HALF = 0.25;

VSOutput main(VSInput input) {
    VSOutput output;
    float4x4 instMtx = float4x4(input.iModel0, input.iModel1, input.iModel2, input.iModel3);
    // The bottom of the frame on the axis of the plant: the model point (0, minY, 0). The origin
    // of the model stands on the ground, so the bottom is under it when the model reaches lower.
    float3 base = mul(float4(0.0, sizeParams.z, 0.0, 1.0), instMtx).xyz;
    float scale = length(input.iModel0.xyz); // uniform instance scale
    // rotY: X axis → (cos, 0, -sin) — the yaw is recovered from the first column.
    float yaw = atan2(-input.iModel0.z, input.iModel0.x);

    // Cylindrical billboard towards the camera (in terrain local space).
    float2 toCamera = cameraLocal.xz - base.xz;
    // The near zone is meshes. The criterion EXACTLY mirrors the mesh loop (a 16 m block is drawn
    // with meshes when its near face is ≤ Flora Distance): an instance in such a block
    // collapses to a point — no duplicates and no holes at the zone border.
    float2 blockCenter = (floor(base.xz / 16.0) + 0.5) * 16.0; // BLOCK_SIZE of the fine grid
    float blockToCamera = distance(blockCenter, cameraLocal.xz);
    // nearCutoff 0 = there is no mesh zone (Lab preview): without the guard the cutoff stayed
    // active within a half-block radius and killed the billboard in a sector of angles near the
    // camera.
    if (cameraLocal.w > 0.0 && blockToCamera - 16.0 * 0.71 <= cameraLocal.w) {
        output.position = float4(0.0, 0.0, 2.0, 1.0);
        output.worldPos = float3(0.0, 0.0, 0.0);
        output.atlasUV0 = float2(0.0, 0.0);
        output.atlasUV1 = float2(0.0, 0.0);
        output.yawBlend = float2(0.0, 0.0);
        output.tint = float3(1.0, 1.0, 1.0);
        output.crownMiddle = float3(0.0, 0.0, 0.0);
        output.crownRadii = float2(1.0, 1.0);
        return output;
    }
    // View: rotY(yaw) maps a point's azimuth as a → a−yaw, so an observer
    // at the world azimuth viewAngle sees the LOCAL view viewAngle + yaw
    // (the "−" sign turned the billboard by 2·yaw — up to 180° relative to the mesh zone).
    float viewAngle = atan2(toCamera.y, toCamera.x);
    float relative = viewAngle + yaw;
    float tiles = sizeParams.w;
    // Continuous "view number": the nearest tile is the sharp center of the sector, the neighbor
    // by the sign of the offset is mixed in within the band at the border (the weight is
    // continuous across the border: 0.5 on both sides — adjacent sectors join without a content
    // jump).
    float slot = relative / TWO_PI * tiles;
    float nearestTile = round(slot);
    float offset = slot - nearestTile; // [-0.5..0.5), 0 — exact view
    float blend = saturate((abs(offset) - (0.5 - BLEND_HALF)) / BLEND_HALF) * 0.5;
    float neighborTile = nearestTile + (offset >= 0.0 ? 1.0 : -1.0);

    // The quad plane faces the camera head-on: the content between views is interpolated by the
    // crossfade, so the image tweaking on a frontal quad no longer diverges from the mesh zone
    // (the former snap-plane to the view angle popped both the plane and the image at every
    // sector border).
    float2 forward = normalize(toCamera);
    float2 right = float2(forward.y, -forward.x);
    float3 local = base;
    local.xz += right * (input.corner.x * sizeParams.x * scale);
    local.y += input.corner.y * sizeParams.y * scale;

    nearestTile = nearestTile - floor(nearestTile / tiles) * tiles;   // mod into [0..tiles)
    neighborTile = neighborTile - floor(neighborTile / tiles) * tiles;

    float4 worldPos = mul(modelMtx, float4(local, 1.0));
    output.position = mul(projViewMtx, worldPos);
    output.worldPos = worldPos.xyz;
    output.atlasUV0 = float2((nearestTile + input.texCoord.x) / tiles, input.texCoord.y);
    output.atlasUV1 = float2((neighborTile + input.texCoord.x) / tiles, input.texCoord.y);
    output.yawBlend = float2(yaw, blend);
    // Jitter only in the world (nearCutoff > 0 = a mesh zone exists): the Lab preview
    // (nearCutoff 0) compares the mesh and the impostor exactly, with no tone shift.
    const float3 worldBase = mul(modelMtx, float4(base, 1.0)).xyz;
    output.tint = cameraLocal.w > 0.0 ? instanceTint(worldBase.xz) : float3(1.0, 1.0, 1.0);
    // The crown stands and turns with the instance; its ball is round about the vertical, so the
    // turn moves only its middle.
    output.crownMiddle = mul(modelMtx, float4(mul(float4(crownCenter.xyz, 1.0), instMtx).xyz, 1.0)).xyz;
    output.crownRadii = float2(
        length(mul((float3x3) modelMtx, float3(right.x, 0.0, right.y) * (crownShape.x * scale))),
        length(mul((float3x3) modelMtx, float3(0.0, crownShape.y * scale, 0.0)))
    );
    return output;
}
