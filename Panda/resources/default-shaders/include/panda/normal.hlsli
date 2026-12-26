// The normal of a surface under a normal map. A mesh carries no tangents: how the map lies on the
// surface is seen from how the place in the world and the place on the map change across a pixel.

// `texel` — what the map holds at `uv` (0..1, as sampled), `scale` — how much of its slope is taken.
float3 mappedNormal(float3 worldPos, float3 worldNormal, float2 uv, float3 texel, float scale) {
    const float3 normal = normalize(worldNormal);
    const float3 worldX = ddx(worldPos);
    const float3 worldY = ddy(worldPos);
    const float2 uvX = ddx(uv);
    const float2 uvY = ddy(uv);
    const float area = uvX.x * uvY.y - uvX.y * uvY.x; // of the pixel on the map; under zero — mirrored
    // Only the directions are taken from the changes, so the size of a pixel on the map means
    // nothing: the map holds however near the camera is. What is left out is a face that has no
    // place on the map at all — a mesh without coordinates, one point of a palette for a face.
    if (abs(area) < 1.0e-10) {
        return normal;
    }
    const float side = sign(area);
    const float3 tangent = normalize(worldX * uvY.y - worldY * uvX.y) * side;
    const float3 bitangent = normalize(worldY * uvX.x - worldX * uvY.x) * side;
    const float3 slope = texel * 2.0 - 1.0;
    return normalize((tangent * slope.x + bitangent * slope.y) * scale + normal * slope.z);
}
