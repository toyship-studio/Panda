// The ids of entities drawn together (RenderSystem::MeshList draws the entities of one mesh as one
// instanced draw): ids.vert, the matrix and the id of each entity coming with its instance. The
// fragment shader is ids.frag: the field `id` of the material is 0, so the id of the instance is
// what the pixel gets.
#include "panda/draw.hlsli"

struct VSInput {
    float3 position : POSITION;
    float2 texCoord : TEXCOORD0;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float light : TEXCOORD1;
    uint id : TEXCOORD2;
    // Instance data (the second vertex stream, per-instance step): the columns of the matrix of
    // the entity (glm column-major), then its id. The locations continue the vertex ones.
    float4 iModel0 : TEXCOORD3;
    float4 iModel1 : TEXCOORD4;
    float4 iModel2 : TEXCOORD5;
    float4 iModel3 : TEXCOORD6;
    uint iId : TEXCOORD7;
};

struct VSOutput {
    float4 position : SV_POSITION;
    nointerpolation uint fragId : TEXCOORD2;
};

VSOutput main(VSInput input) {
    VSOutput output;
    // The rows of the assembled matrix = glm columns → this is the transposed instance matrix;
    // mul(row-vector, M^T) is equivalent to M * v.
    float4x4 instMtx = float4x4(input.iModel0, input.iModel1, input.iModel2, input.iModel3);
    float4 worldPos = mul(modelMtx, mul(float4(input.position, 1.0), instMtx));
    output.position = mul(projViewMtx, worldPos);
    output.fragId = input.iId;
    return output;
}
