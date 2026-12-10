// The vertex stage of the cube. The matrices are column-major and multiply a column vector.
cbuffer UBO_VERT {
    float4x4 projViewMtx;
    float4x4 modelMtx;
};

struct VSInput {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 texCoord : TEXCOORD0;
    float4 color : COLOR0;
};

struct VSOutput {
    float4 position : SV_POSITION;
    float3 normal : TEXCOORD0;
    float2 texCoord : TEXCOORD1;
    float4 color : TEXCOORD2;
};

VSOutput main(VSInput input) {
    VSOutput output;
    float4 worldPosition = mul(modelMtx, float4(input.position, 1.0));
    output.position = mul(projViewMtx, worldPosition);
    output.normal = mul(modelMtx, float4(input.normal, 0.0)).xyz;
    output.texCoord = input.texCoord;
    output.color = input.color;
    return output;
}
