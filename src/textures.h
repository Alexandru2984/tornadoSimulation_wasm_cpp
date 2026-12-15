#pragma once
// =====================================================================
// Procedural PBR surface micro-textures & alpha-cutout foliage textures
//   - Architectural textures store RGB albedo + A bump height (GL_REPEAT)
//   - Foliage / grass textures store RGB albedo (mip-bleed filled) + A cutout
// =====================================================================

#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

static inline float texHash(int x, int y, uint32_t seed) {
    uint32_t n = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 1442695041u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return (float)((n ^ (n >> 16)) & 0xFFFFu) / 65535.0f;
}

static inline float texNoise(float x, float y, int period, uint32_t seed) {
    int ix = (int)floorf(x);
    int iy = (int)floorf(y);
    float fx = x - ix;
    float fy = y - iy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    int x0 = ((ix % period) + period) % period;
    int x1 = (x0 + 1) % period;
    int y0 = ((iy % period) + period) % period;
    int y1 = (y0 + 1) % period;
    float a = texHash(x0, y0, seed);
    float b = texHash(x1, y0, seed);
    float c = texHash(x0, y1, seed);
    float d = texHash(x1, y1, seed);
    return a + fx * (b - a) + fy * (c - a) + fx * fy * (a - b - c + d);
}

static inline float texFbm(float x, float y, int period, uint32_t seed) {
    float v = 0.0f, a = 0.5f;
    for (int i = 0; i < 3; ++i) {
        v += a * texNoise(x, y, period, seed + (uint32_t)i * 31u);
        x *= 2.0f; y *= 2.0f; period *= 2; a *= 0.5f;
    }
    return v;
}

static inline GLuint uploadTextureRGBA(const std::vector<unsigned char>& px, int S, bool clampToEdge) {
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLint wrap = clampToEdge ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

// 1. Running-bond brick masonry (neutral white-centered variation so vertex tint controls brick hue,
//    recessed mortar joints in RGB + A bump height).
static GLuint createBrickTexture() {
    const int S = 256;
    std::vector<unsigned char> px((size_t)S * S * 4);
    const int rows = 12;
    const int cols = 6;
    for (int y = 0; y < S; ++y) {
        float fy = (float)y / (float)S * (float)rows;
        int row = (int)floorf(fy);
        float ly = fy - (float)row;
        for (int x = 0; x < S; ++x) {
            float fx = (float)x / (float)S * (float)cols + ((row & 1) ? 0.5f : 0.0f);
            int col = (int)floorf(fx) % cols;
            float lx = fx - floorf(fx);

            float mortarH = 0.095f;
            float mortarV = 0.050f;
            float inY = std::min(ly / mortarH, (1.0f - ly) / mortarH);
            float inX = std::min(lx / mortarV, (1.0f - lx) / mortarV);
            float edge = std::clamp(std::min(inX, inY), 0.0f, 1.0f);
            float brickMask = edge * edge * (3.0f - 2.0f * edge);

            float brickRnd = texHash(col, row, 101u);
            float grit = texFbm((float)x * 0.0625f, (float)y * 0.0625f, 16, 203u);
            float fine = texNoise((float)x * 0.25f, (float)y * 0.25f, 64, 307u);

            // Brick face varies per brick; mortar is pale desaturated gray-beige
            float faceR = std::clamp((0.84f + 0.22f * brickRnd) * (0.86f + 0.24f * grit), 0.58f, 1.0f);
            float faceG = std::clamp((0.80f + 0.20f * brickRnd) * (0.85f + 0.24f * grit), 0.54f, 1.0f);
            float faceB = std::clamp((0.77f + 0.18f * brickRnd) * (0.84f + 0.22f * grit), 0.50f, 1.0f);

            float mort = 0.72f + 0.14f * fine;
            float r = mort + (faceR - mort) * brickMask;
            float g = mort + (faceG - mort) * brickMask;
            float b = mort + (faceB - mort) * brickMask;
            float h = std::clamp(0.14f + brickMask * (0.72f + 0.14f * fine), 0.0f, 1.0f);

            size_t i = ((size_t)y * S + x) * 4;
            px[i + 0] = (unsigned char)(r * 255.0f);
            px[i + 1] = (unsigned char)(g * 255.0f);
            px[i + 2] = (unsigned char)(b * 255.0f);
            px[i + 3] = (unsigned char)(h * 255.0f);
        }
    }
    return uploadTextureRGBA(px, S, false);
}

// 2. Overlapping horizontal wood clapboard siding (wood fiber + crisp plank bevel in A)
static GLuint createSidingTexture() {
    const int S = 256;
    std::vector<unsigned char> px((size_t)S * S * 4);
    const int planks = 14;
    for (int y = 0; y < S; ++y) {
        float fy = (float)y / (float)S * (float)planks;
        int plank = (int)floorf(fy);
        float ly = fy - (float)plank;
        float plankTint = 0.92f + 0.12f * texHash(plank, 3, 419u);
        for (int x = 0; x < S; ++x) {
            // Elongated horizontal wood grain
            float grain = texNoise((float)x * 0.03125f, (float)y * 0.35f, 8, 503u);
            float fine  = texNoise((float)x * 0.125f,   (float)y * 0.5f,  32, 601u);
            // Vertical butt-joint seam once per plank
            float seamX = texHash(plank, 17, 709u);
            float dx = fabsf((float)x / (float)S - seamX);
            dx = std::min(dx, 1.0f - dx);
            float joint = (dx < 0.005f) ? 0.72f : 1.0f;

            // Subtle realistic clapboard under-shadow & gentle bevel height
            float bevelAO = (ly < 0.10f) ? (0.84f + 0.16f * (ly / 0.10f)) : (0.95f + 0.05f * ly);
            float lum = std::clamp(plankTint * bevelAO * joint * (0.93f + 0.06f * grain + 0.03f * fine), 0.72f, 1.0f);
            float height = std::clamp((ly < 0.08f ? 0.25f : (0.45f + 0.50f * (1.0f - ly))) * joint + 0.04f * grain, 0.0f, 1.0f);

            size_t i = ((size_t)y * S + x) * 4;
            px[i + 0] = (unsigned char)(lum * 255.0f);
            px[i + 1] = (unsigned char)(lum * 252.0f);
            px[i + 2] = (unsigned char)(lum * 246.0f);
            px[i + 3] = (unsigned char)(height * 255.0f);
        }
    }
    return uploadTextureRGBA(px, S, false);
}

// 3. Staggered architectural roof shingles / clay tiles (crisp course lips + granule bump in A)
static GLuint createRoofTexture() {
    const int S = 256;
    std::vector<unsigned char> px((size_t)S * S * 4);
    const int rows = 14;
    const int cols = 8;
    for (int y = 0; y < S; ++y) {
        float fy = (float)y / (float)S * (float)rows;
        int row = (int)floorf(fy);
        float ly = fy - (float)row;
        for (int x = 0; x < S; ++x) {
            float fx = (float)x / (float)S * (float)cols + ((row & 1) ? 0.5f : 0.0f);
            int col = (int)floorf(fx) % cols;
            float lx = fx - floorf(fx);

            float tileVar = 0.80f + 0.28f * texHash(col, row, 821u);
            float grit = texNoise((float)x * 0.25f, (float)y * 0.25f, 64, 911u);
            float streak = texFbm((float)x * 0.0625f, (float)y * 0.015625f, 16, 977u);

            // Natural slate/tile shingle gap & subtle overlap lip shadow
            float gap = (lx < 0.045f || lx > 0.955f) ? 0.78f : 1.0f;
            float lipAO = (ly < 0.13f) ? (0.76f + 0.24f * (ly / 0.13f)) : (0.93f + 0.07f * ly);
            float lum = std::clamp(tileVar * gap * lipAO * (0.88f + 0.16f * grit) * (0.92f + 0.10f * streak), 0.56f, 1.0f);
            float height = std::clamp((ly < 0.09f ? 0.22f : (0.40f + 0.54f * (1.0f - ly))) * (gap < 0.9f ? 0.55f : 1.0f) + 0.04f * grit, 0.0f, 1.0f);

            size_t i = ((size_t)y * S + x) * 4;
            px[i + 0] = (unsigned char)(lum * 255.0f);
            px[i + 1] = (unsigned char)(lum * 250.0f);
            px[i + 2] = (unsigned char)(lum * 246.0f);
            px[i + 3] = (unsigned char)(height * 255.0f);
        }
    }
    return uploadTextureRGBA(px, S, false);
}

// 4. Corrugated galvanized metal ribs (silos, industrial roofs, barn sheeting)
static GLuint createMetalTexture() {
    const int S = 256;
    std::vector<unsigned char> px((size_t)S * S * 4);
    for (int y = 0; y < S; ++y) {
        float panelSeam = ((y % 64) < 2) ? 0.68f : 1.0f;
        for (int x = 0; x < S; ++x) {
            float rib = 0.5f + 0.5f * sinf((float)x / (float)S * 6.2831853f * 18.0f);
            float brushed = texNoise((float)x * 0.25f, (float)y * 0.03125f, 64, 1103u);
            float pat = texFbm((float)x * 0.04f, (float)y * 0.04f, 16, 1217u);
            float lum = std::clamp((0.76f + 0.18f * rib) * panelSeam * (0.88f + 0.14f * brushed) * (0.90f + 0.14f * pat), 0.42f, 1.0f);
            float height = std::clamp(0.15f + 0.78f * rib * panelSeam + 0.05f * brushed, 0.0f, 1.0f);

            size_t i = ((size_t)y * S + x) * 4;
            px[i + 0] = (unsigned char)(lum * 246.0f);
            px[i + 1] = (unsigned char)(lum * 250.0f);
            px[i + 2] = (unsigned char)(lum * 255.0f);
            px[i + 3] = (unsigned char)(height * 255.0f);
        }
    }
    return uploadTextureRGBA(px, S, false);
}

// Helper: draw an organic pointed/lobed leaf onto a floating-point RGBA canvas
static inline void drawLeafBlob(std::vector<float>& buf, int S,
                                float cx, float cy, float ang, float len, float wid,
                                float r, float g, float b, bool lobed) {
    float ca = cosf(ang), sa = sinf(ang);
    int rPix = (int)ceilf(std::max(len, wid) * S * 1.25f) + 2;
    int icx = (int)(cx * S), icy = (int)(cy * S);
    int x0 = std::max(0, icx - rPix), x1 = std::min(S - 1, icx + rPix);
    int y0 = std::max(0, icy - rPix), y1 = std::min(S - 1, icy + rPix);
    for (int py = y0; py <= y1; ++py) {
        float dy = ((float)py + 0.5f) / (float)S - cy;
        for (int px = x0; px <= x1; ++px) {
            float dx = ((float)px + 0.5f) / (float)S - cx;
            // Local coordinates: u along leaf length [-1..1], v across width [-1..1]
            float u = ( dx * ca + dy * sa) / len;
            float v = (-dx * sa + dy * ca) / wid;
            if (u < -1.0f || u > 1.0f) continue;
            // Natural leaf silhouette tapering to stem (-1) and pointed tip (+1)
            float profile = sqrtf(std::max(0.0f, 1.0f - u * u));
            profile *= (0.72f + 0.28f * (1.0f - u)); // slightly wider past midpoint
            if (lobed) {
                profile *= 0.78f + 0.26f * fabsf(sinf((u + 1.0f) * 3.8f));
            }
            float av = fabsf(v);
            if (av > profile) continue;
            float edge = std::clamp((profile - av) * 5.0f, 0.0f, 1.0f);
            // Midrib vein & lateral shading
            float vein = expf(-av * 14.0f) * 0.14f;
            float tipLight = 0.85f + 0.22f * (u * 0.5f + 0.5f);
            float lr = std::clamp((r + vein * 0.35f) * tipLight, 0.0f, 1.0f);
            float lg = std::clamp((g + vein * 0.55f) * tipLight, 0.0f, 1.0f);
            float lb = std::clamp((b + vein * 0.20f) * tipLight, 0.0f, 1.0f);
            size_t idx = ((size_t)py * S + px) * 4;
            float dstA = buf[idx + 3];
            float srcA = edge;
            float outA = srcA + dstA * (1.0f - srcA);
            if (outA > 1e-4f) {
                buf[idx + 0] = (lr * srcA + buf[idx + 0] * dstA * (1.0f - srcA)) / outA;
                buf[idx + 1] = (lg * srcA + buf[idx + 1] * dstA * (1.0f - srcA)) / outA;
                buf[idx + 2] = (lb * srcA + buf[idx + 2] * dstA * (1.0f - srcA)) / outA;
                buf[idx + 3] = std::min(1.0f, outA);
            }
        }
    }
}

static inline void drawLineSeg(std::vector<float>& buf, int S,
                               float x0, float y0, float x1, float y1, float thick,
                               float r, float g, float b) {
    float minX = std::min(x0, x1) - thick, maxX = std::max(x0, x1) + thick;
    float minY = std::min(y0, y1) - thick, maxY = std::max(y0, y1) + thick;
    int ix0 = std::max(0, (int)floorf(minX * S)), ix1 = std::min(S - 1, (int)ceilf(maxX * S));
    int iy0 = std::max(0, (int)floorf(minY * S)), iy1 = std::min(S - 1, (int)ceilf(maxY * S));
    float vx = x1 - x0, vy = y1 - y0;
    float len2 = vx * vx + vy * vy + 1e-7f;
    for (int py = iy0; py <= iy1; ++py) {
        float fy = ((float)py + 0.5f) / (float)S;
        for (int px = ix0; px <= ix1; ++px) {
            float fx = ((float)px + 0.5f) / (float)S;
            float tt = std::clamp(((fx - x0) * vx + (fy - y0) * vy) / len2, 0.0f, 1.0f);
            float dx = fx - (x0 + vx * tt), dy = fy - (y0 + vy * tt);
            float d = sqrtf(dx * dx + dy * dy);
            if (d > thick) continue;
            float a = std::clamp((thick - d) / (thick * 0.45f), 0.0f, 1.0f);
            size_t idx = ((size_t)py * S + px) * 4;
            float dstA = buf[idx + 3];
            float outA = a + dstA * (1.0f - a);
            if (outA > 1e-4f) {
                buf[idx + 0] = (r * a + buf[idx + 0] * dstA * (1.0f - a)) / outA;
                buf[idx + 1] = (g * a + buf[idx + 1] * dstA * (1.0f - a)) / outA;
                buf[idx + 2] = (b * a + buf[idx + 2] * dstA * (1.0f - a)) / outA;
                buf[idx + 3] = std::min(1.0f, outA);
            }
        }
    }
}

// Convert float RGBA canvas to 8-bit RGBA with bleed-fill on transparent pixels (prevents dark mip halos!)
static inline std::vector<unsigned char> finalizeCutout(const std::vector<float>& buf, int S,
                                                        float fillR, float fillG, float fillB) {
    std::vector<unsigned char> px((size_t)S * S * 4);
    for (int i = 0; i < S * S; ++i) {
        float a = buf[(size_t)i * 4 + 3];
        float r = (a > 0.05f) ? buf[(size_t)i * 4 + 0] : fillR;
        float g = (a > 0.05f) ? buf[(size_t)i * 4 + 1] : fillG;
        float b = (a > 0.05f) ? buf[(size_t)i * 4 + 2] : fillB;
        px[(size_t)i * 4 + 0] = (unsigned char)(std::clamp(r, 0.0f, 1.0f) * 255.0f);
        px[(size_t)i * 4 + 1] = (unsigned char)(std::clamp(g, 0.0f, 1.0f) * 255.0f);
        px[(size_t)i * 4 + 2] = (unsigned char)(std::clamp(b, 0.0f, 1.0f) * 255.0f);
        px[(size_t)i * 4 + 3] = (unsigned char)(std::clamp(a, 0.0f, 1.0f) * 255.0f);
    }
    return px;
}

// 5. Broadleaf / Oak / Birch / Maple alpha-cutout leaf cluster (neutral high-value green so
//    vertex color + species tint can produce oak green, birch lime, poplar olive, or autumn amber!)
static GLuint createOakLeafClusterTexture() {
    const int S = 256;
    std::vector<float> buf((size_t)S * S * 4, 0.0f);
    // Woody branching twigs
    drawLineSeg(buf, S, 0.50f, 0.94f, 0.50f, 0.32f, 0.014f, 0.34f, 0.27f, 0.19f);
    drawLineSeg(buf, S, 0.50f, 0.72f, 0.24f, 0.48f, 0.010f, 0.36f, 0.28f, 0.20f);
    drawLineSeg(buf, S, 0.50f, 0.68f, 0.76f, 0.46f, 0.010f, 0.36f, 0.28f, 0.20f);
    drawLineSeg(buf, S, 0.50f, 0.46f, 0.30f, 0.24f, 0.008f, 0.38f, 0.30f, 0.21f);
    drawLineSeg(buf, S, 0.50f, 0.44f, 0.70f, 0.22f, 0.008f, 0.38f, 0.30f, 0.21f);

    // 26 overlapping lobed leaves layered from darker back leaves to sunlit front tips
    for (int k = 0; k < 26; ++k) {
        float r1 = texHash(k, 1, 1301u);
        float r2 = texHash(k, 2, 1301u);
        float r3 = texHash(k, 3, 1301u);
        float ring = (float)k / 25.0f;
        float theta = (float)k * 2.39996f + r1 * 0.5f; // golden angle phyllotaxis
        float rad = 0.06f + 0.31f * sqrtf(ring);
        float cx = 0.50f + cosf(theta) * rad;
        float cy = 0.49f + sinf(theta) * rad * 0.96f;
        float ang = theta + (r2 - 0.5f) * 0.75f;
        float len = 0.115f + 0.065f * r3;
        float wid = len * (0.56f + 0.16f * r1);
        float shade = 0.58f + 0.42f * (0.35f + 0.65f * ring);
        drawLeafBlob(buf, S, cx, cy, ang, len, wid,
                     shade * (0.86f + 0.12f * r2),
                     shade * (0.98f),
                     shade * (0.78f + 0.10f * r1), true);
    }
    return uploadTextureRGBA(finalizeCutout(buf, S, 0.72f, 0.84f, 0.64f), S, true);
}

// 6. Spruce / Pine needle bough alpha-cutout texture (hundreds of crisp fine needles on twigs)
static GLuint createPineBoughTexture() {
    const int S = 256;
    std::vector<float> buf((size_t)S * S * 4, 0.0f);
    // Central woody bough + 4 sub-twigs
    struct Twig { float x0, y0, x1, y1; int count; };
    const Twig twigs[] = {
        {0.50f, 0.94f, 0.50f, 0.10f, 64},
        {0.50f, 0.76f, 0.16f, 0.42f, 40},
        {0.50f, 0.76f, 0.84f, 0.42f, 40},
        {0.50f, 0.50f, 0.22f, 0.20f, 34},
        {0.50f, 0.50f, 0.78f, 0.20f, 34},
    };
    for (int t = 0; t < 5; ++t) {
        const auto& tw = twigs[t];
        drawLineSeg(buf, S, tw.x0, tw.y0, tw.x1, tw.y1, 0.011f, 0.34f, 0.25f, 0.16f);
        float baseAng = atan2f(tw.y1 - tw.y0, tw.x1 - tw.x0);
        for (int n = 0; n < tw.count; ++n) {
            float f = (float)n / (float)tw.count;
            float px = tw.x0 + (tw.x1 - tw.x0) * f;
            float py = tw.y0 + (tw.y1 - tw.y0) * f;
            float side = (n & 1) ? 1.0f : -1.0f;
            float rnd = texHash(t * 97 + n, 5, 1607u);
            float nAng = baseAng + side * (0.55f + 0.55f * rnd);
            float nLen = (0.055f + 0.045f * (1.0f - f * 0.45f)) * (0.75f + 0.45f * rnd);
            float ex = px + cosf(nAng) * nLen;
            float ey = py + sinf(nAng) * nLen;
            float shade = 0.55f + 0.45f * f * (0.75f + 0.25f * rnd);
            drawLineSeg(buf, S, px, py, ex, ey, 0.0085f,
                        shade * 0.72f, shade * 0.96f, shade * 0.74f);
        }
    }
    return uploadTextureRGBA(finalizeCutout(buf, S, 0.54f, 0.74f, 0.56f), S, true);
}

// 7. Curved grass & wheat-blade tuft alpha-cutout texture (22 tapered blades fanning up from y=0)
static GLuint createGrassTuftTexture() {
    const int S = 256;
    std::vector<float> buf((size_t)S * S * 4, 0.0f);
    for (int k = 0; k < 28; ++k) {
        float r1 = texHash(k, 1, 1901u);
        float r2 = texHash(k, 2, 1901u);
        float r3 = texHash(k, 3, 1901u);
        float baseX = 0.10f + 0.80f * ((float)k / 27.0f) + (r1 - 0.5f) * 0.05f;
        float lean = ((baseX - 0.5f) * 0.65f) + (r2 - 0.5f) * 0.34f;
        float topY = 0.10f + 0.36f * r3;
        float prevX = baseX, prevY = 0.99f;
        const int segs = 10;
        for (int s = 1; s <= segs; ++s) {
            float f = (float)s / (float)segs;
            float curX = baseX + lean * (f * f);
            float curY = 0.99f - (0.99f - topY) * f;
            float thick = (0.017f * (1.0f - f * 0.82f)) * (0.82f + 0.32f * r1);
            // Dark earthy root AO -> rich natural grass -> warm sunlit blade tip
            float shade = 0.34f + 0.66f * f;
            float r = shade * (0.64f + 0.26f * f + 0.10f * r2);
            float g = shade * (0.88f + 0.10f * r1);
            float b = shade * (0.48f + 0.10f * (1.0f - f));
            drawLineSeg(buf, S, prevX, prevY, curX, curY, thick, r, g, b);
            prevX = curX; prevY = curY;
        }
    }
    return uploadTextureRGBA(finalizeCutout(buf, S, 0.55f, 0.76f, 0.42f), S, true);
}

// Keep backward-compatible aliases so existing call sites stay clean
static inline GLuint createArchitecturalTexture() { return createSidingTexture(); }
static inline GLuint createFoliageTexture()       { return createOakLeafClusterTexture(); }
