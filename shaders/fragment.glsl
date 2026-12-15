#version 330 core
in vec3 vCol;
in vec3 vNormal;
in vec3 vWorldPos;
in vec3 vLocalPos;
in float vHeight;
in vec2 vUV;
in vec4 vLightSpacePos;
in vec3 vTint;
out vec4 FragColor;

uniform vec3  uCamPos;
uniform float uOpacity;
uniform int   uObjType;       // 0/4=tornado, 1=house, 2=tree, 3=ground, 5=prop/veh/animal/debris, 6=water, 7=scorch, 8=emissive, 9=foliage-card
uniform int   uHasAlbedo;
uniform sampler2D uAlbedo;    // general / brick / oak cutout
uniform sampler2D uTexSiding; // clapboard siding + bump in A
uniform sampler2D uTexRoof;   // architectural roof shingles + bump in A
uniform sampler2D uTexMetal;  // corrugated metal + bump in A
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

const float PI = 3.14159265;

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

// Smooth per-pixel analytic normal perturbation (ZERO 2x2 dFdx/dFdy quad artifacts!)
vec3 bumpFromTexGrad(vec3 N, float hC, float hU, float hV, float strength) {
    vec3 ref = (abs(N.y) < 0.92) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vec3 T = normalize(cross(ref, N));
    vec3 B = cross(N, T);
    return normalize(N + T * (hC - hU) * strength + B * (hC - hV) * strength);
}

// Cook-Torrance GGX specular + Schlick Fresnel
vec3 pbrSpec(vec3 N, vec3 V, vec3 L, vec3 F0, float roughness) {
    vec3 H = normalize(L + V);
    float NdotL = max(dot(N, L), 0.0);
    float NdotV = max(dot(N, V), 0.001);
    float NdotH = max(dot(N, H), 0.0);
    float VdotH = max(dot(V, H), 0.0);
    float a = max(roughness * roughness, 0.015);
    float a2 = a * a;
    float denom = NdotH * NdotH * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * denom * denom + 1e-5);
    float k = (roughness + 1.0);
    k = (k * k) * 0.125;
    float Gv = NdotV / (NdotV * (1.0 - k) + k);
    float Gl = NdotL / (NdotL * (1.0 - k) + k);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - VdotH, 5.0);
    return (D * Gv * Gl * F) / (4.0 * NdotV * NdotL + 0.001) * NdotL;
}

// Rotated 8-tap Poisson disk PCF with interleaved gradient noise (eliminates blocky texels)
float calcShadow(vec4 lsPos, vec3 N, vec3 L) {
    if (uShadowsEnabled == 0) return 1.0;
    vec3 proj = lsPos.xyz / max(lsPos.w, 0.0001);
    proj = proj * 0.5 + 0.5;
    if (proj.z > 0.999 || proj.x <= 0.005 || proj.x >= 0.995 || proj.y <= 0.005 || proj.y >= 0.995)
        return 1.0;

    float ndl = max(dot(N, L), 0.0);
    float bias = max(0.0019 * (1.0 - ndl), 0.00065);
    vec2 texelSize = vec2(1.0) / vec2(textureSize(uShadowMap, 0));

    // Per-pixel interleaved gradient noise angle for smooth penumbra
    float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    float ang = ign * 6.2831853;
    float ca = cos(ang), sa = sin(ang);
    mat2 rot = mat2(ca, -sa, sa, ca);

    const vec2 POISSON[8] = vec2[8](
        vec2(-0.613,  0.617), vec2( 0.750,  0.106),
        vec2(-0.240, -0.780), vec2(-0.680, -0.150),
        vec2( 0.170,  0.840), vec2( 0.480, -0.580),
        vec2( 0.140, -0.180), vec2(-0.180,  0.220)
    );
    float spread = 1.65;
    float vis = 0.0;
    for (int i = 0; i < 8; ++i) {
        vec2 off = (rot * POISSON[i]) * texelSize * spread;
        float d = texture(uShadowMap, proj.xy + off).r;
        vis += (proj.z - bias <= d) ? 1.0 : 0.0;
    }
    vis *= 0.125;

    vec2 edge = min(proj.xy, 1.0 - proj.xy);
    float borderFade = smoothstep(0.01, 0.12, min(edge.x, edge.y));
    return mix(1.0, vis, borderFade);
}

// Countryside parcel biome (synced with sampleParcelBiome in src/terrain_noise.h)
// Returns smooth weights for: x=meadow, y=wheat, z=plowed loam, w=dry prairie
vec4 sampleParcelWeights(vec2 wp) {
    vec2 w = (wp + uRoadOffset) + vec2(sin((wp.y + uRoadOffset.y) * 0.045), cos((wp.x + uRoadOffset.x) * 0.045)) * 4.2;
    vec2 p = w / 26.0;
    vec2 cell = floor(p);
    vec2 f = fract(p);
    // Smooth blend only in outer 14% edge of each parcel so fields look crisp like real farmland
    vec2 b = smoothstep(0.86, 1.0, f);

    vec4 acc = vec4(0.0);
    for (int j = 0; j <= 1; ++j) {
        for (int i = 0; i <= 1; ++i) {
            vec2 c = cell + vec2(float(i), float(j));
            float hx = fract(abs(sin(c.x * 127.1 + c.y * 311.7) * 43758.5453));
            vec4 tag = (hx < 0.42) ? vec4(1,0,0,0)
                     : (hx < 0.70) ? vec4(0,1,0,0)
                     : (hx < 0.84) ? vec4(0,0,1,0)
                                   : vec4(0,0,0,1);
            float wx = (i == 0) ? (1.0 - b.x) : b.x;
            float wz = (j == 0) ? (1.0 - b.y) : b.y;
            acc += tag * (wx * wz);
        }
    }
    return acc;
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

    vec3 L = (sunElev >= -0.04) ? sunDir : moonDir;
    vec3 sunColor = mix(vec3(1.52, 0.70, 0.30), vec3(1.42, 1.28, 1.12), smoothstep(0.0, 0.42, sunElev));
    sunColor *= mix(1.0, 0.74, storm);
    vec3 moonColor = vec3(0.30, 0.40, 0.62) * mix(1.0, 0.68, storm);
    vec3 directCol = mix(moonColor, sunColor, dayBright);

    // Hemisphere ambient with crisp contrast
    vec3 skyAmbClear = mix(vec3(0.055, 0.08, 0.14), vec3(0.25, 0.36, 0.50), dayBright);
    skyAmbClear = mix(skyAmbClear, vec3(0.38, 0.21, 0.15), dusk * 0.55);
    vec3 skyAmbStorm = mix(vec3(0.045, 0.06, 0.095), vec3(0.14, 0.18, 0.23), dayBright);
    skyAmbStorm = mix(skyAmbStorm, vec3(0.11, 0.17, 0.16), efNorm * 0.48);
    vec3 skyAmb = mix(skyAmbClear, skyAmbStorm, storm * 0.85);
    vec3 groundAmb = mix(vec3(0.024, 0.027, 0.032), vec3(0.105, 0.096, 0.074), dayBright) * mix(1.0, 0.68, storm);

    // Horizon fog synced with sky_fragment.glsl
    vec3 clearHorizon = vec3(0.55, 0.68, 0.84);
    vec3 duskHorizon  = vec3(0.95, 0.40, 0.16);
    vec3 nightHorizon = vec3(0.025, 0.034, 0.048);
    vec3 stormHorizonDay   = mix(vec3(0.15, 0.18, 0.22), vec3(0.13, 0.19, 0.17), efNorm * 0.50);
    vec3 stormHorizonNight = vec3(0.025, 0.034, 0.048);
    vec3 fogColor = mix(nightHorizon, clearHorizon, dayBright);
    fogColor = mix(fogColor, duskHorizon, dusk * 0.85);
    vec3 sFog = mix(stormHorizonNight, stormHorizonDay, dayBright);
    sFog = mix(sFog, vec3(0.45, 0.26, 0.16), dusk * 0.45);
    fogColor = mix(fogColor, sFog, storm * 0.82);
    fogColor += vec3(0.32, 0.38, 0.50) * uLightningFlash * 0.45;

    float torDist = length(vWorldPos.xz - uTornadoPos);
    float torAO = mix(0.45, 1.0, smoothstep(0.6 * uTornadoScale, 3.8 * uTornadoScale, torDist));

    vec3 lightningCol = vec3(0.72, 0.82, 1.0) * uLightningFlash;

    vec3 outCol = vec3(0.0);
    float outAlpha = uOpacity;

    if (uObjType == 1) {
        // ── Buildings / Houses (PBR brick, clapboard siding, roof shingles, corrugated metal & glass) ──
        bool isGlass = (vCol.b > vCol.r + 0.10 && vCol.b > 0.35 && vCol.r < 0.42);
        bool isRoof  = (!isGlass && N.y > 0.26 && vHeight > 0.85);
        float lum = dot(vCol, vec3(0.3, 0.59, 0.11));
        bool isMetal = (!isGlass && lum > 0.56 && abs(vCol.r - vCol.b) < 0.07 && vCol.b >= vCol.r - 0.01 && vHeight > 0.75);
        bool isBrick = (!isGlass && !isRoof && !isMetal && (vCol.r > vCol.g * 1.18 || (vCol.r > 0.42 && vCol.b < 0.30)));

        // Keep distinctive architectural material colors (brick, slate, wood) while tinting stucco/clapboard facades
        float tintMask = smoothstep(0.56, 0.82, lum) * (1.0 - float(isGlass)) * (1.0 - float(isRoof)) * (1.0 - float(isMetal));
        vec3 base = vCol * mix(vec3(1.0), vTint, 0.28 + 0.72 * tintMask);

        float roughness = 0.78;
        float metallic = 0.0;
        vec3 emissive = vec3(0.0);
        vec3 surfN = N;

        if (isGlass) {
            roughness = 0.07;
            metallic = 0.05;
            vec3 R = reflect(-V, N);
            float fres = 0.05 + 0.95 * pow(1.0 - max(dot(N, V), 0.0), 4.0);
            vec3 skyRefl = mix(fogColor * 0.85, skyAmb * 2.2, clamp(R.y * 1.6, 0.0, 1.0));
            // Subtle curtain / mullion parallax grid inside glass pane
            float paneGrid = step(0.08, fract(vWorldPos.y * 2.8)) * step(0.06, fract((vWorldPos.x + vWorldPos.z) * 2.4));
            base = mix(vec3(0.03, 0.05, 0.08), skyRefl, clamp(0.28 + 0.65 * fres, 0.0, 0.95));
            float nightGlow = smoothstep(0.56, 0.06, dayBright) + storm * 0.36;
            float litSeed = hash21(floor(vWorldPos.xz * 0.35));
            if (litSeed > 0.22) {
                emissive = vec3(1.35, 0.82, 0.32) * paneGrid * clamp(nightGlow, 0.0, 1.0) * (0.55 + 0.45 * litSeed);
            }
        } else if (uHasAlbedo == 1) {
            // World-aligned triplanar UVs + smooth bilinear texture finite-difference bump normals!
            vec2 wallUV = (abs(N.x) > abs(N.z)) ? vWorldPos.zy : vWorldPos.xy;
            vec2 roofUV = vWorldPos.xz * 1.05 + vec2(0.0, vWorldPos.y * 1.15);
            vec4 tex = vec4(1.0);
            float hU = 0.0, hV = 0.0;
            float bumpStr = 0.0;
            float texBlend = 0.55;
            const float eps = 1.0 / 128.0;

            if (isMetal) {
                vec2 uv = wallUV * 0.95;
                tex = texture(uTexMetal, uv);
                hU = texture(uTexMetal, uv + vec2(eps, 0.0)).a;
                hV = texture(uTexMetal, uv + vec2(0.0, eps)).a;
                roughness = 0.34;
                metallic = 0.68;
                bumpStr = 0.85;
                texBlend = 0.65;
            } else if (isRoof) {
                vec2 uv = roofUV * 1.25;
                tex = texture(uTexRoof, uv);
                hU = texture(uTexRoof, uv + vec2(eps, 0.0)).a;
                hV = texture(uTexRoof, uv + vec2(0.0, eps)).a;
                roughness = 0.66 - storm * 0.22;
                bumpStr = 1.10;
                texBlend = 0.72;
            } else if (isBrick) {
                vec2 uv = wallUV * 0.85;
                tex = texture(uAlbedo, uv);
                hU = texture(uAlbedo, uv + vec2(eps, 0.0)).a;
                hV = texture(uAlbedo, uv + vec2(0.0, eps)).a;
                roughness = 0.84 - storm * 0.14;
                bumpStr = 1.05;
                texBlend = 0.78;
            } else {
                vec2 uv = wallUV * 1.15;
                tex = texture(uTexSiding, uv);
                hU = texture(uTexSiding, uv + vec2(eps, 0.0)).a;
                hV = texture(uTexSiding, uv + vec2(0.0, eps)).a;
                roughness = 0.72 - storm * 0.14;
                bumpStr = 0.75;
                texBlend = 0.52;
            }

            base *= mix(vec3(1.0), tex.rgb * 1.05, texBlend);
            surfN = bumpFromTexGrad(N, tex.a, hU, hV, bumpStr);
        }

        // Foundation grime AO + subtle plaster/masonry aging
        float grain = fbm3(vWorldPos.xz * 2.2 + vec2(vWorldPos.y * 3.5, 0.0));
        float baseAO = smoothstep(0.0, 0.38, vHeight) * 0.28 + 0.72;
        base *= (0.88 + 0.20 * grain) * baseAO;

        float shadow = calcShadow(vLightSpacePos, surfN, L);
        float NdotL = max(dot(surfN, L), 0.0);
        vec3 hemiLight = mix(groundAmb, skyAmb, surfN.y * 0.5 + 0.5);
        vec3 F0 = mix(vec3(0.04), base, metallic);
        vec3 spec = pbrSpec(surfN, V, L, F0, roughness) * shadow;
        vec3 diffuse = base * (1.0 - metallic * 0.82);

        vec3 lit = diffuse * (hemiLight + directCol * NdotL * shadow + lightningCol * (0.45 + 0.55 * NdotL))
                 + directCol * spec + emissive;
        if (isMetal || isGlass) {
            float fres = pow(1.0 - max(dot(surfN, V), 0.0), 4.0);
            lit += skyAmb * fres * (isGlass ? 0.55 : 0.35);
        }
        outCol = lit * torAO;
        outAlpha = clamp(uOpacity, 0.92, 1.0);

    } else if (uObjType == 9) {
        // ── Alpha-cutout Tree Foliage Cards (Oak/Birch/Maple/Pine leaf clusters!) ──
        vec4 tex = texture(uAlbedo, vUV);
        if (tex.a < 0.38) discard;
        vec3 cardN = gl_FrontFacing ? N : -N;
        // Blend card normal outward/upward for soft organic canopy volume shading
        vec3 surfN = normalize(mix(cardN, normalize(vec3(vLocalPos.x, max(vLocalPos.y, 0.35), vLocalPos.z)), 0.52));

        vec3 base = tex.rgb * vCol * vTint;
        base *= mix(vec3(1.0), uBiomeTint, 0.32);

        float canopyAO = clamp(0.54 + 0.52 * smoothstep(0.25, 1.85, vHeight), 0.48, 1.08);
        float shadow = calcShadow(vLightSpacePos, surfN, L);
        float NdotL = max(dot(surfN, L), 0.0);
        vec3 hemiLight = mix(groundAmb, skyAmb, surfN.y * 0.5 + 0.5);

        // Strong sun subsurface leaf translucency when backlit
        float sss = pow(clamp(dot(V, -L), 0.0, 1.0), 2.8) * 0.42 * dayBright * (0.35 + 0.65 * shadow);
        vec3 lit = base * canopyAO * (hemiLight + directCol * (0.14 + 0.86 * NdotL) * shadow + lightningCol * 0.55)
                 + base * directCol * sss;
        outCol = lit * torAO;
        outAlpha = 1.0;

    } else if (uObjType == 2) {
        // ── Trees (furrowed bark trunks + branches + legacy canopy fallback) ──
        vec3 base = vCol * vTint;
        bool isTrunk = (vCol.r > vCol.g * 1.08) || (vHeight < 0.52 && vCol.r > 0.65 && vCol.b > 0.65) || (vCol.r > 0.72 && vCol.g > 0.70 && vCol.b > 0.64);
        vec3 surfN = N;
        if (!isTrunk) {
            float leafNoise = fbm3(vWorldPos.xz * 2.4 + vec2(vWorldPos.y * 2.2, 0.0));
            base *= mix(vec3(0.76, 0.84, 0.75), vec3(1.18, 1.22, 1.04), leafNoise);
            base *= mix(vec3(1.0), uBiomeTint, 0.35);
        } else {
            float barkH  = fbm3(vec2(atan(vLocalPos.z, vLocalPos.x) * 5.0, vLocalPos.y * 7.0));
            float barkHU = fbm3(vec2(atan(vLocalPos.z, vLocalPos.x) * 5.0 + 0.18, vLocalPos.y * 7.0));
            float barkHV = fbm3(vec2(atan(vLocalPos.z, vLocalPos.x) * 5.0, vLocalPos.y * 7.0 + 0.18));
            // Birch bark horizontal lenticels vs dark oak/pine furrows
            bool isBirch = (vCol.r > 0.72 && vCol.g > 0.70 && vCol.b > 0.64);
            if (isBirch) {
                float strip = smoothstep(0.66, 0.82, vnoise(vec2(atan(vLocalPos.z, vLocalPos.x) * 2.0, vLocalPos.y * 18.0)));
                base = mix(vec3(0.84, 0.82, 0.78), vec3(0.14, 0.13, 0.12), strip * 0.78);
            } else {
                base *= (0.72 + 0.44 * barkH);
            }
            surfN = bumpFromTexGrad(N, barkH, barkHU, barkHV, 0.65);
        }
        float canopyAO = clamp(0.60 + 0.44 * smoothstep(0.15, 1.45, vHeight), 0.52, 1.05);
        float shadow = calcShadow(vLightSpacePos, surfN, L);
        float NdotL = max(dot(surfN, L), 0.0);
        vec3 hemiLight = mix(groundAmb, skyAmb, surfN.y * 0.5 + 0.5);
        float sss = isTrunk ? 0.0 : pow(clamp(dot(V, -L), 0.0, 1.0), 3.0) * 0.30 * dayBright * shadow;
        vec3 lit = base * canopyAO * (hemiLight + directCol * NdotL * shadow + lightningCol * 0.5)
                 + base * directCol * sss;
        outCol = lit * torAO;
        outAlpha = clamp(uOpacity, 0.90, 1.0);

    } else if (uObjType == 3) {
        // ── Terrain Ground (multi-biome countryside parcels, normal-mapped soil/crop furrows,
        //    stratified cliff rock, pebble shorelines, cracked wet-puddle asphalt roads) ──
        vec2 wp = vWorldPos.xz;
        float nMacro = fbm4(wp * 0.025);
        float nMid   = fbm3(wp * 0.16);
        float nMicro = vnoise(wp * 1.85);
        float nFine  = vnoise(wp * 6.5);
        float nUltra = vnoise(wp * 16.0);

        vec4 bw = sampleParcelWeights(wp);

        // Biome 0: Natural multi-tone meadow & wildflower pasture
        vec3 lushA = vec3(0.082, 0.165, 0.048) * uBiomeTint;
        vec3 lushB = vec3(0.155, 0.215, 0.068) * uBiomeTint;
        vec3 meadow = mix(lushA, lushB, smoothstep(0.25, 0.78, nMacro * 0.65 + nMid * 0.35));
        // Subtle wildflower & clover flecks at close range
        float flower = smoothstep(0.89, 0.96, vnoise(wp * 5.2));
        meadow = mix(meadow, vec3(0.68, 0.64, 0.42) * uBiomeTint, flower * 0.22);
        float meadowH = nMicro * 0.55 + nFine * 0.35 + nUltra * 0.10;

        // Biome 1: Golden harvest wheat field with wind-shimmered directional crop rows
        float wheatWave = sin(wp.x * 0.45 + wp.y * 0.25 - uTime * (2.4 + storm * 2.0)) * 0.06;
        float cropRow = 0.5 + 0.5 * sin((wp.x * 1.15 + wp.y * 0.32) * 3.1 + nMid * 0.8);
        vec3 wheatCol = mix(vec3(0.26, 0.20, 0.075), vec3(0.46, 0.35, 0.115), cropRow * 0.55 + nMid * 0.45 + wheatWave)
                      * mix(vec3(1.0), uBiomeTint, 0.45);
        float wheatH = cropRow * 0.62 + nFine * 0.38;

        // Biome 2: Dark freshly plowed agricultural loam soil with deep tractor furrows
        float furrow = 0.5 + 0.5 * sin((wp.x * 0.38 - wp.y * 1.12) * 3.6 + nMid * 0.5);
        vec3 loamCol = mix(vec3(0.085, 0.062, 0.042), vec3(0.165, 0.122, 0.080), furrow * 0.65 + nMicro * 0.35);
        float loamH = furrow * 0.78 + nFine * 0.22;

        // Biome 3: Dry tawny steppe / autumn scrub pasture
        vec3 steppeCol = mix(vec3(0.19, 0.175, 0.085), vec3(0.30, 0.24, 0.115), smoothstep(0.2, 0.8, nMid)) * uBiomeTint;
        float steppeH = nMicro * 0.50 + nFine * 0.50;

        vec3 surf = meadow * bw.x + wheatCol * bw.y + loamCol * bw.z + steppeCol * bw.w;
        float surfBump = meadowH * bw.x + wheatH * bw.y + loamH * bw.z + steppeH * bw.w;
        float bumpStrength = mix(0.28, 0.48, bw.z + bw.y * 0.5);

        // Micro-grain breaks up smooth interpolation at all distances
        surf *= (0.82 + 0.30 * nMid) * (0.88 + 0.22 * nMicro) * (0.93 + 0.14 * nFine);

        float h = vWorldPos.y;
        float slope = 1.0 - clamp(N.y, 0.0, 1.0);
        float roughness = mix(0.88, 0.72, bw.z);
        float puddleMask = 0.0;

        // Pebble / wet muddy shoreline near water
        float shore = 1.0 - smoothstep(uWaterLevel - 0.15, uWaterLevel + 0.62, h);
        vec3 pebbleShore = mix(vec3(0.22, 0.19, 0.14), vec3(0.32, 0.28, 0.21), nFine);
        surf = mix(surf, pebbleShore, shore);
        surfBump = mix(surfBump, nFine * 0.7 + nUltra * 0.3, shore);
        float wetEdge = 1.0 - smoothstep(uWaterLevel - 0.05, uWaterLevel + 0.24, h);
        surf *= mix(1.0, 0.58, wetEdge);
        roughness = mix(roughness, 0.18, wetEdge);

        // Stratified highland cliff rock & scree on steeper slopes
        float rockBand = smoothstep(2.3, 4.3, h);
        float slopeRock = smoothstep(0.12, 0.30, slope + (nMid - 0.5) * 0.12);
        float rockMask = clamp(max(rockBand * 0.78, slopeRock), 0.0, 1.0);
        float strata = 0.5 + 0.5 * sin(h * 7.5 + nMid * 4.0);
        vec3 rockDetail = mix(vec3(0.14, 0.135, 0.125), vec3(0.27, 0.255, 0.24), strata * 0.55 + nMicro * 0.45)
                        * (0.82 + 0.32 * nFine);
        surf = mix(surf, rockDetail, rockMask);
        surfBump = mix(surfBump, strata * 0.55 + nFine * 0.45, rockMask);
        bumpStrength = mix(bumpStrength, 0.55, rockMask);
        roughness = mix(roughness, 0.78, rockMask);

        float snowBand = smoothstep(4.6, 6.2, h - slope * 1.5);
        surf = mix(surf, vec3(0.78, 0.81, 0.86), snowBand);

        // ── Weathered Cracked Asphalt County Road Network + Rain Puddles ──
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
            float shoulderMask = (1.0 - smoothstep(2.22, 3.40, roadDist + (nMicro - 0.5) * 0.28)) * dryMask;
            float asphaltMask  = (1.0 - smoothstep(1.94, 2.24, roadDist + (nFine - 0.5) * 0.09)) * dryMask;

            // Compacted gravel roadside shoulder (smooth natural tones, no harsh salt-and-pepper)
            vec3 gravel = mix(vec3(0.18, 0.165, 0.135), vec3(0.25, 0.23, 0.19), nMicro * 0.6 + nFine * 0.4);
            surf = mix(surf, gravel, shoulderMask * 0.86);

            if (asphaltMask > 0.01) {
                float tireWear = smoothstep(0.22, 0.85, abs(roadDist - 0.92));
                // Subtle weathered tar cracks
                float crack = smoothstep(0.025, 0.0, abs(fbm3(wp * 0.65) - 0.5));
                vec3 asphalt = mix(vec3(0.038, 0.040, 0.045), vec3(0.072, 0.074, 0.080), tireWear)
                             * (0.90 + 0.18 * nFine) * (1.0 - crack * 0.30);

                bool inCrossroad = (rDistX < 2.4 && rDistZ < 2.4);
                float paintWear = 0.80 + 0.20 * nFine;
                float edgeLine = smoothstep(0.095, 0.032, abs(roadDist - 1.72)) * (inCrossroad ? 0.0 : 1.0);
                float dash = step(0.45, fract(along * 0.22));
                float centerLine = smoothstep(0.078, 0.026, roadDist) * dash * (inCrossroad ? 0.0 : 1.0);
                asphalt = mix(asphalt, vec3(0.60, 0.60, 0.57), edgeLine * 0.72 * paintWear);
                asphalt = mix(asphalt, vec3(0.76, 0.56, 0.14), centerLine * 0.86 * paintWear);

                // Patchy localized rain puddles on dark wet asphalt (not washing out the whole road!)
                float puddleNoise = fbm3(wp * 0.24 + vec2(3.1, 7.4));
                puddleMask = asphaltMask * smoothstep(0.56, 0.72, puddleNoise + storm * 0.12) * smoothstep(0.25, 0.65, storm);
                asphalt *= mix(1.0, 0.72, asphaltMask * storm * 0.35 + puddleMask * 0.35);

                surf = mix(surf, asphalt, asphaltMask);
                roughness = mix(roughness, mix(0.62 - storm * 0.24, 0.05, puddleMask), asphaltMask);
            }
        }

        // Fast smooth analytic terrain micro-normal (1 noise tap/axis + exact analytic furrow grad)
        float camDist = length(uCamPos - vWorldPos);
        float bumpFade = 1.0 - smoothstep(18.0, 56.0, camDist);
        float te = 0.24;
        float thx = vnoise((wp + vec2(te, 0.0)) * 1.85);
        float thz = vnoise((wp + vec2(0.0, te)) * 1.85);
        float fGradX = (cos((wp.x * 0.38 - wp.y * 1.12) * 3.6) * 0.38 * bw.z
                      + cos((wp.x * 1.15 + wp.y * 0.32) * 3.1) * 0.55 * bw.y) * 0.30;
        float fGradZ = (-cos((wp.x * 0.38 - wp.y * 1.12) * 3.6) * 1.12 * bw.z
                      + cos((wp.x * 1.15 + wp.y * 0.32) * 3.1) * 0.18 * bw.y) * 0.30;
        float bAmp = bumpStrength * bumpFade * (1.0 - puddleMask);
        vec3 surfN = normalize(N + vec3((nMicro - thx) * 1.35 + fGradX, 0.0, (nMicro - thz) * 1.35 + fGradZ) * bAmp);

        float shadow = calcShadow(vLightSpacePos, surfN, L);
        float NdotL = max(dot(surfN, L), 0.0);
        vec3 hemiLight = mix(groundAmb, skyAmb, surfN.y * 0.5 + 0.5);
        vec3 F0 = vec3(0.04);
        vec3 spec = pbrSpec(surfN, V, L, F0, roughness) * shadow;

        vec3 lit = surf * (hemiLight + directCol * NdotL * shadow + lightningCol * (0.35 + 0.65 * NdotL))
                 + directCol * spec;

        // Mirror sky & lightning reflection in rain puddles on wet asphalt
        if (puddleMask > 0.02) {
            float fres = 0.05 + 0.95 * pow(1.0 - max(dot(N, V), 0.0), 4.0);
            vec3 skyRefl = mix(fogColor * 1.05, skyAmb * 2.2, 0.45) + lightningCol * 0.85;
            lit = mix(lit, skyRefl, puddleMask * fres * 0.82);
        }

        outCol = lit * torAO;
        outAlpha = 1.0;

    } else if (uObjType == 6) {
        // ── Realistic Storm Water (animated multi-scale ripples, depth absorption, Fresnel sky, whitecaps) ──
        vec2 wp = vWorldPos.xz;
        float t1 = uTime * (1.35 + storm * 0.65);
        float t2 = uTime * (0.92 + storm * 0.45);
        float e = 0.14;
        float h0 = fbm3(wp * 0.62 + vec2(t1 * 0.35, t2 * 0.25)) + 0.45 * vnoise(wp * 2.3 - vec2(t1 * 0.75, -t2 * 0.55));
        float hx = fbm3((wp + vec2(e, 0.0)) * 0.62 + vec2(t1 * 0.35, t2 * 0.25)) + 0.45 * vnoise((wp + vec2(e, 0.0)) * 2.3 - vec2(t1 * 0.75, -t2 * 0.55));
        float hz = fbm3((wp + vec2(0.0, e)) * 0.62 + vec2(t1 * 0.35, t2 * 0.25)) + 0.45 * vnoise((wp + vec2(0.0, e)) * 2.3 - vec2(t1 * 0.75, -t2 * 0.55));
        float chop = 1.25 + storm * 0.75;
        vec3 waveN = normalize(vec3((h0 - hx) * chop, 1.0, (h0 - hz) * chop));

        if (torDist < 14.0 * uTornadoScale) {
            float rip = sin(torDist * 4.2 - uTime * 10.0) * exp(-torDist * 0.20);
            vec2 dir = (torDist > 0.01) ? (vWorldPos.xz - uTornadoPos) / torDist : vec2(1.0, 0.0);
            waveN = normalize(waveN + vec3(dir.x, 0.0, dir.y) * rip * 0.42);
        }

        float depth = clamp(vCol.r, 0.0, 1.0);
        vec3 shallowCol = mix(vec3(0.055, 0.18, 0.19), vec3(0.10, 0.26, 0.26), dayBright);
        vec3 deepCol    = mix(vec3(0.012, 0.036, 0.068), vec3(0.025, 0.082, 0.135), dayBright);
        vec3 waterBase  = mix(shallowCol, deepCol, smoothstep(0.04, 0.62, depth));

        float fres = 0.03 + 0.97 * pow(1.0 - max(dot(waveN, V), 0.0), 4.5);
        vec3 R = reflect(-V, waveN);
        vec3 skyRefl = mix(fogColor, skyAmb * 1.75, clamp(R.y * 1.5, 0.0, 1.0));
        vec3 hemiLight = mix(groundAmb, skyAmb, waveN.y * 0.5 + 0.5);
        vec3 col = mix(waterBase * (hemiLight * 1.15 + directCol * max(dot(waveN, L), 0.0) * 0.50), skyRefl, clamp(fres * 0.90, 0.0, 0.92));

        vec3 spec = pbrSpec(waveN, V, L, vec3(0.04), 0.06) * (1.0 - storm * 0.35);
        col += directCol * spec * 1.5 + lightningCol * (0.30 + 0.65 * fres);

        // Animated shoreline foam + storm wind whitecaps on wave crests
        float foamWave = sin(depth * 22.0 - uTime * 3.2 + h0 * 5.0) * 0.5 + 0.5;
        float shoreFoam = (1.0 - smoothstep(0.01, 0.16, depth)) * smoothstep(0.30, 0.70, foamWave + 0.35);
        float whitecap = smoothstep(0.95, 1.24, h0) * storm * smoothstep(0.08, 0.35, depth);
        float foam = clamp(shoreFoam + whitecap * 0.65, 0.0, 1.0);
        vec3 foamCol = mix(vec3(0.28, 0.32, 0.36), vec3(0.86, 0.90, 0.92), dayBright) + lightningCol * 0.45;
        col = mix(col, foamCol, foam * 0.80);

        outCol = col;
        outAlpha = clamp(mix(0.45, 0.95, smoothstep(0.0, 0.20, depth)) + foam * 0.35, 0.0, 0.97);

    } else if (uObjType == 7) {
        // ── Soft Feathered Churned-Earth Tornado Track ──
        float r = length(vLocalPos.xz);
        float n = fbm3(vWorldPos.xz * 1.25);
        float mask = 1.0 - smoothstep(0.32, 0.98, r + (n - 0.5) * 0.42);
        if (mask < 0.02) discard;

        float swirlGrain = vnoise(vWorldPos.xz * 4.8);
        float sgX = vnoise((vWorldPos.xz + vec2(0.15, 0.0)) * 4.8);
        float sgZ = vnoise((vWorldPos.xz + vec2(0.0, 0.15)) * 4.8);
        vec3 surfN = normalize(N + vec3(swirlGrain - sgX, 0.0, swirlGrain - sgZ) * 0.85);
        float shadow = calcShadow(vLightSpacePos, surfN, L);
        float NdotL = max(dot(surfN, L), 0.0);
        vec3 hemiLight = mix(groundAmb, skyAmb, surfN.y * 0.5 + 0.5);
        vec3 mudCol = mix(vec3(0.075, 0.055, 0.038), vec3(0.165, 0.125, 0.080), swirlGrain);
        outCol = mudCol * (hemiLight + directCol * NdotL * shadow + lightningCol * 0.35);
        outAlpha = mask * uOpacity * 0.80;

    } else if (uObjType == 5) {
        // ── Vehicles, Props, Animals, Birds, Tumbling Debris (PBR automotive clearcoat, glass, alloy) ──
        bool isCarGlass = (vCol.b > vCol.r + 0.10 && vCol.r < 0.28 && vCol.b < 0.50);
        bool isEmissiveLight = (vCol.r > 0.95 && vCol.g > 0.85 && vCol.b < 0.55)
                            || (vCol.r > 0.95 && vCol.g < 0.22 && vCol.b < 0.22);
        bool isDarkRubber = (max(vCol.r, max(vCol.g, vCol.b)) < 0.20);
        bool isSilverRim  = (vCol.r > 0.68 && vCol.g > 0.70 && vCol.b > 0.74 && vCol.r < 0.84);
        bool isCarPaint   = (!isCarGlass && !isEmissiveLight && !isDarkRubber && !isSilverRim
                             && vCol.r > 0.90 && vCol.g > 0.90 && vCol.b > 0.90);

        vec3 base = (isCarGlass || isEmissiveLight || isDarkRubber || isSilverRim)
                  ? vCol : (vCol * vTint);
        float roughness = 0.74;
        float metallic = 0.0;
        vec3 emissive = vec3(0.0);

        if (isCarGlass) {
            roughness = 0.06;
            vec3 R = reflect(-V, N);
            float fres = 0.06 + 0.94 * pow(1.0 - max(dot(N, V), 0.0), 3.8);
            vec3 skyRefl = mix(fogColor * 1.1, skyAmb * 2.3, clamp(R.y * 1.6, 0.0, 1.0));
            base = mix(vec3(0.025, 0.045, 0.075), skyRefl, clamp(0.28 + 0.68 * fres, 0.0, 0.95));
        } else if (isEmissiveLight) {
            float lampBoost = mix(1.85, 0.65, dayBright) + storm * 0.55;
            emissive = base * lampBoost;
            roughness = 0.15;
        } else if (isSilverRim) {
            roughness = 0.24;
            metallic = 0.85;
        } else if (isDarkRubber) {
            roughness = 0.88;
        } else if (isCarPaint) {
            roughness = 0.22;
            metallic = 0.25;
        }

        float shadow = calcShadow(vLightSpacePos, N, L);
        float NdotL = max(dot(N, L), 0.0);
        vec3 hemiLight = mix(groundAmb, skyAmb, N.y * 0.5 + 0.5);
        vec3 F0 = mix(vec3(0.04), base, metallic);
        vec3 spec = pbrSpec(N, V, L, F0, roughness) * shadow;
        float fres = pow(1.0 - max(dot(N, V), 0.0), 4.0);
        vec3 envRefl = mix(fogColor, skyAmb * 1.6, 0.45) * fres * (isCarPaint ? 0.24 : (isSilverRim ? 0.48 : 0.08));

        vec3 lit = base * (1.0 - metallic * 0.78) * (hemiLight + directCol * NdotL * shadow + lightningCol * (0.45 + 0.55 * NdotL))
                 + directCol * spec + envRefl + emissive;
        outCol = lit * torAO;
        outAlpha = uOpacity;

    } else if (uObjType == 8) {
        // ── Emissive Effects (Power-ups, Ground Steering Beacon Ring, 3D Lightning Bolts) ──
        float fres = pow(1.0 - max(dot(N, V), 0.0), 2.2);
        vec3 glow = (vCol * vTint) * (0.85 + 0.95 * fres + 0.35 * max(dot(N, L), 0.0));
        outCol = glow;
        outAlpha = uOpacity;

    } else {
        // ── Photorealistic Multi-Layer Volumetric Tornado (uObjType == 0 funnel/core, 4 = dust skirt) ──
        float ang = atan(vLocalPos.z, vLocalPos.x);
        float h = max(vHeight, 0.0);
        bool isSkirt = (uObjType == 4);
        float hNorm = isSkirt ? clamp(h / 2.9, 0.0, 1.0) : clamp(h / 14.5, 0.0, 1.0);

        // Two counter-drifting helical cloud turbulence layers with fine billowing folds
        vec2 uv1 = vec2(ang * 2.15 + h * 0.88 - uTime * 2.5, h * 0.52 - uTime * 1.25);
        vec2 uv2 = vec2(ang * 4.20 - h * 1.30 - uTime * 4.1, h * 1.05 - uTime * 2.45);
        float n1 = fbm4(uv1);
        float n2 = fbm3(uv2);
        float cloud = clamp(n1 * 0.62 + n2 * 0.38, 0.0, 1.0);
        // Sculpted volumetric cloud folds (high-contrast crests & dark crevices)
        float fold = smoothstep(0.18, 0.86, cloud);

        vec3 T = normalize(vec3(-N.z, 0.0, N.x) + vec3(0.0001));
        vec3 B = normalize(cross(N, T));
        float bumpX = (fbm3(uv1 + vec2(0.16, 0.0)) - n1) * 3.1;
        float bumpY = (fbm3(uv1 + vec2(0.0, 0.16)) - n1) * 2.3;
        vec3 cN = normalize(N + T * bumpX + B * bumpY);

        float ndv = abs(dot(N, V));
        float softEdge = smoothstep(0.04, 0.52, ndv);
        float rimGlow = pow(1.0 - ndv, 2.4);

        // Dramatic severe-weather funnel colors: brooding dark slate-charcoal core -> sunlit silver cloud folds -> earthy soil base
        vec3 vaporDark  = mix(vec3(0.022, 0.028, 0.038), vec3(0.075, 0.088, 0.108), dayBright);
        vec3 vaporLight = mix(vec3(0.10, 0.125, 0.165),  vec3(0.56, 0.59, 0.62), dayBright);
        vaporLight = mix(vaporLight, vec3(0.76, 0.44, 0.26), dusk * 0.50);
        // Wall-cloud darkening near the upper collar where funnel merges into overhead mesocyclone
        float wallDark = smoothstep(0.60, 0.98, hNorm);
        vaporLight = mix(vaporLight, vaporDark * 1.55, wallDark * 0.68);
        vec3 dirtCol = mix(vec3(0.11, 0.085, 0.058), vec3(0.29, 0.22, 0.145), dayBright);

        float dustMix = isSkirt
            ? clamp(0.65 + 0.35 * n2 - hNorm * 0.30, 0.0, 1.0)
            : (1.0 - smoothstep(0.0, 0.28, hNorm)) * (0.58 + 0.42 * n2);
        vec3 baseCloud = mix(vaporDark, vaporLight, fold);
        baseCloud = mix(baseCloud, dirtCol, dustMix);

        float skinLum = max(vTint.r, max(vTint.g, vTint.b));
        float skinSat = skinLum - min(vTint.r, min(vTint.g, vTint.b));
        vec3 tinted = mix(baseCloud * vTint, baseCloud * mix(vec3(1.0), vTint * 1.4, 0.85), clamp(skinSat * 1.4, 0.0, 1.0));

        // Strong directional self-shadowing across the turbulent funnel column!
        float cNdotL = clamp(dot(cN, L) * 0.58 + 0.42, 0.0, 1.0);
        float selfShadow = mix(0.32, 1.08, cNdotL * cNdotL);
        float forwardScatter = pow(clamp(dot(-V, L), 0.0, 1.0), 3.0) * (1.0 - fold * 0.60) * dayBright;
        vec3 hemiLight = mix(groundAmb, skyAmb, cN.y * 0.5 + 0.5);
        vec3 lit = tinted * (hemiLight * 1.05 + directCol * selfShadow + lightningCol * (0.95 + 1.4 * n2));
        lit += directCol * forwardScatter * 0.30 + skyAmb * rimGlow * 0.34;

        if (skinSat > 0.30) {
            lit += vTint * (0.16 + 0.24 * smoothstep(0.42, 0.85, n2));
        }

        outCol = lit;
        if (isSkirt) {
            // Smooth bell-curve vertical feathering from ground up to 2.9m — ZERO hard top seam!
            float skirtFade = smoothstep(0.0, 0.22, hNorm) * (1.0 - smoothstep(0.36, 0.96, hNorm));
            outAlpha = clamp(uOpacity * softEdge * skirtFade * (0.48 + 0.62 * cloud), 0.0, 0.84);
        } else {
            // Dense solid-looking condensation column fading smoothly only where it enters the cloud deck
            float topFade = 1.0 - smoothstep(0.86, 1.00, hNorm);
            outAlpha = clamp(uOpacity * mix(0.42, 1.0, softEdge) * (0.68 + 0.40 * cloud) * topFade, 0.0, 0.97);
        }
    }

    // Crisp aerial perspective (starts past 10m so foreground villages stay sharp & high-contrast!)
    float dist = max(length(uCamPos - vWorldPos) - 10.0, 0.0);
    float fogDensity = mix(0.0028, 0.0074, storm) * (1.0 + efNorm * 0.35);
    float heightFactor = exp(-max(vWorldPos.y - uWaterLevel, 0.0) * 0.075);
    float fogFactor = clamp(1.0 - exp(-dist * fogDensity * mix(0.85, 1.15, heightFactor)), 0.0, 0.92);
    outCol = mix(outCol, fogColor, fogFactor);

    outCol = acesToneMap(outCol * 1.08);
    outCol = pow(max(outCol, vec3(0.0)), vec3(1.0 / 2.2));
    FragColor = vec4(outCol, outAlpha);
}
