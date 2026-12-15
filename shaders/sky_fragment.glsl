#version 330 core
in vec2 vNDC;
out vec4 FragColor;

uniform float uLightningFlash;
uniform float uTime;
uniform float uTimeOfDay;
uniform float uWeather;      // 0 = clear, 1 = full storm
uniform float uEFScale;      // 0..5
uniform vec3  uCamPos;
uniform vec3  uCamForward;
uniform vec3  uCamRight;
uniform vec3  uCamUp;
uniform float uTanHalfFov;
uniform float uAspect;
uniform vec2  uTornadoPos;
uniform float uTornadoScale;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float vnoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * vnoise(p);
        p = rot * p * 2.03 + vec2(17.1, 31.7);
        a *= 0.5;
    }
    return v;
}

vec3 acesToneMap(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 rd = normalize(
        uCamForward +
        vNDC.x * uAspect * uTanHalfFov * uCamRight +
        vNDC.y * uTanHalfFov * uCamUp
    );

    float sunAngle = (uTimeOfDay - 0.25) * 6.2831853;
    vec3 sunDir = normalize(vec3(cos(sunAngle) * 0.72, sin(sunAngle), -0.45));
    vec3 moonDir = normalize(vec3(-sunDir.x, max(-sunDir.y, 0.22), -sunDir.z));

    float sunElev = sunDir.y;
    float dayBright = smoothstep(-0.12, 0.25, sunElev);
    float dusk = smoothstep(0.45, 0.0, abs(sunElev)) * smoothstep(-0.18, 0.06, sunElev);
    float storm = clamp(uWeather, 0.0, 1.0);
    float efNorm = clamp(uEFScale / 5.0, 0.0, 1.0);

    // Base atmospheric palette (linear space)
    vec3 clearZenith  = vec3(0.11, 0.27, 0.62);
    vec3 clearHorizon = vec3(0.55, 0.68, 0.84);

    vec3 duskZenith   = vec3(0.08, 0.10, 0.22);
    vec3 duskHorizon  = vec3(0.95, 0.40, 0.16);

    vec3 nightZenith  = vec3(0.012, 0.018, 0.036);
    vec3 nightHorizon = vec3(0.035, 0.048, 0.075);

    // Storm supercell palette (rich dramatic slate-indigo + brooding severe-weather depth)
    vec3 stormZenithDay  = mix(vec3(0.024, 0.036, 0.062), vec3(0.018, 0.042, 0.040), efNorm * 0.60);
    vec3 stormHorizonDay = mix(vec3(0.15, 0.18, 0.22), vec3(0.13, 0.19, 0.17), efNorm * 0.50);
    vec3 stormZenithNight = vec3(0.008, 0.012, 0.022);
    vec3 stormHorizonNight = vec3(0.025, 0.034, 0.048);

    vec3 zenith  = mix(nightZenith,  clearZenith,  dayBright);
    vec3 horizon = mix(nightHorizon, clearHorizon, dayBright);
    zenith  = mix(zenith,  duskZenith,  dusk * 0.85);
    horizon = mix(horizon, duskHorizon, dusk * 0.85);

    vec3 sZenith  = mix(stormZenithNight,  stormZenithDay,  dayBright);
    vec3 sHorizon = mix(stormHorizonNight, stormHorizonDay, dayBright);
    sHorizon = mix(sHorizon, vec3(0.45, 0.26, 0.16), dusk * 0.45);

    zenith  = mix(zenith,  sZenith,  storm * 0.88);
    horizon = mix(horizon, sHorizon, storm * 0.82);

    float upT = clamp(rd.y, 0.0, 1.0);
    vec3 sky = mix(horizon, zenith, pow(upT, 0.52));

    // Below-horizon earth haze blend
    if (rd.y < 0.0) {
        vec3 groundMist = horizon * 0.48;
        sky = mix(horizon, groundMist, clamp(-rd.y * 4.5, 0.0, 1.0));
    }

    // Sun disk & Mie scatter glow
    float sunDot = max(dot(rd, sunDir), 0.0);
    float sunVis = (1.0 - storm * 0.78) * smoothstep(-0.08, 0.08, sunElev);
    vec3 sunCol = mix(vec3(1.0, 0.46, 0.18), vec3(1.0, 0.92, 0.78), smoothstep(0.0, 0.42, sunElev));
    float mieHalo = pow(sunDot, 7.0) * 0.32 + pow(sunDot, 64.0) * 0.55;
    float sunDisk = smoothstep(0.9982, 0.9994, sunDot) * 2.4;
    sky += sunCol * (mieHalo + sunDisk) * sunVis;

    // Moon & subtle stars at night
    float nightVis = 1.0 - smoothstep(-0.18, 0.06, sunElev);
    if (nightVis > 0.01 && rd.y > 0.0) {
        float moonDot = max(dot(rd, moonDir), 0.0);
        float moonVis = nightVis * (1.0 - storm * 0.65);
        sky += vec3(0.48, 0.58, 0.78) * (pow(moonDot, 18.0) * 0.16 + smoothstep(0.9988, 0.9995, moonDot) * 0.9) * moonVis;

        // Sharp spherical-projected starfield
        vec2 starUV = rd.xz / (rd.y + 0.35) * 140.0;
        vec2 cell = floor(starUV);
        vec2 local = fract(starUV) - 0.5;
        float rnd = hash21(cell);
        if (rnd > 0.992) {
            float d = length(local);
            float twinkle = 0.65 + 0.35 * sin(uTime * 3.0 + rnd * 90.0);
            float star = smoothstep(0.22, 0.02, d) * twinkle * smoothstep(0.04, 0.28, rd.y);
            sky += vec3(0.75, 0.84, 1.0) * star * nightVis * (1.0 - storm * 0.85);
        }
    }

    // 3D plane-projected storm cloud layers + overhead rotating supercell mesocyclone
    if (rd.y > 0.008) {
        // High anvil clouds
        float tHigh = 52.0 / max(rd.y, 0.045);
        vec2 pHigh = uCamPos.xz + rd.xz * tHigh;
        float distFadeHigh = exp(-tHigh * 0.0012);
        float cHigh = fbm(pHigh * 0.0065 + vec2(uTime * 0.018, uTime * 0.009));
        float covHigh = smoothstep(0.36 - storm * 0.18, 0.76, cHigh) * distFadeHigh;

        // Low dramatic storm cloud deck (altitude ~17m so supercell structure looms overhead!)
        float cloudAlt = 17.5;
        float tLow = (cloudAlt - uCamPos.y) / max(rd.y, 0.030);
        if (tLow > 0.0) {
            vec2 pLow = uCamPos.xz + rd.xz * tLow;
            float distFadeLow = exp(-tLow * 0.0036);

            // Swirling supercell wall cloud centered directly over uTornadoPos!
            vec2 relTor = pLow - uTornadoPos;
            float torR = length(relTor);
            float mesoRadius = 18.0 + uTornadoScale * 12.0;
            float mesoMask = smoothstep(mesoRadius * 2.1, mesoRadius * 0.12, torR);
            float ang = atan(relTor.y, relTor.x);
            float spiralAng = ang + mesoMask * (4.2 - torR * 0.045) - uTime * (0.48 + efNorm * 0.38);
            vec2 swirlP = vec2(cos(spiralAng), sin(spiralAng)) * torR;
            vec2 cloudSample = mix(pLow, uTornadoPos + swirlP, mesoMask * 0.88);

            float cLow1 = fbm(cloudSample * 0.026 + vec2(uTime * 0.045, -uTime * 0.025));
            float cLow2 = fbm(cloudSample * 0.062 - vec2(uTime * 0.075, uTime * 0.032));
            float density = cLow1 * 0.62 + cLow2 * 0.38;

            float threshold = mix(0.58, 0.30, storm);
            float cloudAlpha = smoothstep(threshold, threshold + 0.30, density);
            // Supercell wall cloud thickens dramatically directly over tornado
            cloudAlpha = clamp(cloudAlpha + mesoMask * (0.55 + 0.35 * storm), 0.0, 1.0) * distFadeLow;

            // High-contrast cloud self-shading: crisp sunlit silver/amber rims vs dark brooding thunderhead bases
            float sunEdge = fbm(cloudSample * 0.026 + sunDir.xz * 0.55 + vec2(uTime * 0.045, -uTime * 0.025));
            float edgeLight = clamp((density - sunEdge) * 3.8 + 0.34, 0.0, 1.0);

            vec3 cloudBright = mix(vec3(0.07, 0.10, 0.15), vec3(0.92, 0.88, 0.82), dayBright);
            cloudBright = mix(cloudBright, vec3(1.18, 0.56, 0.28), dusk * 0.80);
            vec3 cloudDark = mix(vec3(0.009, 0.013, 0.022), vec3(0.036, 0.046, 0.066), dayBright);
            cloudDark = mix(cloudDark, vec3(0.028, 0.062, 0.056), efNorm * storm * 0.60);

            // Deepened wall cloud lowering directly above the tornado funnel
            float wallDarken = smoothstep(mesoRadius * 1.25, mesoRadius * 0.08, torR);
            vec3 cCol = mix(cloudDark, cloudBright, pow(edgeLight, 1.35) * (1.0 - storm * 0.38) * (1.0 - wallDarken * 0.78));

            // Forward scatter silver lining near sun
            cCol += sunCol * pow(sunDot, 9.0) * (1.0 - cloudAlpha * 0.50) * 0.65 * dayBright;

            // Internal sheet lightning inside the supercell clouds
            float boltCenter = smoothstep(mesoRadius * 1.5, 2.0, torR) * 0.75 + 0.25;
            float sheetPattern = smoothstep(0.42, 0.76, cLow2);
            cCol += vec3(0.75, 0.86, 1.0) * uLightningFlash * (0.65 + 1.6 * sheetPattern * boltCenter);

            // Blend high anvil then low storm deck
            vec3 highCol = mix(cloudDark * 1.3, cloudBright, 0.68) + vec3(0.55, 0.65, 0.85) * uLightningFlash * 0.35;
            sky = mix(sky, highCol, covHigh * 0.50);
            sky = mix(sky, cCol, cloudAlpha * 0.96);
        }
    }

    // Subtle low horizon mist veil (keeps supercell clouds clearly visible above horizon!)
    float horizonVeil = exp(-abs(rd.y) * 16.5);
    vec3 fogHorizon = horizon + vec3(0.32, 0.38, 0.50) * uLightningFlash * 0.45;
    sky = mix(sky, fogHorizon, horizonVeil * (0.28 + 0.26 * storm));

    // Global lightning ambience
    sky += vec3(0.32, 0.40, 0.56) * uLightningFlash * 0.45;

    // Filmic tone mapping + sRGB gamma
    sky = acesToneMap(sky);
    sky = pow(max(sky, vec3(0.0)), vec3(1.0 / 2.2));
    FragColor = vec4(sky, 1.0);
}
