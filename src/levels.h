#pragma once
// =====================================================================
// 10-Level Storm Sector / Biome Progression System
//
// Each wave (1..10, cycling into heightened storm sectors in Endless)
// brings a distinct atmosphere, lighting mood, terrain biome tint,
// weather severity and settlement architecture profile.
// =====================================================================

#include <glm/glm.hpp>
#include <algorithm>

struct LevelSpec {
    int   wave;
    int   efScale;
    const char* asciiRo;    // ASCII-only for native 5x7 bitmap font HUD
    const char* asciiEn;
    float targetDayTime;    // 0=midnight, 0.25=sunrise, 0.5=noon, 0.75=sunset
    float targetWeather;    // 0=clear .. 1=violent supercell
    glm::vec3 biomeTint;    // modulates terrain grass & foliage palette
    // Architectural composition probabilities (farmhouse is remainder)
    float barnWeight;       // red timber barns
    float townWeight;       // two-story suburban/town houses
    float landmarkChance;   // chance of Silo (3) or Water Tower (4) per chunk
    bool  preferWaterTower; // false=grain silo, true=municipal water tower
    float pineBias;         // 0..1 spruce vs broadleaf oak ratio
};

static const int LEVEL_COUNT = 10;

static const LevelSpec LEVELS[LEVEL_COUNT] = {
    // 1 (EF0): Quiet Meadow — crisp morning sun, gentle cottages & pastures
    { 1, 0, "PASUNEA LINA",       "QUIET MEADOW",      0.34f, 0.42f, {1.02f, 1.08f, 0.94f}, 0.22f, 0.14f, 0.18f, false, 0.45f },
    // 2 (EF1): Harvest Valley — warm golden noon, red barns & wheat fields
    { 2, 1, "VALEA FERMEI",       "HARVEST VALLEY",    0.42f, 0.55f, {1.26f, 1.06f, 0.70f}, 0.46f, 0.12f, 0.28f, false, 0.40f },
    // 3 (EF1): County Highway — gathering overcast, roadside towns & traffic
    { 3, 1, "DRUMUL JUDETEAN",    "COUNTY HIGHWAY",    0.56f, 0.66f, {1.04f, 0.98f, 0.85f}, 0.20f, 0.40f, 0.26f, true,  0.50f },
    // 4 (EF2): Pine Ridge — misty cool timberlands, dense spruce slopes
    { 4, 2, "PADUREA DE BRAZI",   "PINE RIDGE",        0.62f, 0.75f, {0.76f, 0.96f, 0.84f}, 0.24f, 0.18f, 0.24f, false, 0.84f },
    // 5 (EF2): Lakeside Village — dramatic amber dusk, cottages & storm water
    { 5, 2, "SATUL DE PE LAC",    "LAKESIDE VILLAGE",  0.69f, 0.80f, {1.18f, 0.92f, 0.72f}, 0.22f, 0.36f, 0.30f, true,  0.55f },
    // 6 (EF3): Silo Plains — ochre storm sky, towering silos & industrial farms
    { 6, 3, "CAMPIA SILOZURILOR", "SILO PLAINS",       0.73f, 0.86f, {1.22f, 0.94f, 0.66f}, 0.38f, 0.14f, 0.48f, false, 0.38f },
    // 7 (EF3): Westside Suburbs — eerie green-slate twilight, dense 2-story homes
    { 7, 3, "CARTIERUL DE VEST",  "WESTSIDE SUBURBS",  0.76f, 0.90f, {0.84f, 0.96f, 0.94f}, 0.08f, 0.64f, 0.32f, true,  0.48f },
    // 8 (EF4): Storm Ridge — moody highland stormfront, torrential rain
    { 8, 4, "CREASTA FURTUNII",   "STORM RIDGE",       0.80f, 0.94f, {0.78f, 0.88f, 0.96f}, 0.24f, 0.36f, 0.36f, true,  0.76f },
    // 9 (EF4): Old Town — nocturnal storm twilight, glowing town blocks
    { 9, 4, "ORASUL VECHI",       "OLD TOWN",          0.86f, 0.97f, {0.76f, 0.84f, 0.92f}, 0.10f, 0.68f, 0.40f, true,  0.52f },
    // 10 (EF5): Supercell Finale — catastrophic midnight EF5 supercell
    {10, 5, "OCHIUL APOCALIPSEI", "SUPERCELL FINALE",  0.94f, 1.00f, {0.72f, 0.90f, 0.88f}, 0.20f, 0.56f, 0.50f, true,  0.60f },
};

inline const LevelSpec& getLevelSpec(int waveNumber) {
    if (waveNumber <= 1) return LEVELS[0];
    if (waveNumber <= LEVEL_COUNT) return LEVELS[waveNumber - 1];
    // Endless mode cycles dramatic EF3-EF5 sectors (waves 6..10)
    return LEVELS[5 + ((waveNumber - 1) % 5)];
}
