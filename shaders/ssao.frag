#version 330 core
#include "depth.glsl"
in vec2 uv;
out float occlusion;
uniform vec3 kernel[64];
uniform int sampleCount;
uniform float radius;
uniform float bias;

void main()
{
    float depth = texture(depthMap, uv).r;
    occlusion = 1.0;
    if (depth == 1.0) return;

    vec3 p = viewPosition(uv, viewZ(depth));
    vec3 n = normalize(texture(surfaceMap, uv).xyz);
    vec3 axis = abs(n.z) < 0.9 ? vec3(0, 0, 1) : vec3(0, 1, 0);
    vec3 tangent = normalize(cross(axis, n));
    vec3 bitangent = cross(n, tangent);
    // Interleaved gradient noise decorrelates neighboring hemisphere orientations.
    float angle = 6.2831853 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    vec3 t = cos(angle) * tangent + sin(angle) * bitangent;
    mat3 basis = mat3(t, cross(n, t), n);

    vec2 size = vec2(textureSize(depthMap, 0));
    float blocked = 0.0;
    float valid = 0.0;
    for (int i = 0; i < sampleCount; ++i) {
        vec3 samplePos = p + radius * (basis * kernel[i]);
        vec4 clip = projection * vec4(samplePos, 1.0);
        if (clip.w <= 0.0 || abs(clip.z) > clip.w) continue;
        vec2 coord = clip.xy / clip.w * 0.5 + 0.5;
        if (any(lessThan(coord, vec2(0))) || any(greaterThanEqual(coord, vec2(1)))) continue;
        valid += 1.0;
        float neighborDepth = texture(depthMap, coord).r;
        if (neighborDepth == 1.0) continue;
        float neighborZ = viewZ(neighborDepth);
        // The fetched depth belongs to the texel center. Reject coplanar
        // neighbors so a grazing view does not make a flat floor occlude itself.
        vec2 center = (floor(coord * size) + 0.5) / size;
        vec3 delta = viewPosition(center, neighborZ) - p;
        if (dot(delta, n) <= bias) continue;
        float range = 1.0 - smoothstep(0.5 * radius, radius, length(delta));
        blocked += step(samplePos.z + bias, neighborZ) * range;
    }
    occlusion = 1.0 - blocked / max(valid, 1.0);
}
