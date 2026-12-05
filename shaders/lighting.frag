#version 330 core
#include "depth.glsl"
in vec2 uv;
out vec4 color;
uniform sampler2D aoMap;
uniform int displayMode;
uniform vec3 sunDirection;
uniform vec3 spotPosition;
uniform vec3 spotDirection;
uniform vec2 spotCosines;
uniform float sunIntensity;
uniform float spotIntensity;
uniform float shininess;
uniform vec3 stoneAlbedo;

const vec3 backgroundColor = vec3(0.29, 0.35, 0.385);
const vec3 floorAlbedo = vec3(0.18, 0.23, 0.25);
const vec3 ambientLightColor = vec3(0.42, 0.48, 0.54);
const vec3 sunColor = vec3(1.0, 0.94, 0.82);
const vec3 spotlightColor = vec3(1.0, 0.78, 0.56);

const float specularStrength = 0.18;
const float spotlightQuadraticFalloff = 0.18;
const float aoContrast = 2.0;
const float displayGamma = 2.2;
const float fogStartDistance = 12.0;
const float fogEndDistance = 26.0;

const int litWithoutSSAO = 1;
const int rawSsaoMode = 2;

vec3 phong(vec3 n, vec3 l, vec3 eye, vec3 albedo)
{
    float diffuse = max(dot(n, l), 0.0);
    if (diffuse <= 0.0) return vec3(0);
    float specular = pow(max(dot(reflect(-l, n), eye), 0.0), shininess);
    return diffuse * albedo + specularStrength * specular;
}

void main()
{
    float ao = texture(aoMap, uv).r;
    if (displayMode >= rawSsaoMode) {
        color = vec4(vec3(ao), 1.0);
        return;
    }
    float depth = texture(depthMap, uv).r;
    if (depth == 1.0) {
        color = vec4(backgroundColor, 1.0);
        return;
    }
    vec3 p = viewPosition(uv, viewZ(depth));
    vec4 surface = texture(surfaceMap, uv);
    vec3 n = normalize(surface.xyz);
    vec3 eye = normalize(-p);
    bool isStone = surface.w > 0.5;
    vec3 albedo = isStone ? stoneAlbedo : floorAlbedo;
    float ambientVisibility = displayMode == litWithoutSSAO ? 1.0 : pow(ao, aoContrast);
    vec3 light = albedo * ambientLightColor * ambientVisibility;
    light += sunIntensity * sunColor * phong(n, sunDirection, eye, albedo);
    vec3 toSpot = spotPosition - p;
    vec3 l = normalize(toSpot);
    float cone = smoothstep(spotCosines.y, spotCosines.x, dot(-l, spotDirection));
    float attenuation = 1.0 / (1.0 + spotlightQuadraticFalloff * dot(toSpot, toSpot));
    light += spotIntensity * cone * attenuation * spotlightColor * phong(n, l, eye, albedo);
    vec3 lit = pow(light / (1.0 + light), vec3(1.0 / displayGamma));
    float fog = smoothstep(fogStartDistance, fogEndDistance, length(p));
    color = vec4(mix(lit, backgroundColor, fog), 1.0);
}
