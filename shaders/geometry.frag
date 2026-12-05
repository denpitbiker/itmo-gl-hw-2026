#version 330 core
in vec3 viewNormal;
uniform float material;
layout(location = 0) out vec4 surface;

void main()
{
    vec3 n = normalize(viewNormal);
    surface = vec4(gl_FrontFacing ? n : -n, material);
}
