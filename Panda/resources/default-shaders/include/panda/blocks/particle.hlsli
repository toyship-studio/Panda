// Generated from the C++ struct Panda::ParticleUbo (Panda/Renderer/ShaderInterface/ShaderBlocks.hpp):
// PandaSmoke --write-shader-includes <default-shaders/include>. Do not edit by hand: the meaning
// and layout of the fields are described in the struct; new fields go at the end only.
cbuffer PANDA_PARTICLE {
    float4x4 particlePlace;
    float4 particleLife;
    float4 particleShape;
    float4 particleGravity;
    float4 particleSize;
    float4 particleStartColor;
    float4 particleEndColor;
    uint4 particleMode;
};
