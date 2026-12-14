#version 330 core
layout(location = 0) in vec3 aPos;

uniform mat4 uLightSpace;
uniform mat4 uModel;
uniform float uTime;
uniform float uWindBend;
uniform vec3 uWindSource;

void main() {
    vec3 p = aPos;
    if (uWindBend > 0.0) {
        vec3 objOrigin = (uModel * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
        vec3 toWind = uWindSource - objOrigin;
        float dist = length(toWind.xz);
        float bendStrength = uWindBend / (1.0 + dist * 0.22);
        vec3 bendDir = vec3(0.0);
        if (dist > 0.01) {
            vec2 radial = toWind.xz / dist;
            vec2 swirl = vec2(-radial.y, radial.x);
            vec2 combined = normalize(radial * 0.65 + swirl * 0.75);
            bendDir = vec3(combined.x, 0.0, combined.y);
        }
        float gust = 0.85 + 0.15 * sin(uTime * 5.2 + objOrigin.x * 0.37 + objOrigin.z * 0.41);
        float hf = max(p.y, 0.0);
        p += bendDir * bendStrength * gust * (hf * hf * 0.12 + hf * 0.06);
    }
    gl_Position = uLightSpace * uModel * vec4(p, 1.0);
}
