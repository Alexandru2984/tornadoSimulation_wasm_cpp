#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 3) in vec2 aUV;
layout(location = 4) in vec4 aInst0;
layout(location = 5) in vec4 aInst1;
layout(location = 6) in vec4 aInst2;
layout(location = 7) in vec4 aInst3;

out vec2 vUV;

uniform mat4 uLightSpace;
uniform mat4 uModel;
uniform int  uInstanced;
uniform float uTime;
uniform float uWindBend;
uniform vec3 uWindSource;

void main() {
    mat4 M = (uInstanced == 1) ? mat4(aInst0, aInst1, aInst2, aInst3) : uModel;
    vec3 p = aPos;
    if (uWindBend > 0.0) {
        vec3 objOrigin = (M * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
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
    vUV = aUV;
    gl_Position = uLightSpace * M * vec4(p, 1.0);
}
