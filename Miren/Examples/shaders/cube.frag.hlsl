// The fragment stage of the cube: the texture tinted by the color of the face, lit by one light.
// The pair "albedo" / "albedoSampler" is how Miren binds a texture: the sampler is <name>Sampler.
cbuffer UBO_FRAG {
    float4 lightDirection; // xyz — towards the light, normalized
    float4 ambient;        // x — the part of the light every side gets
};

Texture2D albedo;
SamplerState albedoSampler;

// The input mirrors the output of the vertex stage, the position included: Direct3D links the
// stages by register numbers.
struct PSInput {
    float4 position : SV_POSITION;
    float3 normal : TEXCOORD0;
    float2 texCoord : TEXCOORD1;
    float4 color : TEXCOORD2;
};

float4 main(PSInput input) : SV_TARGET {
    float diffuse = max(dot(normalize(input.normal), lightDirection.xyz), 0.0);
    float light = ambient.x + (1.0 - ambient.x) * diffuse;
    float4 color = albedo.Sample(albedoSampler, input.texCoord) * input.color;
    return float4(color.rgb * light, color.a);
}
