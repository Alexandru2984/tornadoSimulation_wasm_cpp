#pragma once
// =====================================================================
// Procedural terrain noise & height function
// =====================================================================

#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>

#include "constants.h"

// World variant: 0 is the classic world, the daily challenge uses another
// one per day. It is mixed into every hash (terrain here, object placement
// in generateChunk), so a seed is a whole different world; 0 leaves the
// classic one bit-for-bit unchanged.
inline uint32_t g_worldSeed = 0;

static float hashNoise(int ix, int iz) {
    // Use uint32_t for all arithmetic — signed overflow is undefined behaviour.
    uint32_t n = (uint32_t)ix * 374761393u + (uint32_t)iz * 668265263u + g_worldSeed * 2246822519u;
    n = (n << 13) ^ n;
    return 1.0f - (float)((n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7fffffffu) / 1073741824.0f;
}

static float smoothNoise(float x, float z) {
    int ix = (int)floorf(x);
    int iz = (int)floorf(z);
    float fx = x - ix;
    float fz = z - iz;
    // Smoothstep
    fx = fx * fx * (3.0f - 2.0f * fx);
    fz = fz * fz * (3.0f - 2.0f * fz);
    float a = hashNoise(ix, iz);
    float b = hashNoise(ix + 1, iz);
    float c = hashNoise(ix, iz + 1);
    float d = hashNoise(ix + 1, iz + 1);
    return a + fx * (b - a) + fz * (c - a) + fx * fz * (a - b - c + d);
}

static float fbmNoise(float x, float z, int octaves, float persistence = 0.5f) {
    float total = 0.0f, amplitude = 1.0f, frequency = 1.0f, maxVal = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        total += smoothNoise(x * frequency, z * frequency) * amplitude;
        maxVal += amplitude;
        amplitude *= persistence;
        frequency *= 2.0f;
    }
    return total / maxVal;
}

// Get terrain height at any world position
static float getTerrainHeight(float x, float z) {
    // Large-scale hills/mountains
    float h = fbmNoise(x * 0.012f, z * 0.012f, 5, 0.55f) * 6.0f;
    // Medium ridges
    h += fbmNoise(x * 0.035f + 50.0f, z * 0.035f + 50.0f, 3, 0.5f) * 1.5f;
    // Flatten near origin so player starts on flat ground
    float dist = sqrtf(x * x + z * z);
    float flatFactor = glm::smoothstep(8.0f, 50.0f, dist);
    h *= flatFactor;
    // Raise the flattened start plateau above the water level so the
    // spawn area is dry land and destructible objects spawn nearby
    h += (1.0f - flatFactor) * 1.2f;
    return h;
}

// ── Deterministic county road network (mirrored identically in fragment.glsl) ──
// Two gently winding perpendicular road grids spaced every 56m.
struct RoadSample {
    float dist;     // distance in meters to nearest road centerline
    float tangentYaw; // radians (rotation around Y) parallel to nearest road
    bool  isEW;     // true if nearest road runs mostly East-West
};

inline RoadSample sampleRoadNetwork(float x, float z) {
    const float period = 56.0f;
    // Slight deterministic offset per world seed so daily worlds have fresh layouts
    float ox = (float)(g_worldSeed % 97u) * 0.5f;
    float oz = (float)((g_worldSeed / 97u) % 97u) * 0.5f;

    // Winding coordinates
    float wx = (x + ox) + sinf((z + oz) * 0.032f) * 7.5f + cosf((z + oz) * 0.015f) * 3.5f;
    float wz = (z + oz) + cosf((x + ox) * 0.030f) * 7.5f + sinf((x + ox) * 0.014f) * 3.5f;

    auto wrapDist = [&](float v) {
        float m = fmodf(v + period * 0.5f, period);
        if (m < 0.0f) m += period;
        return m - period * 0.5f;
    };

    float dx = fabsf(wrapDist(wx));
    float dz = fabsf(wrapDist(wz));

    RoadSample out;
    if (dx < dz) {
        // Nearest road runs roughly North-South (along Z)
        float dxdz = cosf((z + oz) * 0.032f) * 0.032f * 7.5f - sinf((z + oz) * 0.015f) * 0.015f * 3.5f;
        out.dist = dx / sqrtf(1.0f + dxdz * dxdz);
        out.tangentYaw = atan2f(-dxdz, 1.0f);
        out.isEW = false;
    } else {
        // Nearest road runs roughly East-West (along X)
        float dzdx = -sinf((x + ox) * 0.030f) * 0.030f * 7.5f + cosf((x + ox) * 0.014f) * 0.014f * 3.5f;
        out.dist = dz / sqrtf(1.0f + dzdx * dzdx);
        out.tangentYaw = atan2f(1.0f, -dzdx);
        out.isEW = true;
    }
    return out;
}

// Forest grove density in 0..1 (higher values = wooded hills/groves)
inline float getForestDensity(float x, float z) {
    float n = fbmNoise(x * 0.022f + 130.0f, z * 0.022f - 85.0f, 3, 0.5f);
    return glm::clamp(n * 0.5f + 0.5f, 0.0f, 1.0f);
}

// Deterministic countryside parcel biome (synced with shaders/fragment.glsl)
// Returns: 0 = lush pasture/meadow, 1 = golden wheat field, 2 = dark plowed soil, 3 = dry steppe/scrub
inline int sampleParcelBiome(float x, float z) {
    float ox = (float)(g_worldSeed % 97u) * 0.5f;
    float oz = (float)((g_worldSeed / 97u) % 97u) * 0.5f;
    float wx = (x + ox) + sinf((z + oz) * 0.045f) * 4.2f;
    float wz = (z + oz) + cosf((x + ox) * 0.045f) * 4.2f;
    int px = (int)floorf(wx / 26.0f);
    int pz = (int)floorf(wz / 26.0f);
    // Match GLSL hash21(vec2(px, pz)) deterministically enough for matching grass/hay-bale regions
    float hx = fmodf(fabsf(sinf((float)px * 127.1f + (float)pz * 311.7f) * 43758.5453f), 1.0f);
    if (hx < 0.42f) return 0; // lush meadow
    if (hx < 0.70f) return 1; // golden wheat
    if (hx < 0.84f) return 2; // plowed loam
    return 3;                 // dry prairie / scrub
}
