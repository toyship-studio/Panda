#version 330

layout(std140) uniform type_UBO_FRAG
{
    vec4 lightDirection;
    vec4 ambient;
} UBO_FRAG;

uniform sampler2D SPIRV_Cross_CombinedalbedoalbedoSampler;

in vec3 fragVar0;
in vec2 fragVar1;
in vec4 fragVar2;
layout(location = 0) out vec4 entryPointParam_main;

void main()
{
    vec4 color = texture(SPIRV_Cross_CombinedalbedoalbedoSampler, fragVar1) * fragVar2;
    entryPointParam_main = vec4(color.xyz * (UBO_FRAG.ambient.x + ((1.0 - UBO_FRAG.ambient.x) * max(dot(normalize(fragVar0), UBO_FRAG.lightDirection.xyz), 0.0))), color.w);
}

