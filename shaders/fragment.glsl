#version 330 core
in vec3 vCol;
in vec3 vNormal;
in vec3 vWorldPos;
in vec3 vLocalPos;
in float vHeight;
in vec2 vUV;
in vec4 vLightSpacePos;
out vec4 FragColor;

uniform vec3  uTint;
uniform vec3  uCamPos;
uniform float uOpacity;
uniform int   uObjType;       // 0/4=tornado, 1=house, 2=tree, 3=ground, 5=prop/veh/animal/debris, 6=water, 7=scorch, 8=emissive
uniform int   uHasAlbedo;
uniform sampler2D uAlbedo;
uniform sampler2D uShadowMap;
uniform int   uShadowsEnabled;
uniform float uLightningFlash;
uniform float uTimeOfDay;     // 0=midnight, 0.25=sunrise, 0.5=noon, 0.75=sunset
uniform float uTime;
uniform float uWaterLevel;
uniform float uWeather;       // 0=clear, 1=storm
uniform float uEFScale;       // 0..5
uniform vec2  uTornadoPos;
uniform float uTornadoScale;
uniform vec3  uBiomeTint;
uniform vec2  uRoadOffset;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.5);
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

float fbm3(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 3; ++i) {
        v += a * vnoise(p);
        p = rot * p * 2.04 + vec2(13.7, 29.3);
        a *= 0.5;
    }
    return v;
}

float fbm4(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * vnoise(p);
        p = rot * p * 2.02 + vec2(7.3, 19.1);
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

float calcShadow(vec4 lsPos, vec3 N, vec3 L) {
    if (uShadowsEnabled == 0) return 1.0;
    vec3 proj = lsPos.xyz / max(lsPos.w, 0.0001);
    proj = proj * 0.5 + 0.5;
    if (proj.z > 0.999 || proj.x <= 0.005 || proj.x >= 0.995 || proj.y <= 0.005 || proj.y >= 0.995)
        return 1.0;

    float ndl = max(dot(N, L), 0.0);
    float bias = max(0.0022 * (1.0 - ndl), 0.0008);

    vec2 texelSize = vec2(1.0) / vec2(textureSize(uShadowMap, 0));
    float vis = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float d = texture(uShadowMap, proj.xy + vec2(float(x), float(y)) * texelSize).r;
            vis += (proj.z - bias <= d) ? 1.0 : 0.0;
        }
    }
    vis /= 9.0;

    // Soft fade near shadow map borders
    vec2 edge = min(proj.xy, 1.0 - proj.xy);
    float borderFade = smoothstep(0.01, 0.12, min(edge.x, edge.y));
    return mix(1.0, vis, borderFade);
}

void main() {
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);

    // Sun & moon lighting synced with sky_fragment.glsl
    float sunAngle = (uTimeOfDay - 0.25) * 6.2831853;
    vec3 sunDir = normalize(vec3(cos(sunAngle) * 0.72, sin(sunAngle), -0.45));
    vec3 moonDir = normalize(vec3(-sunDir.x, max(-sunDir.y, 0.28), -sunDir.z));

    float sunElev = sunDir.y;
    float dayBright = smoothstep(-0.12, 0.25, sunElev);
    float dusk = smoothstep(0.45, 0.0, abs(sunElev)) * smoothstep(-0.18, 0.06, sunElev);
    float storm = clamp(uWeather, 0.0, 1.0);
    float efNorm = clamp(uEFScale / 5.0, 0.0, 1.0);

    // Active directional light (crisp dramatic sunlight breaking through storm clouds)
    vec3 L = (sunElev >= -0.04) ? sunDir : moonDir;
    vec3 sunColor = mix(vec3(1.45, 0.68, 0.30), vec3(1.38, 1.24, 1.08), smoothstep(0.0, 0.42, sunElev));
    sunColor *= mix(1.0, 0.76, storm);
    vec3 moonColor = vec3(0.28, 0.38, 0.58) * mix(1.0, 0.68, storm);
    vec3 directCol = mix(moonColor, sunColor, dayBright);

    // Hemisphere ambient (cool storm sky above, deep earth bounce below for crisp shadow contrast)
    vec3 skyAmbClear = mix(vec3(0.055, 0.08, 0.14), vec3(0.24, 0.34, 0.48), dayBright);
    skyAmbClear = mix(skyAmbClear, vec3(0.36, 0.20, 0.15), dusk * 0.55);
    vec3 skyAmbStorm = mix(vec3(0.045, 0.06, 0.095), vec3(0.14, 0.18, 0.22), dayBright);
    skyAmbStorm = mix(skyAmbStorm, vec3(0.12, 0.17, 0.16), efNorm * 0.45);
    vec3 skyAmb = mix(skyAmbClear, skyAmbStorm, storm * 0.85);
    vec3 groundAmb = mix(vec3(0.025, 0.028, 0.032), vec3(0.10, 0.095, 0.075), dayBright) * mix(1.0, 0.70, storm);

    // Horizon fog color matching sky_fragment.glsl exactly
    vec3 clearHorizon = vec3(0.55, 0.68, 0.84);
    vec3 duskHorizon  = vec3(0.95, 0.40, 0.16);
    vec3 nightHorizon = vec3(0.032, 0.042, 0.056);
    vec3 stormHorizonDay   = mix(vec3(0.18, 0.21, 0.25), vec3(0.16, 0.21, 0.19), efNorm * 0.45);
    vec3 stormHorizonNight = vec3(0.032, 0.042, 0.056);
    vec3 fogColor = mix(nightHorizon, clearHorizon, dayBright);
    fogColor = mix(fogColor, duskHorizon, dusk * 0.85);
    vec3 sFog = mix(stormHorizonNight, stormHorizonDay, dayBright);
    sFog = mix(sFog, vec3(0.45, 0.26, 0.16), dusk * 0.45);
    fogColor = mix(fogColor, sFog, storm * 0.82);
    fogColor += vec3(0.32, 0.38, 0.50) * uLightningFlash * 0.45;

    // Grounded shadow beneath tornado vortex
    float torDist = length(vWorldPos.xz - uTornadoPos);
    float torAO = mix(0.48, 1.0, smoothstep(0.6 * uTornadoScale, 3.6 * uTornadoScale, torDist));

    float shadow = calcShadow(vLightSpacePos, N, L);
    float NdotL = max(dot(N, L), 0.0);
    vec3 H = normalize(L + V);
    float NdotH = max(dot(N, H), 0.0);
    float hemiT = N.y * 0.5 + 0.5;
    vec3 hemiLight = mix(groundAmb, skyAmb, hemiT);
    vec3 lightningCol = vec3(0.68, 0.78, 0.98) * uLightningFlash;

    vec3 outCol = vec3(0.0);
    float outAlpha = uOpacity;

    if (uObjType == 1) {
        // ── Buildings / Houses (architectural multi-part shading, shadows & warm glowing windows) ──
        bool isGlass = (vCol.b > vCol.r + 0.10 && vCol.b > 0.35 && vCol.r < 0.42);
        // Apply per-house wall tint primarily to light stucco/clapboard surfaces so roofs,
        // brick chimneys, dark trim and stone foundations stay true to their material palette.
        float lum = dot(vCol, vec3(0.3, 0.59, 0.11));
        float tintMask = smoothstep(0.55, 0.80, lum) * (1.0 - float(isGlass));
        vec3 base = vCol * mix(vec3(1.0), uTint, 0.35 + 0.65 * tintMask);
        if (uHasAlbedo == 1 && !isGlass) {
            vec3 al = texture(uAlbedo, vUV * 1.6).rgb;
            base *= mix(vec3(1.0), al * 1.06, 0.45);
        }
        // Subtle weathering noise (foundation dirt + facade grain)
        float grain = fbm3(vWorldPos.xz * 2.8 + vec2(vWorldPos.y * 4.5, 0.0));
        float baseAO = smoothstep(0.0, 0.32, vHeight) * 0.24 + 0.76;
        base *= (0.90 + 0.16 * grain) * baseAO;

        float specPow = 28.0;
        float specInt = 0.16;
        vec3 emissive = vec3(0.0);

        if (isGlass) {
            float fres = pow(1.0 - max(dot(N, V), 0.0), 3.0);
            vec3 refl = mix(fogColor * 0.65, vec3(0.75, 0.85, 0.95), fres);
            base = mix(vec3(0.05, 0.08, 0.12), refl, 0.50 + 0.35 * dayBright);
            specPow = 96.0;
            specInt = 0.90;
            float nightGlow = smoothstep(0.52, 0.08, dayBright) + storm * 0.32;
            float litSeed = hash21(floor(vWorldPos.xz * 0.35));
            if (litSeed > 0.20) {
                emissive = vec3(1.25, 0.76, 0.28) * clamp(nightGlow, 0.0, 1.0) * (0.60 + 0.40 * litSeed);
            }
        } else if (lum > 0.62 && abs(vCol.r - vCol.b) < 0.08 && vHeight > 0.9) {
            // Galvanized steel silos / metal tanks get crisp metallic sheen
            specPow = 54.0;
            specInt = 0.42;
        }

        float spec = pow(NdotH, specPow) * specInt * shadow;
        vec3 lit = base * (hemiLight + directCol * NdotL * shadow + lightningCol * (0.45 + 0.55 * NdotL))
                 + directCol * spec + emissive;
        outCol = lit * torAO;
        outAlpha = clamp(uOpacity, 0.92, 1.0);

    } else if (uObjType == 2) {
        // ── Trees (directional sun + PCF shadow + foliage subsurface scattering + canopy AO) ──
        vec3 base = vCol * uTint;
        bool isTrunk = (vCol.r > vCol.g * 1.08) || (vHeight < 0.52 && vCol.r > 0.65 && vCol.b > 0.65);
        if (!isTrunk) {
            if (vCol.r > 0.70 && vCol.g > 0.75 && vCol.b > 0.70) {
                base = mix(vec3(0.06, 0.17, 0.06), vec3(0.11, 0.26, 0.08), smoothstep(0.45, 1.4, vHeight));
            }
            float leafNoise = fbm3(vWorldPos.xz * 2.4 + vec2(vWorldPos.y * 2.2, 0.0));
            base *= mix(vec3(0.76, 0.84, 0.75), vec3(1.18, 1.22, 1.04), leafNoise);
            base *= mix(vec3(1.0), uBiomeTint, 0.35);
        } else {
            if (vCol.r > 0.65 && vCol.b > 0.65) {
                base = vec3(0.20, 0.13, 0.075);
            }
            float bark = vnoise(vec2(atan(vLocalPos.z, vLocalPos.x) * 4.0, vLocalPos.y * 9.0));
            base *= (0.76 + 0.38 * bark);
        }
        float canopyAO = clamp(0.62 + 0.42 * smoothstep(0.15, 1.35, vHeight), 0.55, 1.05);
        // Backlit foliage translucency (subsurface scattering)
        float sss = isTrunk ? 0.0 : pow(clamp(dot(V, -L), 0.0, 1.0), 3.0) * 0.28 * dayBright * shadow;
        vec3 lit = base * canopyAO * (hemiLight + directCol * NdotL * shadow + lightningCol * 0.5)
                 + base * directCol * sss;
        outCol = lit * torAO;
        outAlpha = clamp(uOpacity, 0.90, 1.0);

    } else if (uObjType == 3) {
        // ── Terrain Ground (multi-scale FBM meadows, crop fields, slope rock, shoreline, shadows) ──
        vec2 wp = vWorldPos.xz;
        float nMacro = fbm4(wp * 0.028);
        float nMid   = fbm3(wp * 0.14);
        float nMicro = vnoise(wp * 1.35);

        // Rich realistic prairie & farmland grass palette (natural deep earthy tones)
        vec3 lushGrass  = vec3(0.085, 0.175, 0.055) * uBiomeTint;
        vec3 dryPrairie = vec3(0.21, 0.19, 0.082)   * uBiomeTint;
        vec3 wheatField = vec3(0.36, 0.27, 0.095)   * mix(vec3(1.0), uBiomeTint, 0.5);
        vec3 dirtCol    = vec3(0.18, 0.14, 0.095);
        vec3 rockCol    = vec3(0.22, 0.21, 0.20);
        vec3 snowCol    = vec3(0.76, 0.79, 0.84);
        vec3 wetSand    = vec3(0.26, 0.22, 0.15);

        // Patchy farmland / wheat fields + organic grass meadows on rolling terrain
        float fieldPattern = smoothstep(0.54, 0.72, fbm3(floor(wp * 0.042) * 0.75 + nMacro * 0.35));
        float rowLines = 0.88 + 0.12 * sin((wp.x * 1.1 + wp.y * 0.35) * 2.4);
        vec3 grassCol = mix(lushGrass, dryPrairie, smoothstep(0.28, 0.74, nMacro));
        grassCol = mix(grassCol, wheatField * rowLines, fieldPattern * smoothstep(2.6, 1.4, vWorldPos.y) * smoothstep(0.7, 1.1, vWorldPos.y));

        // Crisp multi-frequency grass tufts & dark soil micro-grain (ZERO grid seams)
        float nFine = vnoise(wp * 4.2);
        grassCol *= (0.78 + 0.36 * nMid) * (0.86 + 0.26 * nMicro) * (0.92 + 0.16 * nFine);

        // Height & slope stratification
        float h = vWorldPos.y;
        float slope = 1.0 - clamp(N.y, 0.0, 1.0);
        vec3 surf = grassCol;

        // Shoreline wet sand/pebbles near water
        float shore = 1.0 - smoothstep(uWaterLevel - 0.15, uWaterLevel + 0.55, h);
        surf = mix(surf, wetSand * (0.82 + 0.28 * nMicro), shore);
        // Darkened wet edge right next to water
        float wetEdge = 1.0 - smoothstep(uWaterLevel - 0.05, uWaterLevel + 0.22, h);
        surf *= mix(1.0, 0.62, wetEdge);

        // Highland rock & subtle snow caps
        float rockBand = smoothstep(2.4, 4.4, h);
        float slopeRock = smoothstep(0.14, 0.34, slope + (nMid - 0.5) * 0.12);
        vec3 rockDetail = mix(dirtCol, rockCol, smoothstep(0.3, 0.7, nMid)) * (0.84 + 0.30 * nMicro);
        surf = mix(surf, rockDetail, clamp(max(rockBand * 0.75, slopeRock), 0.0, 1.0));
        float snowBand = smoothstep(4.6, 6.2, h - slope * 1.5);
        surf = mix(surf, snowCol, snowBand);

        // ── Crisp per-pixel County Asphalt Road Network (synced with sampleRoadNetwork in C++) ──
        float roadWetness = 0.0;
        if (h > uWaterLevel + 0.16) {
            float period = 56.0;
            float wx = (wp.x + uRoadOffset.x) + sin((wp.y + uRoadOffset.y) * 0.032) * 7.5 + cos((wp.y + uRoadOffset.y) * 0.015) * 3.5;
            float wz = (wp.y + uRoadOffset.y) + cos((wp.x + uRoadOffset.x) * 0.030) * 7.5 + sin((wp.x + uRoadOffset.x) * 0.014) * 3.5;
            float dx = abs(mod(wx + period * 0.5, period) - period * 0.5);
            float dz = abs(mod(wz + period * 0.5, period) - period * 0.5);
            float dxdz = cos((wp.y + uRoadOffset.y) * 0.032) * 0.24 - sin((wp.y + uRoadOffset.y) * 0.015) * 0.0525;
            float dzdx = -sin((wp.x + uRoadOffset.x) * 0.030) * 0.225 + cos((wp.x + uRoadOffset.x) * 0.014) * 0.049;
            float rDistX = dx / sqrt(1.0 + dxdz * dxdz);
            float rDistZ = dz / sqrt(1.0 + dzdx * dzdx);
            float roadDist = min(rDistX, rDistZ);
            float along = (rDistX < rDistZ) ? wp.y : wp.x;

            float dryMask = smoothstep(uWaterLevel + 0.16, uWaterLevel + 0.42, h) * smoothstep(0.32, 0.18, slope);
            float shoulderMask = (1.0 - smoothstep(2.25, 3.35, roadDist)) * dryMask;
            float asphaltMask  = (1.0 - smoothstep(1.95, 2.28, roadDist)) * dryMask;

            // Gravel roadside shoulder
            vec3 gravel = vec3(0.24, 0.21, 0.17) * (0.82 + 0.34 * nFine);
            surf = mix(surf, gravel, shoulderMask * 0.85);

            // Weathered dark asphalt with subtle tire-track darkening & dashed center stripe
            if (asphaltMask > 0.01) {
                float tireWear = smoothstep(0.25, 0.85, abs(roadDist - 0.95));
                vec3 asphalt = mix(vec3(0.055, 0.058, 0.062), vec3(0.088, 0.090, 0.094), tireWear)
                             * (0.86 + 0.28 * nFine);
                // Crisp edge lines & dashed yellow-amber centerline (suppressed inside intersections)
                bool inCrossroad = (rDistX < 2.4 && rDistZ < 2.4);
                float edgeLine = smoothstep(0.11, 0.04, abs(roadDist - 1.72)) * (inCrossroad ? 0.0 : 1.0);
                float dash = step(0.45, fract(along * 0.22));
                float centerLine = smoothstep(0.085, 0.03, roadDist) * dash * (inCrossroad ? 0.0 : 1.0);
                asphalt = mix(asphalt, vec3(0.56, 0.56, 0.54), edgeLine * 0.65);
                asphalt = mix(asphalt, vec3(0.72, 0.56, 0.16), centerLine * 0.82);
                surf = mix(surf, asphalt, asphaltMask);
                roadWetness = asphaltMask * (0.20 + 0.45 * storm);
            }
        }

        // Wet glossy ground/asphalt sheen during rain / near water
        float wetSpec = pow(NdotH, mix(32.0, 68.0, roadWetness)) * (wetEdge * 0.35 + storm * 0.09 + roadWetness * 0.38) * shadow;
        vec3 lit = surf * (hemiLight + directCol * NdotL * shadow + lightningCol * (0.35 + 0.65 * NdotL))
                 + directCol * wetSpec;
        outCol = lit * torAO;
        outAlpha = 1.0;

    } else if (uObjType == 6) {
        // ── Realistic Storm Water (animated wave normals, depth absorption, shoreline foam, Fresnel) ──
        vec2 wp = vWorldPos.xz;
        float t1 = uTime * 1.35;
        float t2 = uTime * 0.92;
        float e = 0.18;
        float h0 = fbm3(wp * 0.55 + vec2(t1 * 0.35, t2 * 0.25)) + 0.45 * vnoise(wp * 1.9 - vec2(t1 * 0.7, -t2 * 0.5));
        float hx = fbm3((wp + vec2(e, 0.0)) * 0.55 + vec2(t1 * 0.35, t2 * 0.25)) + 0.45 * vnoise((wp + vec2(e, 0.0)) * 1.9 - vec2(t1 * 0.7, -t2 * 0.5));
        float hz = fbm3((wp + vec2(0.0, e)) * 0.55 + vec2(t1 * 0.35, t2 * 0.25)) + 0.45 * vnoise((wp + vec2(0.0, e)) * 1.9 - vec2(t1 * 0.7, -t2 * 0.5));
        vec3 waveN = normalize(vec3((h0 - hx) * 1.35, 1.0, (h0 - hz) * 1.35));

        // Concentric chop ripple if tornado is over/near water
        if (torDist < 12.0 * uTornadoScale) {
            float rip = sin(torDist * 3.8 - uTime * 9.0) * exp(-torDist * 0.22);
            vec2 dir = (torDist > 0.01) ? (vWorldPos.xz - uTornadoPos) / torDist : vec2(1.0, 0.0);
            waveN = normalize(waveN + vec3(dir.x, 0.0, dir.y) * rip * 0.35);
        }

        // Depth packed in vCol.r (0 at shoreline, 1 deep)
        float depth = clamp(vCol.r, 0.0, 1.0);
        vec3 shallowCol = mix(vec3(0.06, 0.19, 0.20), vec3(0.11, 0.27, 0.28), dayBright);
        vec3 deepCol    = mix(vec3(0.015, 0.042, 0.075), vec3(0.03, 0.095, 0.15), dayBright);
        vec3 waterBase  = mix(shallowCol, deepCol, smoothstep(0.05, 0.65, depth));

        float fres = 0.04 + 0.96 * pow(1.0 - max(dot(waveN, V), 0.0), 4.0);
        vec3 R = reflect(-V, waveN);
        vec3 skyRefl = mix(fogColor, skyAmb * 1.5, clamp(R.y * 1.4, 0.0, 1.0));
        vec3 col = mix(waterBase * (hemiLight * 1.1 + directCol * max(dot(waveN, L), 0.0) * 0.55), skyRefl, clamp(fres * 0.85, 0.0, 0.88));

        // Crisp sun/moon sparkle + lightning reflection
        vec3 wH = normalize(L + V);
        float wSpec = pow(max(dot(waveN, wH), 0.0), 140.0) * 1.6 * (1.0 - storm * 0.45);
        col += directCol * wSpec + lightningCol * (0.28 + 0.55 * fres);

        // Animated shoreline foam where depth is shallow
        float foamWave = sin(depth * 22.0 - uTime * 3.0 + h0 * 5.0) * 0.5 + 0.5;
        float foam = (1.0 - smoothstep(0.01, 0.16, depth)) * smoothstep(0.32, 0.72, foamWave + 0.35);
        vec3 foamCol = mix(vec3(0.28, 0.32, 0.36), vec3(0.84, 0.88, 0.90), dayBright) + lightningCol * 0.45;
        col = mix(col, foamCol, foam * 0.78);

        outCol = col;
        outAlpha = clamp(mix(0.45, 0.94, smoothstep(0.0, 0.22, depth)) + foam * 0.35, 0.0, 0.96);

    } else if (uObjType == 7) {
        // ── Soft Feathered Churned-Earth Tornado Track (ZERO square edges!) ──
        float r = length(vLocalPos.xz);
        float n = fbm3(vWorldPos.xz * 1.25);
        float mask = 1.0 - smoothstep(0.32, 0.98, r + (n - 0.5) * 0.42);
        if (mask < 0.02) discard;

        // Swirled mud/turf scars
        float swirlGrain = vnoise(vWorldPos.xz * 4.5);
        vec3 mudCol = mix(vec3(0.09, 0.07, 0.05), vec3(0.18, 0.14, 0.09), swirlGrain);
        outCol = mudCol * (hemiLight + directCol * NdotL * shadow + lightningCol * 0.35);
        outAlpha = mask * uOpacity * 0.78;

    } else if (uObjType == 5) {
        // ── Vehicles, Props, Animals, Birds, Tumbling Debris ──
        bool isCarGlass = (vCol.b > vCol.r + 0.10 && vCol.r < 0.28 && vCol.b < 0.50);
        bool isEmissiveLight = (vCol.r > 0.95 && vCol.g > 0.85 && vCol.b < 0.55)
                            || (vCol.r > 0.95 && vCol.g < 0.22 && vCol.b < 0.22);
        bool isDarkRubber = (max(vCol.r, max(vCol.g, vCol.b)) < 0.20);
        bool isSilverRim  = (vCol.r > 0.68 && vCol.g > 0.70 && vCol.b > 0.74 && vCol.r < 0.82);

        // Preserve true colors on glass, headlights/taillights, black tires & alloy rims while
        // letting uTint color neutral white car bodywork cleanly!
        vec3 base = (isCarGlass || isEmissiveLight || isDarkRubber || isSilverRim)
                  ? vCol : (vCol * uTint);
        float specPow = 36.0;
        float specInt = 0.22;
        vec3 emissive = vec3(0.0);

        if (isCarGlass) {
            float fres = pow(1.0 - max(dot(N, V), 0.0), 3.0);
            base = mix(vec3(0.03, 0.06, 0.09), fogColor * 1.15, 0.32 + 0.58 * fres);
            specPow = 110.0;
            specInt = 0.95;
        } else if (isEmissiveLight) {
            float lampBoost = mix(1.65, 0.55, dayBright) + storm * 0.45;
            emissive = base * lampBoost;
        } else if (isSilverRim) {
            specPow = 64.0;
            specInt = 0.65;
        } else if (!isDarkRubber && vCol.r > 0.90 && vCol.g > 0.90 && vCol.b > 0.90) {
            // Glossy clearcoat automotive paint!
            specPow = 64.0;
            specInt = 0.52;
        }

        float spec = pow(NdotH, specPow) * specInt * shadow;
        float rim = pow(1.0 - max(dot(N, V), 0.0), 3.5) * 0.14;
        vec3 lit = base * (hemiLight + directCol * NdotL * shadow + lightningCol * (0.45 + 0.55 * NdotL))
                 + directCol * spec + skyAmb * rim + emissive;
        outCol = lit * torAO;
        outAlpha = uOpacity;

    } else if (uObjType == 8) {
        // ── Emissive Effects (Power-ups, Ground Steering Beacon Ring) ──
        float fres = pow(1.0 - max(dot(N, V), 0.0), 2.2);
        vec3 glow = (vCol * uTint) * (0.85 + 0.95 * fres + 0.35 * NdotL);
        outCol = glow;
        outAlpha = uOpacity;

    } else {
        // ── Volumetric-Style Multi-Layer Tornado (uObjType == 0 or 4) ──
        // Cylindrical spiral coordinates for churning condensation vapor & debris cloud
        float ang = atan(vLocalPos.z, vLocalPos.x);
        float h = max(vHeight, 0.0);
        float hNorm = clamp(h / 9.5, 0.0, 1.0);

        // Two counter-drifting helical cloud turbulence layers
        vec2 uv1 = vec2(ang * 1.85 + h * 0.95 - uTime * 2.2, h * 0.58 - uTime * 1.15);
        vec2 uv2 = vec2(ang * 3.5 - h * 1.35 - uTime * 3.6, h * 1.15 - uTime * 2.1);
        float n1 = fbm4(uv1);
        float n2 = fbm3(uv2);
        float cloud = clamp(n1 * 0.65 + n2 * 0.35, 0.0, 1.0);

        // Perturb surface normal with billowing cloud turbulence for rich 3D volume shading
        vec3 T = normalize(vec3(-N.z, 0.0, N.x) + vec3(0.0001));
        vec3 B = normalize(cross(N, T));
        float bumpX = (fbm3(uv1 + vec2(0.18, 0.0)) - n1) * 2.4;
        float bumpY = (fbm3(uv1 + vec2(0.0, 0.18)) - n1) * 1.8;
        vec3 cN = normalize(N + T * bumpX + B * bumpY);

        // Soft cloud silhouette edge fade (ZERO sharp cardboard cone cutout!)
        float NdotV = abs(dot(N, V));
        float softEdge = smoothstep(0.06, 0.62, NdotV + (cloud - 0.5) * 0.32);

        // Cloud volumetric lighting (wrapped diffuse + sunlit scattering + dark shadow troughs)
        float wrapDiff = clamp((dot(cN, L) + 0.45) / 1.45, 0.0, 1.0);
        float backlit  = pow(clamp(dot(V, -L), 0.0, 1.0), 2.5) * (1.0 - NdotV) * 0.45 * dayBright;

        // Realistic base dirt/debris darkening transitioning to dramatic condensation funnel
        vec3 baseDirt = vec3(0.14, 0.11, 0.085) * mix(vec3(1.0), uTint, 0.40);
        vec3 vaporMid = mix(vec3(0.16, 0.18, 0.22), vec3(0.62, 0.66, 0.72), cloud) * uTint;
        vec3 vaporTop = mix(vec3(0.08, 0.10, 0.14), vec3(0.34, 0.38, 0.44), cloud) * uTint;

        vec3 albedo = mix(baseDirt, vaporMid, smoothstep(0.05, 0.28, hNorm));
        albedo = mix(albedo, vaporTop, smoothstep(0.58, 1.0, hNorm));

        // Respect energetic skins (fire/ice/plasma/gold have high chroma in uTint)
        float maxC = max(uTint.r, max(uTint.g, uTint.b));
        float minC = min(uTint.r, min(uTint.g, uTint.b));
        float skinChroma = clamp((maxC - minC) * 1.8, 0.0, 1.0);

        vec3 cloudLit = albedo * (hemiLight * 1.15 + directCol * (0.28 + 0.85 * wrapDiff))
                      + directCol * backlit * uTint * 0.6
                      + albedo * skinChroma * (0.35 + 0.45 * cloud); // subtle inner glow for elemental skins

        // Internal storm lightning flickering inside violent funnels (EF2+)
        float boltPulse = smoothstep(0.55, 0.86, n2) * (uLightningFlash * 1.35 + efNorm * 0.18 * (0.5 + 0.5 * sin(uTime * 19.0 + h * 2.0)));
        cloudLit += mix(vec3(0.62, 0.78, 1.0), uTint * 1.4, skinChroma * 0.7) * boltPulse;

        outCol = cloudLit;

        // Vertical fade at the very top so funnel melts cleanly into the overhead supercell wall cloud
        float topMelt = 1.0 - smoothstep(0.84, 1.0, hNorm);
        float bottomGround = smoothstep(0.0, 0.06, hNorm) * 0.35 + 0.65;
        float densityAlpha = mix(0.48, 0.96, cloud) * softEdge * topMelt * bottomGround;
        outAlpha = clamp(densityAlpha * uOpacity, 0.0, 0.95);
        if (outAlpha < 0.015) discard;
    }

    // ── Atmospheric Distance + Height Fog (blends seamlessly into horizon) ──
    float camDist = length(uCamPos - vWorldPos);
    float fogStart = mix(42.0, 26.0, storm);
    float fogEnd   = mix(185.0, 138.0, storm);
    float distFog  = smoothstep(fogStart, fogEnd, camDist);
    // Low valley mist near terrain / water
    float heightMist = exp(-max(vWorldPos.y - uWaterLevel, 0.0) * 0.14) * smoothstep(28.0, 125.0, camDist) * (0.22 + 0.25 * storm);
    float fogFactor = clamp(max(distFog, heightMist), 0.0, 0.92);
    if (uObjType != 8) {
        outCol = mix(outCol, fogColor, fogFactor);
    }

    // ── Filmic ACES Tone Mapping + sRGB Gamma ──
    outCol = acesToneMap(outCol);
    outCol = pow(max(outCol, vec3(0.0)), vec3(1.0 / 2.2));
    FragColor = vec4(outCol, outAlpha);
}
