#pragma once
// =====================================================================
// Procedural high-resolution surface micro-textures (no external assets)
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

// Subtle architectural siding / stucco / shingle surface grain (neutral white-centered
// so vertex colors remain crisp and natural without painting fake stripes).
static GLuint createArchitecturalTexture() {
    const int S = 256;
    std::vector<unsigned char> px((size_t)S * S * 3);
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            float n1 = texNoise(x * 0.0625f, y * 0.0625f, 16, 11u);
            float n2 = texNoise(x * 0.25f,   y * 0.25f,   64, 29u);
            // Subtle horizontal clapboard / course bevel shadow
            float course = (float)(y % 16) / 16.0f;
            float plankBevel = (course < 0.12f) ? (0.86f + course * 1.1f) : (0.96f + 0.04f * course);
            float grain = 0.88f + 0.14f * n1 + 0.08f * n2;
            float v = std::clamp(grain * plankBevel, 0.72f, 1.0f);
            unsigned char b = (unsigned char)(v * 255.0f);
            size_t i = ((size_t)y * S + x) * 3;
            px[i + 0] = b;
            px[i + 1] = b;
            px[i + 2] = (unsigned char)std::clamp((int)b - 3, 0, 255);
        }
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, S, S, 0, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

// Organic mottled foliage & bark variation texture
static GLuint createFoliageTexture() {
    const int S = 128;
    std::vector<unsigned char> px((size_t)S * S * 3);
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            float n1 = texNoise(x * 0.125f, y * 0.125f, 16, 47u);
            float n2 = texNoise(x * 0.5f,   y * 0.5f,   64, 71u);
            float v = std::clamp(0.76f + 0.24f * n1 + 0.14f * n2, 0.65f, 1.0f);
            size_t i = ((size_t)y * S + x) * 3;
            px[i + 0] = (unsigned char)(v * 242.0f);
            px[i + 1] = (unsigned char)(v * 255.0f);
            px[i + 2] = (unsigned char)(v * 236.0f);
        }
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, S, S, 0, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}
