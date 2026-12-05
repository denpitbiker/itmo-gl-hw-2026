// Shared by the screen-space passes (perspective projection, OpenGL NDC).
uniform mat4 projection;
uniform sampler2D depthMap;
uniform sampler2D surfaceMap;

float viewZ(float depth)
{
    return -projection[3][2] / (2.0 * depth - 1.0 + projection[2][2]);
}

vec3 viewPosition(vec2 uv, float z)
{
    return vec3((uv * 2.0 - 1.0) * (-z) / vec2(projection[0][0], projection[1][1]), z);
}
