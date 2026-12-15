#version 330 core
in vec3 vNormal;
in vec3 vWorldPos;
in vec3 vTint;
in vec2 vUV;
in float vHeight;
in vec4 vLightSpacePos;
out vec4 FragColor;

uniform sampler2D uAlbedo;
uniform int   uUseCutout;       // 1 = grass/foliage alpha cutout, 0 = solid rock/hay bale
uniform sampler2D uShadowMap;
uniform int   uShadowsEnabled;
uniform vec3  uCamPos;
uniform float uTimeOfDay;
uniform float uWeather;
uniform float uEFScale;
uniform float uLightningFlash;
uniform vec2  uTornadoPos;
uniform float uTornadoScale;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.5);
    return fract(p.x * p.y);
}

vec3 acesToneMap(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

float calcShadowFast(vec4 lsPos, vec3 N, vec3 L) {
    if (uShadowsEnabled == 0) return 1.0;
    vec3 proj = lsPos.xyz / max(lsPos.w, 0.0001);
    proj = proj * 0.5 + 0.5;
    if (proj.z > 0.999 || proj.x <= 0.01 || proj.x >= 0.99 || proj.y <= 0.01 || proj.y >= 0.99)
        return 1.0;
    float bias = max(0.0018 * (1.0 - max(dot(N, L), 0.0)), 0.0007);
    vec2 ts = vec2(1.0) / vec2(textureSize(uShadowMap, 0));
    float vis = 0.0;
    vis += (proj.z - bias <= texture(uShadowMap, proj.xy + vec2(-0.7, -0.7) * ts).r) ? 1.0 : 0.0;
    vis += (proj.z - bias <= texture(uShadowMap, proj.xy + vec2( 0.7, -0.7) * ts).r) ? 1.0 : 0.0;
    vis += (proj.z - bias <= texture(uShadowMap, proj.xy + vec2(-0.7,  0.7) * ts).r) ? 1.0 : 0.0;
    vis += (proj.z - bias <= texture(uShadowMap, proj.xy + vec2( 0.7,  0.7) * ts).r) ? 1.0 : 0.0;
    return vis * 0.25;
}

void main() {
    vec3 base = vTint;
    if (uUseCutout == 1) {
        vec4 tex = texture(uAlbedo, vUV);
        if (tex.a < 0.38) discard;
        base *= tex.rgb;
    }

    vec3 N = normalize(vNormal);
    if (uUseCutout == 1) {
        // Soft upward-biased grass normal so crossed cards blend seamlessly with terrain lighting
        N = normalize(mix(vec3(0.0, 1.0, 0.0), gl_FrontFacing ? N : -N, 0.32));
    }
    vec3 V = normalize(uCamPos - vWorldPos);

    float sunAngle = (uTimeOfDay - 0.25) * 6.2831853;
    vec3 sunDir = normalize(vec3(cos(sunAngle) * 0.72, sin(sunAngle), -0.45));
    vec3 moonDir = normalize(vec3(-sunDir.x, max(-sunDir.y, 0.28), -sunDir.z));
    float sunElev = sunDir.y;
    float dayBright = smoothstep(-0.12, 0.25, sunElev);
    float dusk = smoothstep(0.45, 0.0, abs(sunElev)) * smoothstep(-0.18, 0.06, sunElev);
    float storm = clamp(uWeather, 0.0, 1.0);
    float efNorm = clamp(uEFScale / 5.0, 0.0, 1.0);

    vec3 L = (sunElev >= -0.04) ? sunDir : moonDir;
    vec3 sunColor = mix(vec3(1.45, 0.68, 0.30), vec3(1.38, 1.24, 1.08), smoothstep(0.0, 0.42, sunElev)) * mix(1.0, 0.76, storm);
    vec3 moonColor = vec3(0.28, 0.38, 0.58) * mix(1.0, 0.68, storm);
    vec3 directCol = mix(moonColor, sunColor, dayBright);

    vec3 skyAmbClear = mix(vec3(0.055, 0.08, 0.14), vec3(0.24, 0.34, 0.48), dayBright);
    skyAmbClear = mix(skyAmbClear, vec3(0.36, 0.20, 0.15), dusk * 0.55);
    vec3 skyAmbStorm = mix(vec3(0.045, 0.06, 0.095), vec3(0.14, 0.18, 0.22), dayBright);
    skyAmbStorm = mix(skyAmbStorm, vec3(0.12, 0.17, 0.16), efNorm * 0.45);
    vec3 skyAmb = mix(skyAmbClear, skyAmbStorm, storm * 0.85);
    vec3 groundAmb = mix(vec3(0.025, 0.028, 0.032), vec3(0.10, 0.095, 0.075), dayBright) * mix(1.0, 0.70, storm);

    vec3 clearHorizon = vec3(0.55, 0.68, 0.84);
    vec3 duskHorizon  = vec3(0.95, 0.40, 0.16);
    vec3 nightHorizon = vec3(0.025, 0.034, 0.048);
    vec3 stormHorizonDay = mix(vec3(0.15, 0.18, 0.22), vec3(0.13, 0.19, 0.17), efNorm * 0.50);
    vec3 fogColor = mix(nightHorizon, clearHorizon, dayBright);
    fogColor = mix(fogColor, duskHorizon, dusk * 0.85);
    vec3 sFog = mix(nightHorizon, stormHorizonDay, dayBright);
    sFog = mix(sFog, vec3(0.45, 0.26, 0.16), dusk * 0.45);
    fogColor = mix(fogColor, sFog, storm * 0.82) + vec3(0.32, 0.38, 0.50) * uLightningFlash * 0.45;

    float shadow = calcShadowFast(vLightSpacePos, N, L);
    float NdotL = max(dot(N, L), 0.0);
    vec3 hemiLight = mix(groundAmb, skyAmb, N.y * 0.5 + 0.5);
    vec3 lightningCol = vec3(0.72, 0.82, 1.0) * uLightningFlash;

    // Grounded AO at base of tufts/rocks + backlit grass translucency
    float rootAO = (uUseCutout == 1) ? mix(0.48, 1.05, clamp(vHeight * 1.4, 0.0, 1.0)) : 1.0;
    float sss = (uUseCutout == 1) ? pow(clamp(dot(V, -L), 0.0, 1.0), 3.0) * 0.38 * dayBright * shadow : 0.0;

    // Rock micro-speckle & subtle mossy top
    if (uUseCutout == 0) {
        float grit = hash21(floor(vWorldPos.xz * 8.0 + vWorldPos.y * 6.0));
        base *= (0.86 + 0.26 * grit);
    }

    float torDist = length(vWorldPos.xz - uTornadoPos);
    float torAO = mix(0.45, 1.0, smoothstep(0.6 * uTornadoScale, 3.8 * uTornadoScale, torDist));

    vec3 col = base * rootAO * (hemiLight + directCol * NdotL * shadow + lightningCol * (0.4 + 0.6 * NdotL))
             + base * directCol * sss;
    col *= torAO;

    // Aerial perspective synced with fragment.glsl
    float dist = max(length(uCamPos - vWorldPos) - 10.0, 0.0);
    float fogDensity = mix(0.0028, 0.0074, storm) * (1.0 + efNorm * 0.35);
    float fogFactor = clamp(1.0 - exp(-dist * fogDensity), 0.0, 0.92);
    col = mix(col, fogColor, fogFactor);

    col = acesToneMap(col * 1.08);
    col = pow(max(col, vec3(0.0)), vec3(1.0 / 2.2));
    FragColor = vec4(col, 1.0);
}
