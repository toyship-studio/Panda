// Generated from the C++ struct Panda::DrawUbo (Panda/Renderer/ShaderInterface/ShaderBlocks.hpp):
// PandaSmoke --write-shader-includes <default-shaders/include>. Do not edit by hand: the meaning
// and layout of the fields are described in the struct; new fields go at the end only.
cbuffer PANDA_DRAW {
    float4x4 projViewMtx;
    float4x4 modelMtx;
    float4 meshBoxCenter;
    float4 meshBoxHalf;
    float4 instanceCopies;
};
