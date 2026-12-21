// Heightmap terrain: the ground of four layers and, in the distance, the grass that is no longer
// drawn.
// The ground is the textures of its layers at any distance. A layer is shown where its share
// (the splatmap) is the largest, and the relief of the textures moves the edge between two
// layers (a height blend): the transition is as wide as the detail of the textures, not as the
// grid the layers are painted on.
// Past the zone where the grass thins out, the grass lies on the ground itself: the far grass
// maps of the terrain (TerrainFarView) give the share of the ground the layers of grass take
// and the colors of a field of their blades — seen from above (deep between the blades, dark)
// and along the ground (their tops), as a color mass and, where a grain is larger than a pixel
// (a look from above), as grains.
// Lighting — ambient + diffuse (directional and point lights), no specular.
cbuffer MATERIAL_FIELDS {
    // Runtime material fields, fed by TerrainAsset every frame.
    float4 farFade;     // xy — the fade (m), z — a grain (m), w — the share of dryGrassColor
    float4 farMapUV;    // splatUV → UV of the far grass maps: xy — scale, zw — offset
    float4 grassSeason; // read by TerrainAsset: green-up and drying intervals of the year
    float4 dryGrassColor;
    float farGrassContrast;
};

#include "panda/flora.hlsli"

Texture2D layer1Texture;
SamplerState layer1TextureSampler;
Texture2D layer2Texture;
SamplerState layer2TextureSampler;
Texture2D layer3Texture;
SamplerState layer3TextureSampler;
Texture2D layer4Texture;
SamplerState layer4TextureSampler;
// The shares of the layers over the map (TerrainAsset) — a runtime slot.
Texture2D splatmap;
SamplerState splatmapSampler;
// The far grass (TerrainFarView) — runtime slots. farAbove: a — the share of the ground the
// grass takes, rgb — its mean color seen from above × a. farSide: rgb — its color seen along
// the ground × the same a. farExtra: the share and the color of its blades of the extra colors.
Texture2D farAbove;
SamplerState farAboveSampler;
Texture2D farSide;
SamplerState farSideSampler;
Texture2D farExtra;
SamplerState farExtraSampler;

#include "panda/lighting.hlsli"

static const float PRESENT = 0.004;    // a layer with a smaller share is not read
static const float RELIEF = 1.0;       // how far the relief of a texture moves the edge of its layer: shares per unit of brightness
static const float EDGE = 0.1;         // the width of the edge between two layers, in shares
// How fast the look leaves the tops of the blades as it rises over the ground: the sine of its
// angle at which 1/e of the side color is left (measured with the blades: TerrainFarView.cpp,
// HEIGHT_FROM_SIDE).
static const float SIDE_VIEW = 0.072;

// The PS input mirrors the VS output including SV_POSITION: DXBC links the stages by registers.
struct PSInput {
    float4 position : SV_POSITION;
    float3 worldPos : TEXCOORD0;
    float3 worldNormal : TEXCOORD1;
    float2 tileUV : TEXCOORD2;
    float2 splatUV : TEXCOORD3;
};

// Scene MRT: the second output is the emissive buffer (the terrain does not emit light).
struct PSOutput {
    float4 color : SV_Target0;
    float4 emissive : SV_Target1;
};

float brightnessOf(float3 color) {
    return dot(color, float3(0.2126, 0.7152, 0.0722));
}

// The same lattice as the grains, interpolated across a clump and centered on zero.
static const uint CELL_X = 374761393u;
static const uint CELL_Z = 668265263u;

float clumpNoise(float2 p) {
    const uint2 cell = uint2(int2(floor(p)));
    const float2 t = frac(p);
    uint4 h = cell.x * CELL_X + cell.y * CELL_Z + uint4(0u, CELL_X, CELL_Z, CELL_X + CELL_Z);
    h = (h ^ (h >> 13)) * 1274126177u;
    const float4 n = float4(h >> 24) / 255.0;
    return lerp(lerp(n.x, n.y, t.x), lerp(n.z, n.w, t.x), t.y) - 0.5;
}

PSOutput main(PSInput input) {
    // The gradients are taken before the branches: inside them the textures are read by these.
    const float2 uv = input.tileUV;
    const float2 uvDx = ddx(uv);
    const float2 uvDy = ddy(uv);
    const float2 worldDx = ddx(input.worldPos.xz);
    const float2 worldDy = ddy(input.worldPos.xz);
    const float3 surfaceNormal = normalize(input.worldNormal);
    const float2 farUV = input.splatUV * farMapUV.xy + farMapUV.zw;
    const float2 farDx = ddx(input.splatUV) * farMapUV.xy;
    const float2 farDy = ddy(input.splatUV) * farMapUV.xy;

    float4 shares = splatmap.Sample(splatmapSampler, input.splatUV);
    const float4 change = fwidth(shares);
    const float4 present = step(PRESENT, shares);
    shares *= present;
    shares /= max(shares.r + shares.g + shares.b + shares.a, 0.0001);

    // What a layer gives the pixel is read only where the layer is: most of the ground is one
    // layer. The relief of a layer is the brightness of its texture against the texture as a
    // whole (its last mip).
    float3 color1 = float3(0.0, 0.0, 0.0);
    float3 color2 = float3(0.0, 0.0, 0.0);
    float3 color3 = float3(0.0, 0.0, 0.0);
    float3 color4 = float3(0.0, 0.0, 0.0);
    float4 relief = float4(0.0, 0.0, 0.0, 0.0);
    [branch]
    if (present.r > 0.0) {
        color1 = layer1Texture.SampleGrad(layer1TextureSampler, uv, uvDx, uvDy).rgb;
        relief.r = brightnessOf(color1) - brightnessOf(layer1Texture.SampleLevel(layer1TextureSampler, uv, 16.0).rgb);
    }
    [branch]
    if (present.g > 0.0) {
        color2 = layer2Texture.SampleGrad(layer2TextureSampler, uv, uvDx, uvDy).rgb;
        relief.g = brightnessOf(color2) - brightnessOf(layer2Texture.SampleLevel(layer2TextureSampler, uv, 16.0).rgb);
    }
    [branch]
    if (present.b > 0.0) {
        color3 = layer3Texture.SampleGrad(layer3TextureSampler, uv, uvDx, uvDy).rgb;
        relief.b = brightnessOf(color3) - brightnessOf(layer3Texture.SampleLevel(layer3TextureSampler, uv, 16.0).rgb);
    }
    [branch]
    if (present.a > 0.0) {
        color4 = layer4Texture.SampleGrad(layer4TextureSampler, uv, uvDx, uvDy).rgb;
        relief.a = brightnessOf(color4) - brightnessOf(layer4Texture.SampleLevel(layer4TextureSampler, uv, 16.0).rgb);
    }

    // The layer whose share raised by its relief is the highest is the one shown; the others
    // show within an edge below it. The relief counts in full where the layer has a quarter of
    // the ground: a layer does not break through far from its own ground. An absent layer
    // takes no part.
    const float4 level = lerp(float4(-1000.0, -1000.0, -1000.0, -1000.0), shares + relief * RELIEF * saturate(shares * 4.0), present);
    const float top = max(max(level.r, level.g), max(level.b, level.a));
    // The edge is not narrower than a pixel; where the shares themselves change within a few
    // pixels (the distance), the ground is the plain shares — the mips of the splatmap average
    // them.
    const float edge = max(EDGE, max(max(change.r, change.g), max(change.b, change.a)) * 1.5);
    float4 shown = saturate((level - (top - edge)) / edge);
    shown /= shown.r + shown.g + shown.b + shown.a;
    const float4 blend = lerp(shown, shares, saturate((edge - 0.15) / 0.15));
    float3 ground = color1 * blend.r + color2 * blend.g + color3 * blend.b + color4 * blend.a;

    // The layer texture seen between the plants dries where they grow. Use their actual
    // coverage, so bare ground keeps its color. In the green season only the distance reads it.
    const float cameraDistance = distance(input.worldPos, cameraPosition.xyz);
    const float farT = smoothstep(farFade.x, farFade.y, cameraDistance);
    const float4 tint = float4(dryGrassColor.rgb, farFade.w);
    float4 grass = float4(0.0, 0.0, 0.0, 0.0);
    [branch]
    if (farT > 0.0 || tint.a > 0.0) {
        grass = farAbove.SampleGrad(farAboveSampler, farUV, farDx, farDy);
        ground = tintGrass(ground, float4(tint.rgb, tint.a * grass.a));
    }

    // The far grass: the color mass — the grass over the ground by its share — and grains.
    float3 albedo = ground;
    float grassShare = 0.0; // of the pixel
    [branch]
    if (farT > 0.0) {
        // A look along the ground meets the tops of the blades, a look from above goes deep
        // between them: by the sine of the angle of the look over the ground.
        const float steep = saturate(dot(normalize(cameraPosition.xyz - input.worldPos), surfaceNormal));
        const float sideT = exp(-steep / SIDE_VIEW);
        float3 mass = grass.rgb;
        [branch]
        if (sideT > 0.01) { mass = lerp(mass, farSide.SampleGrad(farSideSampler, farUV, farDx, farDy).rgb, sideT); }
        // Beyond the individual blades the tufts still show as groups. Fade each scale
        // by the footprint of a pixel. Only the grass takes this contrast, never the soil.
        const float span = max(length(worldDx), length(worldDy));
        float detail = 1.0;
        [branch]
        if (farGrassContrast > 0.0) {
            const float2 p = input.worldPos.xz;
            const float small = clumpNoise(p * 2.5) / (1.0 + span * 2.5);
            const float large = clumpNoise(float2(p.x - p.y, p.x + p.y) * 0.32) / (1.0 + span * 0.45);
            detail += saturate(farGrassContrast) * (small + 0.55 * large);
        }
        float3 farColor = tintGrass(mass, tint) * detail + (1.0 - grass.a) * ground;
        // A grain: a cell of the ground that is the grass (of the base color of the layers or of
        // their extra one) or the ground between the grass — by the shares of the maps, so the
        // grains average into the mass exactly. They show where a grain is larger than a pixel:
        // only a look from above is that close to them.
        const float grainPixels = farFade.z / max(span, 0.00001);
        const float grainT = saturate(grainPixels - 0.7);
        [branch]
        if (grainT > 0.0) {
            const float4 extra = farExtra.SampleGrad(farExtraSampler, farUV, farDx, farDy);
            const int2 cell = int2(floor(input.worldPos.xz / farFade.z));
            uint hash = uint(cell.x) * CELL_X + uint(cell.y) * CELL_Z;
            hash = (hash ^ (hash >> 13)) * 1274126177u;
            hash ^= hash >> 16;
            const float3 random = (float3(float(hash & 255u), float((hash >> 8) & 255u), float((hash >> 16) & 255u)) + 0.5) / 256.0;
            float3 grain = ground;
            if (random.x < grass.a) {
                if (random.y * grass.a < extra.a) {
                    grain = extra.rgb / max(extra.a, 0.0001);
                } else {
                    grain = max(grass.rgb - extra.rgb, 0.0) / max(grass.a - extra.a, 0.0001) * (0.6 + 0.8 * random.z);
                }
                grain = tintGrass(grain, tint) * detail;
            }
            farColor = lerp(farColor, grain, grainT);
        }
        albedo = lerp(ground, farColor, farT);
        grassShare = grass.a * farT;
    }

    // point lights shine under a tree as well.
    // Occlusion volume: the ground under the canopy gets darker (sky visibility), the sun —
    // transmittance.
    const float2 volume = sceneOcclusion(input.worldPos);
    float3 lighting = ambientLight(surfaceNormal) * ambientOcclusion(volume);

    if (sunDirectionIntensity.w > 0.0) {
        float3 lightDirection = normalize(sunDirectionIntensity.xyz);
        // The bare ground takes the sun as a surface; the grass — as thin blades do (grass.frag):
        // softly, also when the sun is low, so the field keeps its tone where its blades end.
        const float facing = dot(surfaceNormal, lightDirection);
        const float diffuse = lerp(saturate(facing), saturate(facing * 0.5 + 0.5), grassShare);
        lighting += sunColor.rgb * sunDirectionIntensity.w * diffuse *
                    sunVisibility(input.worldPos, input.worldNormal, volume.y);
    }

    // The lamps of the world (panda/lighting.hlsli): what of each reaches the point, and from where.
    const int lampCount = localLightCount();
    [loop]
    for (int i = 0; i < lampCount; ++i) {
        float3 lightDirection;
        const float3 lightRadiance = lampLight(i, input.worldPos, input.worldNormal, lightDirection);
        float diffuse = saturate(dot(surfaceNormal, lightDirection));
        lighting += lightRadiance *
                    (0.2 + diffuse);
    }

    PSOutput output;
    output.color = float4(albedo * lighting, 1.0);
    output.emissive = float4(0.0, 0.0, 0.0, 1.0);
    return output;
}
