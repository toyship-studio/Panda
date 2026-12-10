#version 330

layout(std140) uniform type_UBO_VERT
{
    layout(row_major) mat4 projViewMtx;
    layout(row_major) mat4 modelMtx;
} UBO_VERT;

layout(location = 0) in vec3 input_position;
layout(location = 1) in vec3 input_normal;
layout(location = 2) in vec2 input_texCoord;
layout(location = 3) in vec4 input_color;
out vec3 fragVar0;
out vec2 fragVar1;
out vec4 fragVar2;

mat4 spvWorkaroundRowMajor(mat4 wrap) { return wrap; }

void main()
{
    gl_Position = (vec4(input_position, 1.0) * spvWorkaroundRowMajor(UBO_VERT.modelMtx)) * spvWorkaroundRowMajor(UBO_VERT.projViewMtx);
    fragVar0 = (vec4(input_normal, 0.0) * spvWorkaroundRowMajor(UBO_VERT.modelMtx)).xyz;
    fragVar1 = input_texCoord;
    fragVar2 = input_color;
}

