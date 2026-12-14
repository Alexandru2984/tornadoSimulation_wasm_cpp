#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aCol;
layout(location = 3) in vec2 aUV;

out vec3 vCol;
out vec3 vNormal;
out vec3 vWorldPos;
out vec3 vLocalPos;
out float vHeight;
out vec2 vUV;
out vec4 vLightSpacePos;

uniform mat4 uProj;
uniform mat4 uView;
uniform mat4 uModel;
uniform mat3 uNormalMat;
uniform mat4 uLightSpace;
uniform float uTime;
uniform float uEnableSwirl;   // 0=none, 1=outer funnel, 2=inner core, 3=dust skirt
uniform float uWindBend;
uniform vec3 uWindSource;
uniform int uObjType;

void main() {
    float height = aPos.y;
    vec3 p = aPos;
    vec3 n = aNormal;

    // Multi-wave water surface displacement
    if (uObjType == 6) {
        vec4 wp0 = uModel * vec4(p, 1.0);
        float w1 = sin(wp0.x * 0.42 + uTime * 1.65) * 0.055;
        float w2 = sin(wp0.z * 0.61 - uTime * 1.25) * 0.042;
        float w3 = sin((wp0.x * 0.75 + wp0.z * 0.55) * 0.38 + uTime * 2.1) * 0.025;
        float w4 = cos((wp0.x * 0.45 - wp0.z * 0.82) * 0.9 + uTime * 1.8) * 0.015;
        p.y += w1 + w2 + w3 + w4;
    }

    // Dynamic tornado S-curve bend, helical swirl & billowing turbulence
    if (uEnableSwirl > 0.5) {
        float hNorm = clamp(height / 8.0, 0.0, 1.5);
        float speedMult = (uEnableSwirl > 1.5 && uEnableSwirl < 2.5) ? 1.55 : 1.0;
        if (uEnableSwirl > 2.5) {
            // Ground dust collar: chaotic radial billowing skirt
            float ang = uTime * 4.2 + height * 2.2;
            float ca = cos(ang), sa = sin(ang);
            p.xz = mat2(ca, -sa, sa, ca) * p.xz;
            n.xz = mat2(ca, -sa, sa, ca) * n.xz;
            float billow = 1.0 + 0.14 * sin(uTime * 5.0 + atan(aPos.z, aPos.x) * 4.0 + height * 3.0);
            p.xz *= billow;
        } else {
            // Helical rotation + surface ripples + organic S-curve sway
            float angOff = uTime * 3.2 * speedMult + height * 1.35;
            float ca = cos(angOff), sa = sin(angOff);
            p.xz = mat2(ca, -sa, sa, ca) * p.xz;
            n.xz = mat2(ca, -sa, sa, ca) * n.xz;

            float pulse = 1.0 + 0.085 * sin(uTime * 5.2 + height * 3.1)
                              + 0.045 * cos(uTime * 8.3 - height * 6.4);
            p.xz *= pulse;

            // Realistic S-bend curvature along the vortex column
            float swayMask = smoothstep(0.0, 0.55, hNorm) * (1.0 - 0.35 * smoothstep(0.85, 1.35, hNorm));
            float bendX = sin(height * 0.42 - uTime * 1.45) * 0.42 + cos(uTime * 0.72) * 0.22;
            float bendZ = cos(height * 0.36 - uTime * 1.15) * 0.38 + sin(uTime * 0.58) * 0.22;
            p.x += bendX * swayMask;
            p.z += bendZ * swayMask;
        }
    }

    // Wind bending (trees leaning & fluttering into tornado inflow)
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

    vec4 worldPos = uModel * vec4(p, 1.0);
    vWorldPos = worldPos.xyz;
    vLocalPos = aPos;
    vNormal = normalize(uNormalMat * n);
    vCol = aCol;
    vUV = aUV;
    vHeight = height;
    vLightSpacePos = uLightSpace * worldPos;
    gl_Position = uProj * uView * worldPos;
}
