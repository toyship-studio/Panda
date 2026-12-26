// The clip of the command the scissor cannot make (DrawCommand::mask), rounded or turned: the
// rect x,y,w,h in points of its own, the radii of the corners (top left, top right, bottom right,
// bottom left), params.x 1 when a mask is set, and the two rows of the transform that takes a
// position of the window to those points.
cbuffer MASK {
    float4 maskRect;
    float4 maskRadii;
    float4 maskParams;
    float4 maskToLocal0;
    float4 maskToLocal1;
};

// The PS input must mirror the VS output including SV_POSITION: DXBC links the
// stages by register numbers, omitting the position shifts all attributes.
struct PSInput {
    float4 position : SV_POSITION;
    float4 color    : TEXCOORD0;
    float2 localPos : TEXCOORD1;
    float4 params   : TEXCOORD2;
    float2 maskPos  : TEXCOORD3;
};

// Signed distance field of a rounded rectangle (Inigo Quilez): negative inside,
// 0 on the boundary, positive outside. p — point from the center, b — half-size, r — radius.
float sdRoundBox(float2 p, float2 b, float r) {
    float2 q = abs(p) - b + r;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
}

// Signed distance to a rectangle with a radius per corner (Inigo Quilez): the radius of the
// quadrant the point lies in.
float sdRoundedBoxCorners(float2 p, float2 b, float4 r) {
    float2 rightSide = (p.x > 0.0) ? r.yz : r.xw; // top right, bottom right : top left, bottom left
    float radius = (p.y > 0.0) ? rightSide.y : rightSide.x;
    float2 q = abs(p) - b + radius;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
}

// The coverage of the clip at this pixel: 1 inside, an antialiased edge, 0 outside.
float maskCoverage(float2 maskPos) {
    if (maskParams.x < 0.5) {
        return 1.0;
    }
    float3 windowPos = float3(maskPos, 1.0);
    float2 localPos = float2(dot(maskToLocal0.xyz, windowPos), dot(maskToLocal1.xyz, windowPos));
    float2 center = maskRect.xy + maskRect.zw * 0.5;
    float d = sdRoundedBoxCorners(localPos - center, maskRect.zw * 0.5, maskRadii);
    float aa = max(fwidth(d), 1e-5);
    return clamp(0.5 - d / aa, 0.0, 1.0);
}

float4 main(PSInput input) : SV_Target0 {
    float2 halfSize = input.params.xy;
    float radius = input.params.z;
    float border = input.params.w;

    float d = sdRoundBox(input.localPos, halfSize, radius);
    // fwidth(d) — how much the distance changes per 1 screen pixel: antialiasing ~1px wide,
    // automatically correct at any DPI and scale.
    float aa = max(fwidth(d), 1e-5);

    float alpha;
    if (border > 0.0) {
        // Outline inward from the edge, border wide: coverage of the shape minus coverage of the
        // inner shape.
        float outer = clamp(0.5 - d / aa, 0.0, 1.0);
        float inner = clamp(0.5 - (d + border) / aa, 0.0, 1.0);
        alpha = outer - inner;
    } else if (border < 0.0) {
        // A shadow: whole under the shape, thinning to nothing -border away from its edge.
        float away = clamp(d / -border, 0.0, 1.0);
        alpha = (1.0 - away) * (1.0 - away) * (1.0 + 1.5 * away);
    } else {
        alpha = clamp(0.5 - d / aa, 0.0, 1.0);
    }

    float4 outColor = input.color;
    outColor.a *= alpha * maskCoverage(input.maskPos);
    if (outColor.a <= 0.003) {
        discard;
    }
    return outColor;
}
