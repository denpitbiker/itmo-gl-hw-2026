#version 330 core
#include "depth.glsl"
in vec2 uv;
out float filtered;
uniform sampler2D aoMap;
uniform vec2 texelStep;
uniform int filterRadius;
uniform float depthSigma;

void main()
{
    float depth = texture(depthMap, uv).r;
    filtered = texture(aoMap, uv).r;
    if (depth == 1.0 || filterRadius == 0) return;
    float z = viewZ(depth);
    vec3 n = normalize(texture(surfaceMap, uv).xyz);
    float sigma = max(0.55 * float(filterRadius), 0.5);
    float total = filtered;
    float weights = 1.0;
    for (int i = -filterRadius; i <= filterRadius; ++i) {
        if (i == 0) continue;
        vec2 coord = uv + float(i) * texelStep;
        float d = texture(depthMap, coord).r;
        if (d == 1.0) continue;
        float dz = (viewZ(d) - z) / depthSigma;
        float dx = float(i) / sigma;
        vec3 other = normalize(texture(surfaceMap, coord).xyz);
        float weight = exp(-0.5 * (dx * dx + dz * dz)) * pow(max(dot(n, other), 0.0), 8.0);
        total += weight * texture(aoMap, coord).r;
        weights += weight;
    }
    filtered = total / weights;
}
