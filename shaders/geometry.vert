#version 330 core
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in float angle;

uniform mat4 view;
uniform mat4 projection;
uniform float morph;
out vec3 viewNormal;

void main()
{
    vec3 p = position, n = normal;
    if (morph > 0.0) {
        // As curvature falls to zero, each circular tier opens into a line.
        float curvature = 1.0 - morph;
        float a = curvature * angle;
        vec2 radial = vec2(sin(a), -cos(a));
        vec2 tangent = vec2(cos(a), sin(a));
        vec2 arc = vec2(angle, 0.0);
        if (curvature > 0.0)
            arc = vec2(sin(a), 2.0 * sin(0.5*a) * sin(0.5*a)) / curvature;

        // Inner chambers occupy a shorter length of the arcade than the outer walls.
        const float arcadeRadius = 1.05;
        float r = length(position.xz);
        float u = max(1.0 - r / arcadeRadius, 0.0);
        float span = arcadeRadius * (1.0 - u*u);
        p.xz = r * radial + morph * (span * arc + vec2(0, arcadeRadius));

        // Apply the inverse transpose of the same polar map to the wall normals.
        vec2 srcRadial = vec2(sin(angle), -cos(angle));
        vec2 srcTangent = vec2(cos(angle), sin(angle));
        vec2 radialDerivative = radial + morph * (2.0*u) * arc;
        float tangentScale = curvature * r + morph * span;
        float nt = dot(normal.xz, srcTangent) * r / max(tangentScale, 0.000001);
        float nr = (dot(normal.xz, srcRadial) - dot(radialDerivative, tangent) * nt)
                 / dot(radialDerivative, radial);
        n.xz = nr * radial + nt * tangent;
    }
    viewNormal = normalize(mat3(view) * n);
    gl_Position = projection * view * vec4(p, 1.0);
}
