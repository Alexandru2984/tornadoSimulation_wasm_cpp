#pragma once
// =====================================================================
// Hardware-instanced 3D ground cover:
//   - Wind-swaying grass & golden wheat tufts (alpha-cutout crossed cards)
//   - Sculpted angular field boulders & mossy rocks
//   - Rolled straw hay bales on farmlands
// Rebuilt only when camera moves > 2.5m (zero per-frame CPU overhead; 3 draw calls total).
// =====================================================================

#include <glm/glm.hpp>
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

#include "terrain_noise.h"

struct CoverInstance {
    float x, y, z, scale;
    float yaw, r, g, b;
};

struct CoverLayer {
    GLuint vao = 0, vbo = 0, ebo = 0, instVBO = 0;
    GLsizei indexCount = 0;
    GLsizei instanceCount = 0;
    size_t capacity = 0;

    void destroy() {
        if (instVBO) { glDeleteBuffers(1, &instVBO); instVBO = 0; }
        if (vbo)     { glDeleteBuffers(1, &vbo);     vbo = 0; }
        if (ebo)     { glDeleteBuffers(1, &ebo);     ebo = 0; }
        if (vao)     { glDeleteVertexArrays(1, &vao); vao = 0; }
        indexCount = 0;
        instanceCount = 0;
        capacity = 0;
    }

    void uploadInstances(const std::vector<CoverInstance>& list) {
        instanceCount = (GLsizei)list.size();
        if (!instVBO || list.empty()) return;
        glBindBuffer(GL_ARRAY_BUFFER, instVBO);
        if (list.size() > capacity) {
            capacity = std::max(list.size() * 2, (size_t)256);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(capacity * sizeof(CoverInstance)),
                         nullptr, GL_DYNAMIC_DRAW);
        }
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        (GLsizeiptr)(list.size() * sizeof(CoverInstance)), list.data());
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
};

struct GroundCoverSystem {
    CoverLayer grass;
    CoverLayer rocks;
    CoverLayer bales;
    glm::vec2 lastCenter{1e6f, 1e6f};
    uint32_t lastSeed = 0xFFFFFFFFu;
    int lastQuality = -1;

    static inline float cellHash(int x, int z, uint32_t salt) {
        uint32_t n = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u + g_worldSeed * 1597334677u + salt * 1442695041u;
        n = (n ^ (n >> 13)) * 1274126177u;
        return (float)((n ^ (n >> 16)) & 0xFFFFu) / 65535.0f;
    }

    struct V { glm::vec3 p, n, c; glm::vec2 uv; };

    static void setupLayer(CoverLayer& layer, const std::vector<V>& verts, const std::vector<unsigned int>& idx) {
        layer.destroy();
        glGenVertexArrays(1, &layer.vao);
        glGenBuffers(1, &layer.vbo);
        glGenBuffers(1, &layer.ebo);
        glGenBuffers(1, &layer.instVBO);

        glBindVertexArray(layer.vao);
        glBindBuffer(GL_ARRAY_BUFFER, layer.vbo);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(V)), verts.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, layer.ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idx.size() * sizeof(unsigned int)), idx.data(), GL_STATIC_DRAW);

        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, p));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, n));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, c));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*)offsetof(V, uv));

        glBindBuffer(GL_ARRAY_BUFFER, layer.instVBO);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(256 * sizeof(CoverInstance)), nullptr, GL_DYNAMIC_DRAW);
        layer.capacity = 256;
        glEnableVertexAttribArray(4);
        glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(CoverInstance), (void*)0);
        glVertexAttribDivisor(4, 1);
        glEnableVertexAttribArray(5);
        glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(CoverInstance), (void*)(4 * sizeof(float)));
        glVertexAttribDivisor(5, 1);

        glBindVertexArray(0);
        layer.indexCount = (GLsizei)idx.size();
    }

    void init() {
        // 1. Crossed 3-card grass / wheat tuft (0, 60, 120 deg)
        {
            std::vector<V> v;
            std::vector<unsigned int> idx;
            for (int k = 0; k < 3; ++k) {
                float a = (float)k * 1.0471975f;
                float ca = cosf(a), sa = sinf(a);
                float hw = 0.56f, h = 0.46f;
                glm::vec3 n(-sa, 0.35f, ca);
                n = glm::normalize(n);
                unsigned int base = (unsigned int)v.size();
                // Note: texture row 0 is top of grass (tips), row S-1 is roots -> uv.y = 1 at bottom, 0 at top
                v.push_back({{-ca * hw, -0.04f, -sa * hw}, n, {1, 1, 1}, {0.0f, 1.0f}});
                v.push_back({{ ca * hw, -0.04f,  sa * hw}, n, {1, 1, 1}, {1.0f, 1.0f}});
                v.push_back({{ ca * hw,  h,      sa * hw}, n, {1, 1, 1}, {1.0f, 0.0f}});
                v.push_back({{-ca * hw,  h,     -sa * hw}, n, {1, 1, 1}, {0.0f, 0.0f}});
                idx.insert(idx.end(), {base, base+1, base+2, base, base+2, base+3});
            }
            setupLayer(grass, v, idx);
        }

        // 2. Angular sculpted boulder (perturbed faceted icosahedron-style rock)
        {
            std::vector<V> v;
            std::vector<unsigned int> idx;
            const int rings = 4, segs = 7;
            auto rockPt = [](int r, int s) {
                float phi = (float)r / (float)rings * 3.14159265f;
                float th  = (float)s / (float)segs  * 6.2831853f;
                float sp = sinf(phi), cp = cosf(phi);
                glm::vec3 d(sp * cosf(th), cp * 0.68f, sp * sinf(th));
                float n = 0.78f + 0.24f * sinf(d.x * 4.7f + d.z * 3.1f)
                                + 0.14f * cosf(d.y * 5.2f - d.x * 2.9f);
                d *= n;
                d.y += 0.36f; // sit partially embedded in ground
                return d;
            };
            for (int r = 0; r < rings; ++r) {
                for (int s = 0; s < segs; ++s) {
                    glm::vec3 a = rockPt(r, s);
                    glm::vec3 b = rockPt(r, (s + 1) % segs);
                    glm::vec3 c = rockPt(r + 1, (s + 1) % segs);
                    glm::vec3 d = rockPt(r + 1, s);
                    glm::vec3 n1 = glm::normalize(glm::cross(b - a, c - a) + glm::vec3(0, 1e-4f, 0));
                    glm::vec3 n2 = glm::normalize(glm::cross(c - a, d - a) + glm::vec3(0, 1e-4f, 0));
                    glm::vec3 rockCol = glm::mix(glm::vec3(0.46f, 0.44f, 0.42f), glm::vec3(0.36f, 0.43f, 0.30f),
                                                 glm::smoothstep(0.45f, 0.85f, n1.y));
                    unsigned int base = (unsigned int)v.size();
                    v.push_back({a, n1, rockCol, {0,0}});
                    v.push_back({b, n1, rockCol, {0,0}});
                    v.push_back({c, n1, rockCol, {0,0}});
                    idx.insert(idx.end(), {base, base+1, base+2});
                    base = (unsigned int)v.size();
                    v.push_back({a, n2, rockCol, {0,0}});
                    v.push_back({c, n2, rockCol, {0,0}});
                    v.push_back({d, n2, rockCol, {0,0}});
                    idx.insert(idx.end(), {base, base+1, base+2});
                }
            }
            setupLayer(rocks, v, idx);
        }

        // 3. Rolled golden straw hay bale (horizontal cylinder resting on ground)
        {
            std::vector<V> v;
            std::vector<unsigned int> idx;
            const int segs = 12;
            float R = 0.56f, halfLen = 0.62f;
            glm::vec3 sideCol(0.76f, 0.62f, 0.28f);
            glm::vec3 endCol(0.64f, 0.50f, 0.22f);
            // Barrel surface (axis along Z, center Y = R * 0.94)
            for (int i = 0; i < segs; ++i) {
                float a0 = (float)i / segs * 6.2831853f;
                float a1 = (float)(i + 1) / segs * 6.2831853f;
                glm::vec3 n0(cosf(a0), sinf(a0), 0.0f);
                glm::vec3 n1(cosf(a1), sinf(a1), 0.0f);
                glm::vec3 p00(n0.x * R, R * 0.94f + n0.y * R, -halfLen);
                glm::vec3 p01(n0.x * R, R * 0.94f + n0.y * R,  halfLen);
                glm::vec3 p10(n1.x * R, R * 0.94f + n1.y * R, -halfLen);
                glm::vec3 p11(n1.x * R, R * 0.94f + n1.y * R,  halfLen);
                unsigned int base = (unsigned int)v.size();
                v.push_back({p00, n0, sideCol, {0,0}});
                v.push_back({p01, n0, sideCol, {0,0}});
                v.push_back({p11, n1, sideCol, {0,0}});
                v.push_back({p10, n1, sideCol, {0,0}});
                idx.insert(idx.end(), {base, base+1, base+2, base, base+2, base+3});
            }
            // End caps
            for (int end = -1; end <= 1; end += 2) {
                float z = end * halfLen;
                glm::vec3 n(0, 0, (float)end);
                unsigned int cIdx = (unsigned int)v.size();
                v.push_back({{0, R * 0.94f, z}, n, endCol * 0.85f, {0,0}});
                for (int i = 0; i <= segs; ++i) {
                    float a = (float)i / segs * 6.2831853f;
                    v.push_back({{cosf(a) * R, R * 0.94f + sinf(a) * R, z}, n, endCol, {0,0}});
                }
                for (int i = 0; i < segs; ++i) {
                    if (end > 0) idx.insert(idx.end(), {cIdx, cIdx + 1 + (unsigned)i, cIdx + 2 + (unsigned)i});
                    else         idx.insert(idx.end(), {cIdx, cIdx + 2 + (unsigned)i, cIdx + 1 + (unsigned)i});
                }
            }
            setupLayer(bales, v, idx);
        }
    }

    void destroy() {
        grass.destroy();
        rocks.destroy();
        bales.destroy();
    }

    void update(const glm::vec3& camPos, int qualityLevel, const glm::vec3& biomeTint) {
        glm::vec2 center(camPos.x, camPos.z);
        if (glm::length(center - lastCenter) < 2.6f && lastSeed == g_worldSeed && lastQuality == qualityLevel)
            return;
        lastCenter = center;
        lastSeed = g_worldSeed;
        lastQuality = qualityLevel;

        std::vector<CoverInstance> grassList, rockList, baleList;

        // Quality-scaled radius & spacing (lush coverage with lean overdraw)
        float grassRadius = (qualityLevel == 0) ? 16.0f : (qualityLevel == 1 ? 22.0f : 27.0f);
        float grassStep   = (qualityLevel == 0) ? 1.85f : (qualityLevel == 1 ? 1.55f : 1.38f);
        grassList.reserve(2800);
        rockList.reserve(220);
        baleList.reserve(90);

        int gxMin = (int)floorf((center.x - grassRadius) / grassStep);
        int gxMax = (int)ceilf ((center.x + grassRadius) / grassStep);
        int gzMin = (int)floorf((center.y - grassRadius) / grassStep);
        int gzMax = (int)ceilf ((center.y + grassRadius) / grassStep);

        for (int iz = gzMin; iz <= gzMax; ++iz) {
            for (int ix = gxMin; ix <= gxMax; ++ix) {
                float r0 = cellHash(ix, iz, 11u);
                float r1 = cellHash(ix, iz, 23u);
                float r2 = cellHash(ix, iz, 37u);
                float wx = ((float)ix + 0.12f + 0.76f * r0) * grassStep;
                float wz = ((float)iz + 0.12f + 0.76f * r1) * grassStep;

                float dx = wx - center.x, dz = wz - center.y;
                if (dx * dx + dz * dz > grassRadius * grassRadius) continue;

                float h = getTerrainHeight(wx, wz);
                if (h < WATER_LEVEL + 0.28f || h > 3.9f) continue;

                // Skip asphalt roads & gravel shoulders cleanly
                RoadSample rs = sampleRoadNetwork(wx, wz);
                if (rs.dist < 3.65f) continue;

                // Estimate slope to skip rocky cliffs
                float hx = getTerrainHeight(wx + 0.6f, wz);
                float hz = getTerrainHeight(wx, wz + 0.6f);
                float slope = sqrtf((hx - h) * (hx - h) + (hz - h) * (hz - h)) / 0.6f;
                if (slope > 0.38f) continue;

                int biome = sampleParcelBiome(wx, wz);
                if (biome == 2) continue; // freshly plowed dark soil has no grass tufts!

                // Natural clumping density so fields have organic paths & clearings
                float densityCut = (biome == 1) ? 0.86f : (biome == 0 ? 0.72f : 0.50f);
                if (r2 > densityCut) continue;

                float r3 = cellHash(ix, iz, 53u);
                float sc = 0.65f + 0.52f * r3;
                glm::vec3 tint;
                if (biome == 1) {
                    // Golden harvest wheat stalks
                    sc *= 1.38f;
                    tint = glm::mix(glm::vec3(0.58f, 0.46f, 0.16f), glm::vec3(0.76f, 0.60f, 0.21f), r3)
                         * glm::mix(glm::vec3(1.0f), biomeTint, 0.45f);
                } else if (biome == 3) {
                    // Dry steppe / prairie straw-olive grass
                    sc *= 0.86f;
                    tint = glm::mix(glm::vec3(0.32f, 0.31f, 0.15f), glm::vec3(0.46f, 0.39f, 0.19f), r3) * biomeTint;
                } else {
                    // Rich grounded meadow grass matching terrain palette cleanly
                    tint = glm::mix(glm::vec3(0.18f, 0.32f, 0.10f), glm::vec3(0.30f, 0.40f, 0.14f), r3) * biomeTint;
                }
                grassList.push_back({wx, h, wz, sc, r0 * 6.2831853f, tint.r, tint.g, tint.b});
            }
        }

        // Boulders & Hay Bales on a wider 5.5m scatter grid up to 62m
        float propRadius = (qualityLevel == 0) ? 38.0f : 58.0f;
        float propStep = 5.5f;
        int pxMin = (int)floorf((center.x - propRadius) / propStep);
        int pxMax = (int)ceilf ((center.x + propRadius) / propStep);
        int pzMin = (int)floorf((center.y - propRadius) / propStep);
        int pzMax = (int)ceilf ((center.y + propRadius) / propStep);

        for (int iz = pzMin; iz <= pzMax; ++iz) {
            for (int ix = pxMin; ix <= pxMax; ++ix) {
                float r0 = cellHash(ix, iz, 107u);
                float r1 = cellHash(ix, iz, 131u);
                float r2 = cellHash(ix, iz, 157u);
                float wx = ((float)ix + 0.15f + 0.70f * r0) * propStep;
                float wz = ((float)iz + 0.15f + 0.70f * r1) * propStep;
                float dx = wx - center.x, dz = wz - center.y;
                if (dx * dx + dz * dz > propRadius * propRadius) continue;

                float h = getTerrainHeight(wx, wz);
                if (h < WATER_LEVEL - 0.15f) continue;

                RoadSample rs = sampleRoadNetwork(wx, wz);
                if (rs.dist < 3.8f) continue;

                float hx = getTerrainHeight(wx + 0.8f, wz);
                float hz = getTerrainHeight(wx, wz + 0.8f);
                float slope = sqrtf((hx - h) * (hx - h) + (hz - h) * (hz - h)) / 0.8f;
                int biome = sampleParcelBiome(wx, wz);

                // Field boulders near hillsides, shorelines & scrub
                float rockProb = (slope > 0.22f || h > 2.2f || h < WATER_LEVEL + 0.45f) ? 0.38f
                               : (biome == 3 ? 0.16f : 0.06f);
                if (r2 < rockProb) {
                    float r3 = cellHash(ix, iz, 179u);
                    float sc = 0.38f + 0.95f * r3 * r3;
                    float shade = 0.72f + 0.34f * r1;
                    rockList.push_back({wx, h - 0.12f * sc, wz, sc, r0 * 6.2831853f,
                                        shade, shade * 0.98f, shade * 0.95f});
                } else if (biome == 1 && h > WATER_LEVEL + 0.35f && slope < 0.20f && rs.dist > 6.5f && r2 > 0.86f) {
                    // Rolled golden straw hay bales sitting in harvested wheat parcels!
                    float r3 = cellHash(ix, iz, 211u);
                    float sc = 0.88f + 0.26f * r3;
                    baleList.push_back({wx, h, wz, sc, r0 * 6.2831853f, 1.0f, 0.98f, 0.92f});
                }
            }
        }

        grass.uploadInstances(grassList);
        rocks.uploadInstances(rockList);
        bales.uploadInstances(baleList);
    }
};
