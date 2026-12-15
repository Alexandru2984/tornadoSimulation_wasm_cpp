#version 330 core
// Hardware-instanced 3D ground cover (grass/wheat tufts, field boulders, hay bales)
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aCol;
layout(location = 3) in vec2 aUV;
// Per-instance attributes (divisor = 1)
layout(location = 4) in vec4 iPosScale;   // xyz = world pos, w = uniform scale
layout(location = 5) in vec4 iRotTint;    // x = yaw rad, yzw = RGB tint multiplier

out vec3 vNormal;
out vec3 vWorldPos;
out vec3 vTint;
out vec2 vUV;
out float vHeight;
out vec4 vLightSpacePos;

uniform mat4 uProj;
uniform mat4 uView;
uniform mat4 uLightSpace;
uniform vec3 uCamPos;
uniform float uTime;
uniform vec2 uTornadoPos;
uniform float uTornadoScale;
uniform float uWeather;
uniform float uWindFactor;   // 1.0 for grass/wheat, 0.0 for boulders/hay bales
uniform float uFadeNear;
uniform float uFadeFar;

void main() {
    float scale = iPosScale.w;
    float camDist = length(iPosScale.xyz - uCamPos);
    float distFade = 1.0 - smoothstep(uFadeNear, uFadeFar, camDist);
    scale *= distFade;

    float yaw = iRotTint.x;
    float cy = cos(yaw), sy = sin(yaw);
    vec3 p = aPos * scale;
    vec3 n = aNormal;

    // Rotate around Y by instance yaw
    p = vec3(p.x * cy - p.z * sy, p.y, p.x * sy + p.z * cy);
    n = vec3(n.x * cy - n.z * sy, n.y, n.x * sy + n.z * cy);

    vec3 worldPos = iPosScale.xyz + p;

    // Gusty storm wind + tornado inflow sway for flexible grass & wheat blades
    if (uWindFactor > 0.01 && aPos.y > 0.02 && scale > 0.001) {
        float hFlex = clamp(aPos.y * aPos.y, 0.0, 2.0);
        // Rolling wind wave across fields
        float gust = sin(uTime * (2.6 + uWeather * 2.4) + iPosScale.x * 0.42 + iPosScale.z * 0.28)
                   + 0.45 * cos(uTime * 4.8 + iPosScale.x * 1.1 - iPosScale.z * 0.8);
        vec2 windPush = vec2(0.14 + 0.16 * uWeather, 0.06 + 0.08 * uWeather) * gust;

        // Strong swirl inflow near the tornado funnel
        vec2 toTor = uTornadoPos - iPosScale.xz;
        float td = length(toTor);
        if (td > 0.15 && td < 22.0 * uTornadoScale) {
            vec2 rdir = toTor / td;
            vec2 tang = vec2(-rdir.y, rdir.x);
            float pull = (1.0 - td / (22.0 * uTornadoScale));
            windPush += (rdir * 0.55 + tang * 0.85) * (pull * pull * 1.15);
        }
        worldPos.xz += windPush * hFlex * uWindFactor * scale;
        worldPos.y -= min(length(windPush) * 0.18 * hFlex * scale, aPos.y * scale * 0.35);
    }

    vWorldPos = worldPos;
    vNormal = normalize(n);
    vTint = aCol * iRotTint.yzw;
    vUV = aUV;
    vHeight = clamp(aPos.y, 0.0, 1.5);
    vLightSpacePos = uLightSpace * vec4(worldPos, 1.0);
    gl_Position = uProj * uView * vec4(worldPos, 1.0);
}
