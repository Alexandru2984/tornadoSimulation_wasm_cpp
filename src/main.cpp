// =====================================================================
// Tornado 3D simulation — desktop (OpenGL 3.3) & browser (WebGL 2 / Emscripten)
// =====================================================================

// ── Platform includes ────────────────────────────────────────────────
#ifdef PLATFORM_EMSCRIPTEN
  #include <emscripten/emscripten.h>
  #include <emscripten/html5.h>
  #include <GLES3/gl3.h>
  #include <GLFW/glfw3.h>
#else
  #include <glad/glad.h>
  #include <GLFW/glfw3.h>
#endif

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>
#include <cmath>
#include <random>
#include <chrono>
#include <string>
#include <cstddef>
#include <unordered_set>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <deque>

// For getcwd fallback paths (works on both POSIX & Emscripten)
#ifdef _WIN32
  #include <direct.h>
  #define GET_CWD _getcwd
#else
  #include <unistd.h>
  #include <limits.h>
  #define GET_CWD getcwd
#endif

#include "constants.h"
#include "terrain_noise.h"
#include "audio_web.h"
#include "web_bridge.h"
#include "font5x7.h"
#include "i18n.h"
#include "shadow_map.h"
#include "textures.h"
#include "levels.h"
#include "ground_cover.h"

// Uniform location caches
struct MainUniforms {
    GLint proj=-1, view=-1, model=-1, normalMat=-1, lightSpace=-1, time=-1, camPos=-1;
    GLint instanced=-1;
    GLint enableSwirl=-1, tint=-1, opacity=-1, objType=-1, hasAlbedo=-1, albedo=-1;
    GLint texSiding=-1, texRoof=-1, texMetal=-1;
    GLint shadowMap=-1, shadowsEnabled=-1;
    GLint lightningFlash=-1, windBend=-1, windSource=-1;
    GLint timeOfDay=-1, waterLevel=-1, weather=-1, efScale=-1;
    GLint tornadoPos=-1, tornadoScale=-1, biomeTint=-1, roadOffset=-1;
};
struct CoverUniforms {
    GLint proj=-1, view=-1, lightSpace=-1, camPos=-1, time=-1;
    GLint tornadoPos=-1, tornadoScale=-1, weather=-1, efScale=-1;
    GLint windFactor=-1, fadeNear=-1, fadeFar=-1;
    GLint albedo=-1, useCutout=-1, shadowMap=-1, shadowsEnabled=-1;
    GLint timeOfDay=-1, lightningFlash=-1;
};
struct ShadowUniforms {
    GLint lightSpace=-1, model=-1, instanced=-1, time=-1, windBend=-1, windSource=-1;
    GLint useCutout=-1, cutoutTex=-1;
};
struct ObjInstance {
    glm::mat4 model;
    glm::vec4 tint;
};
struct ParticleUniforms {
    GLint proj=-1, view=-1, model=-1, color=-1, pointScale=-1;
    GLint dayBright=-1, lightningFlash=-1;
};
struct SkyUniforms {
    GLint lightningFlash=-1, time=-1, timeOfDay=-1, weather=-1, efScale=-1;
    GLint camPos=-1, camForward=-1, camRight=-1, camUp=-1, tanHalfFov=-1, aspect=-1;
    GLint tornadoPos=-1, tornadoScale=-1;
};
struct RainUniforms {
    GLint proj=-1, view=-1, dayBright=-1, lightningFlash=-1;
};
struct HudUniforms {
    GLint fontTex=-1;
};

// ── Structs ──────────────────────────────────────────────────────────
struct Camera {
    glm::vec3 pos{0.0f, 2.0f, 8.0f};
    float yaw   = -90.0f;
    float pitch  = 0.0f;
    float speed  = 5.0f;
    float sensitivity = 0.12f;
    glm::mat4 getView() const {
        glm::vec3 dir;
        dir.x = cosf(glm::radians(yaw)) * cosf(glm::radians(pitch));
        dir.y = sinf(glm::radians(pitch));
        dir.z = sinf(glm::radians(yaw)) * cosf(glm::radians(pitch));
        return glm::lookAt(pos, pos + glm::normalize(dir), glm::vec3(0, 1, 0));
    }
};

struct Particle { glm::vec3 pos; glm::vec3 vel; float life; };
struct Vertex   { glm::vec3 pos; glm::vec3 normal; glm::vec3 col; };

struct SimpleModel { GLuint vao = 0, vbo = 0, ebo = 0; GLsizei indexCount = 0; };

#include "meshes.h"

struct DestructibleHouse {
    glm::vec3 pos;
    float health = 1.0f;
    bool destroyed = false;
    int chunkX = 0, chunkZ = 0;  // which chunk owns this
    int genIdx = 0;              // deterministic index within the chunk
    float yaw = 0.0f;            // road-aligned orientation
    float scale = 1.45f;         // natural size variation
    int variant = 0;             // 0=farmhouse, 1=barn, 2=townhouse, 3=silo, 4=water tower
    glm::vec3 wallTint{1.0f, 1.0f, 1.0f};
    bool isLandmark = false;
};

struct Debris {
    glm::vec3 pos;
    glm::vec3 vel;
    float rotAngle;
    glm::vec3 rotAxis;
    float angVel;
    float life;
    float size;
    int colorType; // 0=brick, 1=wood, 2=roof
};

struct LightningState {
    float nextFlash = 3.0f;
    float intensity = 0.0f;
};

struct RainParticle {
    glm::vec3 pos;
};

struct ChunkTree {
    glm::vec3 pos;
    int chunkX = 0, chunkZ = 0;
    float health = 1.0f;
    bool destroyed = false;
    int genIdx = 0;
    int variant = 0;             // 0=pine/spruce, 1=broadleaf oak
    float yaw = 0.0f;
    float scale = 2.0f;
};

// New destructible objects
struct ChunkProp {
    glm::vec3 pos;
    int chunkX = 0, chunkZ = 0;
    float health = 1.0f;
    bool destroyed = false;
    int propType; // 0=fence, 1=car, 2=pole
    float yaw;    // road/pasture rotation
    int genIdx = 0;
    int variant = 0;             // for cars: 0=sedan, 1=pickup
    glm::vec3 paintCol{0.68f, 0.16f, 0.14f};
};

struct ScorchMark {
    glm::vec3 pos;
    float radius;
};

// Floating "+N" score popup that rises and fades at a world position
struct ScorePopup {
    glm::vec3 pos;
    int points;
    float life;
    float maxLife;
};

// Animal that wanders around and flees from the tornado (cow or sheep)
struct ChunkAnimal {
    glm::vec3 pos;
    int chunkX = 0, chunkZ = 0;
    int genIdx = 0;
    int species = 0;           // 0=cow, 1=sheep
    float health = 1.0f;
    bool destroyed = false;
    float yaw = 0.0f;          // facing direction
    glm::vec2 wanderDir{1.0f, 0.0f};
    float wanderTimer = 0.0f;  // seconds until a new wander direction
    float speed = 0.0f;        // current movement speed (for the waddle)
};

// Car that drives around the world in straight-ish lines
struct ChunkVehicle {
    glm::vec3 pos;
    int chunkX = 0, chunkZ = 0;
    int genIdx = 0;
    float health = 1.0f;
    bool destroyed = false;
    float yaw = 0.0f;
    glm::vec2 dir{1.0f, 0.0f};
    float turnTimer = 0.0f;    // seconds until the next heading change
    int variant = 0;           // 0=sedan, 1=pickup
    glm::vec3 paintCol{0.18f, 0.36f, 0.68f};
};

// Bird that flies overhead and scatters away from the tornado
struct ChunkBird {
    glm::vec3 pos;
    int chunkX = 0, chunkZ = 0;
    int genIdx = 0;
    float health = 1.0f;
    bool destroyed = false;
    float yaw = 0.0f;
    glm::vec2 dir{1.0f, 0.0f};
    float turnTimer = 0.0f;
    float flapPhase = 0.0f;    // wing-flap animation offset
    float baseHeight = 9.0f;   // cruising height above terrain
};

struct Score {
    int housesDestroyed   = 0;
    int treesDestroyed    = 0;
    int propsDestroyed    = 0;
    int animalsDestroyed  = 0;
    int vehiclesDestroyed = 0;
    int birdsDestroyed    = 0;
    int totalDestroyed    = 0;
    int scorePoints       = 0;
};

// Game state machine
// MENU = attract mode behind the start screen: the world animates, nothing scores.
enum class GamePhase { PLAYING, WAVE_ANNOUNCE, VICTORY, GAME_OVER, MENU };

// Wave definition
struct Wave {
    int number      = 1;
    int target      = 5;     // destroys needed to advance
    int destroyed   = 0;     // current wave progress
    float timer     = 0.0f;  // time in this wave
    float announceTimer = 0.0f;
    int efScale     = 0;     // EF0..EF5
};

// Power-up types
enum class PowerUpType { SPEED_BOOST, SIZE_DOUBLE, MAGNET, SHIELD, SCORE_2X, FREEZE };
static const int POWERUP_TYPE_COUNT = 6;
struct PowerUp {
    glm::vec3 pos;
    PowerUpType type;
    float spawnTime = 0.0f;
    bool collected = false;
};

// Active power-up effect
struct ActivePowerUp {
    PowerUpType type;
    float remaining = 0.0f;
};

// Track which chunks are currently loaded
struct ChunkKey {
    int x, z;
    bool operator==(const ChunkKey& o) const { return x==o.x && z==o.z; }
};
struct ChunkKeyHash {
    size_t operator()(const ChunkKey& k) const {
        // Boost-style hash_combine for better distribution than XOR-with-shift.
        size_t h1 = std::hash<int>()(k.x);
        size_t h2 = std::hash<int>()(k.z);
        return h1 ^ (h2 * 2654435761ULL + 0x9e3779b9ULL + (h1 << 6) + (h1 >> 2));
    }
};

// All state that main_loop() needs, collected in one place so both
// main() and main_loop() can access it.
struct AppState {
    GLFWwindow* window = nullptr;
    Camera camera;
    glm::vec2 tornadoPos{0.0f, 0.0f};
    glm::vec2 tornadoTarget{0.0f, 0.0f};
    bool hasTornadoTarget = false;
    float startTime = 0.0f;
    // Game clock: advances only while the simulation runs, so pausing (or a
    // backgrounded tab) does not eat the decay grace period or inflate the
    // run time the way the wall clock did.
    float gameTime = 0.0f;

    // Shaders
    GLuint program         = 0;
    GLuint shadowProgram   = 0;
    GLuint particleProgram = 0;

    // Directional shadow map
    ShadowMap shadowMap;

    // Tornado meshes (outer condensation funnel, inner dense vortex core, ground dust skirt)
    GLuint tornadoVAO = 0, tornadoVBO = 0, tornadoEBO = 0;
    GLsizei tornadoIndexCount = 0;
    GLuint tornadoCoreVAO = 0, tornadoCoreVBO = 0, tornadoCoreEBO = 0;
    GLsizei tornadoCoreIndexCount = 0;
    GLuint tornadoDustVAO = 0, tornadoDustVBO = 0, tornadoDustEBO = 0;
    GLsizei tornadoDustIndexCount = 0;

    // Ground / terrain
    GLuint groundVAO = 0, groundVBO = 0, groundEBO = 0;
    GLsizei terrainIndexCount = 0;  // replaces hardcoded 6
    glm::vec2 terrainCenter{0.0f, 0.0f}; // world XZ the grid is centred on

    // Water (rebuilt with exact shoreline depth whenever terrain recenters)
    GLuint waterVAO = 0, waterVBO = 0, waterEBO = 0;
    GLsizei waterIndexCount = 0;

    // Day/night (start in rich late-afternoon/morning oblique sun for dramatic shadows)
    float dayTime = 0.36f;  // 0=midnight, 0.25=sunrise, 0.5=noon, 0.75=sunset

    // Dynamic weather: 0=clear, 1=full storm — drifts toward a target
    float weatherIntensity = 0.72f;
    float weatherTarget    = 0.72f;
    float weatherTimer     = 12.0f; // seconds until the next target is picked

    // Biome color multiplier (blended smoothly by level in Stage 3)
    glm::vec3 biomeTint{1.0f, 1.0f, 1.0f};

    // Scene models (8 architectural buildings, 5 leaf-card tree species, 4 vehicles, livestock, debris)
    SimpleModel houseModels[8];   // 0=farmhouse, 1=barn, 2=townhouse, 3=silo, 4=water tower, 5=brick cottage, 6=church, 7=gas station
    SimpleModel treeTrunks[5];    // 0=spruce, 1=oak, 2=birch, 3=poplar, 4=autumn maple
    SimpleModel treeCanopies[5];  // alpha-cutout needle/leaf cluster canopies
    SimpleModel vehicleModels[4]; // 0=sedan, 1=pickup, 2=tractor, 3=box truck
    SimpleModel sheep;
    SimpleModel debrisModels[3];  // 0=plank, 1=roof sheet, 2=brick
    SimpleModel groundRing;       // ground target / landmark beacon ring

    // Shared hardware-instancing buffer (cuts ~500 draw calls down to ~25 batched calls)
    GLuint instVBO = 0;
    size_t instCapacity = 0;

    // Textures (PBR architectural + alpha-cutout foliage/grass)
    GLuint brickTex = 0, sidingTex = 0, roofTex = 0, metalTex = 0;
    GLuint leafTex = 0, pineTex = 0, grassTex = 0;

    // Hardware-instanced 3D ground cover (grass/wheat tufts, boulders, hay bales)
    GLuint coverProgram = 0;
    CoverUniforms cu;
    GroundCoverSystem groundCover;

    // Uniform location caches
    MainUniforms mu;
    ShadowUniforms shu;
    ParticleUniforms pu;
    SkyUniforms su;
    RainUniforms ru;
    HudUniforms hu;

    // Score & tornado growth
    Score score;
    float tornadoScale = 1.0f;
    float lastDestroyTime = 0.0f;  // for decay grace period

    // Combo multiplier
    int   comboCount      = 0;
    float comboTimer      = 0.0f;
    float comboMultiplier = 1.0f;

    // Camera shake (impact feedback)
    float shakeAmp = 0.0f;

    // Haptics throttle (avoid a constant buzz while destroying)
    float lastHapticTime = -1.0f;

    // Run stats
    int   maxCombo   = 0;
    int   bestScore  = 0;
    float runStartT  = 0.0f;   // game time when the current run began

    // Tornado path trail (world XZ positions)
    std::deque<glm::vec2> tornadoTrail;
    float trailSampleTimer = 0.0f;

    // Wave system
    GamePhase gamePhase = GamePhase::WAVE_ANNOUNCE;
    Wave wave;
    float victoryTimer = 0.0f;   // also reused as the game-over screen timer
    float minScaleTimer = 0.0f;  // time spent at minimum tornado size
    bool endlessMode = false;    // keep spawning waves after wave 10
    bool timeAttack = false;     // score-chase mode with a countdown
    bool daily = false;          // ...on the daily world (implies timeAttack)
    float timeAttackRemaining = 0.0f;

    // Power-ups
    std::vector<PowerUp> powerUps;
    std::vector<ActivePowerUp> activePowerUps;
    float powerUpSpawnTimer = 5.0f; // first spawn after 5s

    // Sound state
    bool soundInitialized = false;

    // Destruction
    std::vector<DestructibleHouse> houses;
    std::vector<Debris> debrisPieces;
    SimpleModel debrisCube;

    // Weather & 3D branching lightning bolts
    LightningState lightning;
    GLuint boltVAO = 0, boltVBO = 0;
    GLsizei boltVertCount = 0;
    std::vector<RainParticle> rainDrops;
    GLuint rainVAO = 0, rainVBO = 0;
    std::vector<float> rainBuf;

    // Sky
    GLuint skyVAO = 0;
    GLuint skyProgram = 0;
    GLuint rainProgram = 0;
    GLuint hudProgram = 0;
    GLuint fontTex = 0;
    GLuint hudVAO = 0, hudVBO = 0;
    std::vector<float> hudBuf;    // batched HUD vertices for one draw call
    size_t hudVBOCapacity = 0;    // current VBO size in bytes

    // Props (fences, cars, poles)
    std::vector<ChunkProp> chunkProps;
    SimpleModel fence;
    SimpleModel car;
    SimpleModel pole;

    // Animals
    std::vector<ChunkAnimal> animals;
    SimpleModel cow;

    // Moving vehicles (reuse the car mesh)
    std::vector<ChunkVehicle> vehicles;

    // Birds
    std::vector<ChunkBird> birds;
    SimpleModel bird;

    // Floating score popups
    std::vector<ScorePopup> scorePopups;

    // Ground scorch marks
    std::deque<ScorchMark> scorchMarks;
    float scorchTimer = 0.0f;
    GLuint scorchVAO = 0, scorchVBO = 0, scorchEBO = 0; // simple flat quad for scorch

    // Particles
    GLuint particleVAO = 0, particleVBO = 0;
    std::vector<Particle> particles;
    std::mt19937 rng;
    std::uniform_real_distribution<float> rnd01{0.0f, 1.0f};
    std::vector<float> particleBuf; // persistent upload buffer

    // Timing / FPS
    double lastT     = 0.0;
    double fpsTimer  = 0.0;
    int    fpsFrames = 0;
#ifdef PLATFORM_EMSCRIPTEN
    // Non-blocking 2-frame GPU fence ring: caps command-buffer backlog on slow/software GPUs
    // while keeping zero stall on fast hardware GPUs.
    GLsync gpuSync[2]     = {nullptr, nullptr};
    double gpuSyncTime[2] = {0.0, 0.0};
    int    gpuSyncIdx     = 0;
#endif

    // Mouse-look state
    bool   mouseLookActive = false;
    double lastMx = 0.0, lastMy = 0.0;

    // Chunk system
    std::vector<ChunkTree> chunkTrees;
    std::unordered_set<ChunkKey, ChunkKeyHash> loadedChunks;

    // Persistent record of destroyed objects so unloading and reloading a
    // chunk does not resurrect them (see makeObjKey).
    std::unordered_set<uint64_t> destroyedObjs;
};

// ── Global state ─────────────────────────────────────────────────────
static AppState  app;
static double    g_mouseX = 0.0;
static double    g_mouseY = 0.0;

// Touch input state (set from JavaScript on mobile)
static float g_touchMoveX  = 0.0f;  // virtual joystick -1..1
static float g_touchMoveY  = 0.0f;
static float g_touchLookDX = 0.0f;  // camera look delta (pixels/frame)
static float g_touchLookDY = 0.0f;
static bool  g_touchLookActive = false;

// Runtime-adjustable state (can be set from JS)
static int   g_activeParticles = MAX_PARTICLES;  // quality preset control
static int   g_qualityLevel    = 2;              // 0=low, 1=medium, 2=high
static bool  g_paused          = false;
static int   g_difficulty      = 1;              // 0=easy, 1=normal, 2=hard
// Difficulty chosen in the UI; applied when the next run starts so it cannot
// be switched mid-run (e.g. start on Hard for the board, finish on Easy).
static int   g_pendingDifficulty = 1;
static bool  g_reducedMotion   = false;          // no camera shake, soft flashes
static int   g_tornadoSkin     = 0;              // 0=classic, 1=fire, 2=ice, 3=plasma, 4=gold
static bool  g_cameraFollow    = false;          // auto-follow tornado camera
static float g_cameraZoom      = 1.0f;           // distance/zoom multiplier (0.5..2.2)
static bool  g_canvasHud       = true;           // toggled off by Stage 4 HTML storm HUD

static void snapCameraToTornado() {
    auto& s = app;
    glm::vec2 toTor(s.tornadoPos.x - s.camera.pos.x, s.tornadoPos.y - s.camera.pos.z);
    float dist = glm::length(toTor);
    if (dist > 0.1f) {
        s.camera.yaw = glm::degrees(atan2f(toTor.y, toTor.x));
    }
    float idealDist = 14.0f * g_cameraZoom;
    float yawR = glm::radians(s.camera.yaw);
    glm::vec2 fwd(cosf(yawR), sinf(yawR));
    s.camera.pos.x = s.tornadoPos.x - fwd.x * idealDist;
    s.camera.pos.z = s.tornadoPos.y - fwd.y * idealDist;
    float groundY = getTerrainHeight(s.camera.pos.x, s.camera.pos.z);
    s.camera.pos.y = std::max(groundY + 2.4f * g_cameraZoom, WATER_LEVEL + 1.8f);
    s.camera.pitch = -8.0f;
}

// Per-difficulty multipliers (index by g_difficulty)
static float diffDecayMult()   { const float v[3] = {0.6f, 1.0f, 1.5f};  return v[std::clamp(g_difficulty,0,2)]; }
static float diffDamageMult()  { const float v[3] = {1.3f, 1.0f, 0.85f}; return v[std::clamp(g_difficulty,0,2)]; }
static float diffFadeMult()    { const float v[3] = {1.5f, 1.0f, 0.7f};  return v[std::clamp(g_difficulty,0,2)]; }
static float diffPowerupMult() { const float v[3] = {1.4f, 1.0f, 0.7f}; return v[std::clamp(g_difficulty,0,2)]; }

// ── Run lifecycle (shared by the JS exports and the native key handlers) ──
static void buildTerrainMesh(float centerX, float centerZ);
static void buildWaterMesh(float centerX, float centerZ);

// Switches the procedural world (see g_worldSeed). Everything generated
// from the old seed is dropped; chunks come back around the camera on the
// next frame and the terrain mesh is rebuilt now.
static void setWorldSeed(uint32_t seed) {
    auto& s = app;
    if (seed == g_worldSeed) return;
    g_worldSeed = seed;
    s.houses.clear();
    s.chunkTrees.clear();
    s.chunkProps.clear();
    s.animals.clear();
    s.vehicles.clear();
    s.birds.clear();
    s.loadedChunks.clear();
    s.destroyedObjs.clear();
    s.debrisPieces.clear();
    s.scorchMarks.clear();
    s.powerUps.clear();
    buildTerrainMesh(s.terrainCenter.x, s.terrainCenter.y);
}

static RunMode currentMode() {
    return app.daily ? MODE_DAILY : app.timeAttack ? MODE_TIME_ATTACK : MODE_CLASSIC;
}

// Starts a fresh run. `announce` tells the page (run token, UI); returning
// to the menu resets the same way but is not a run.
static void resetRun(RunMode mode, bool announce = true) {
    auto& s = app;
    const bool timeAttack = mode != MODE_CLASSIC;
    s.daily = mode == MODE_DAILY;
    // The daily challenge is the same for everyone: Normal difficulty, the
    // same starting spot, light, weather and power-up sequence. Its world
    // seed is set by the caller (start_daily).
    g_difficulty = s.daily ? 1 : g_pendingDifficulty;
    if (s.daily) {
        s.camera = Camera{};
        s.tornadoPos = glm::vec2(0.0f, 0.0f);
        s.dayTime = 0.32f;
        s.weatherIntensity = s.weatherTarget = 0.7f;
        s.weatherTimer = 12.0f;
        s.rng.seed(g_worldSeed);
        buildTerrainMesh(0.0f, 0.0f);
    }
    s.score = Score{};
    s.tornadoScale = 1.0f;
    s.tornadoTarget = s.tornadoPos;
    s.hasTornadoTarget = false;
    s.lastDestroyTime = s.gameTime;
    s.wave = Wave{};
    s.wave.target = WAVE_BASE_TARGET;
    const LevelSpec& lvl1 = getLevelSpec(1);
    if (!s.daily) {
        s.dayTime = (mode == MODE_CLASSIC) ? lvl1.targetDayTime : 0.38f;
        s.weatherIntensity = (mode == MODE_CLASSIC) ? lvl1.targetWeather : 0.68f;
        s.weatherTarget = s.weatherIntensity;
    }
    s.biomeTint = (mode == MODE_CLASSIC) ? lvl1.biomeTint : glm::vec3(1.0f, 1.0f, 1.0f);
    s.gamePhase = GamePhase::WAVE_ANNOUNCE;
    s.victoryTimer = 0.0f;
    s.minScaleTimer = 0.0f;
    s.endlessMode = false;
    s.timeAttack = timeAttack;
    s.timeAttackRemaining = timeAttack ? TIME_ATTACK_SECONDS : 0.0f;
    s.activePowerUps.clear();
    s.powerUps.clear();
    s.powerUpSpawnTimer = 5.0f;
    for (auto& h  : s.houses)      { h.health  = 1.0f; h.destroyed  = false; }
    for (auto& tr : s.chunkTrees)  { tr.health = 1.0f; tr.destroyed = false; }
    for (auto& pr : s.chunkProps)  { pr.health = 1.0f; pr.destroyed = false; }
    for (auto& an : s.animals)     { an.health = 1.0f; an.destroyed = false; }
    for (auto& v  : s.vehicles)    { v.health  = 1.0f; v.destroyed  = false; }
    for (auto& b  : s.birds)       { b.health  = 1.0f; b.destroyed  = false; }
    s.destroyedObjs.clear();
    s.debrisPieces.clear();
    s.scorchMarks.clear();
    s.scorePopups.clear();
    s.comboCount = 0;
    s.comboTimer = 0.0f;
    s.comboMultiplier = 1.0f;
    s.tornadoTrail.clear();
    s.trailSampleTimer = 0.0f;
    s.maxCombo = 0;
    s.runStartT = s.gameTime;
    g_paused = false;
    if (announce) notifyRunStart((int)mode, g_difficulty);
}

// After a classic victory: keep the run going with ever-harder waves.
static bool continueEndless() {
    auto& s = app;
    if (s.gamePhase != GamePhase::VICTORY || s.timeAttack) return false;
    s.endlessMode = true;
    s.wave.number++;
    s.wave.target = WAVE_BASE_TARGET + (s.wave.number - 1) * WAVE_TARGET_STEP;
    s.wave.destroyed = 0;
    s.wave.announceTimer = 0.0f;
    s.wave.efScale = 5;
    s.gamePhase = GamePhase::WAVE_ANNOUNCE;
    s.victoryTimer = 0.0f;
    s.lastDestroyTime = s.gameTime;
    playWaveSound();
    vibrate(45);
    return true;
}

// Run statistics for the UI / leaderboard (see RunStat in web_bridge.h).
static int runStat(int which) {
    const auto& s = app;
    switch (which) {
        case STAT_SCORE:      return s.score.scorePoints;
        case STAT_WAVE:       return s.wave.number;
        case STAT_HOUSES:     return s.score.housesDestroyed;
        case STAT_TREES:      return s.score.treesDestroyed;
        case STAT_PROPS:      return s.score.propsDestroyed;
        case STAT_ANIMALS:    return s.score.animalsDestroyed;
        case STAT_VEHICLES:   return s.score.vehiclesDestroyed;
        case STAT_BIRDS:      return s.score.birdsDestroyed;
        case STAT_MAX_COMBO:  return s.maxCombo;
        case STAT_RUN_TIME:   return (int)(s.gameTime - s.runStartT);
        case STAT_MODE:       return (int)currentMode();
        case STAT_DIFFICULTY: return g_difficulty;
        case STAT_ENDLESS:    return s.endlessMode ? 1 : 0;
        case STAT_DESTROYED:  return s.score.totalDestroyed;
        case STAT_PHASE:      return (int)s.gamePhase;
        case STAT_TORNADO_X10:return (int)(s.tornadoScale * 10.0f);
        case STAT_EF_SCALE:   return std::clamp(s.wave.efScale, 0, 5);
        case STAT_WAVE_DESTROYED: return s.wave.destroyed;
        case STAT_WAVE_TARGET:    return s.wave.target;
        case STAT_COMBO_COUNT:    return s.comboCount;
        case STAT_COMBO_MULT_X10: return (int)roundf(s.comboMultiplier * 10.0f);
        case STAT_TA_REMAINING_X10: return (int)ceilf(std::max(0.0f, s.timeAttackRemaining) * 10.0f);
        case STAT_FADE_PCT: {
            float limit = GAMEOVER_FADE_TIME * diffFadeMult();
            return (limit > 0.01f) ? std::clamp((int)roundf((s.minScaleTimer / limit) * 100.0f), 0, 100) : 0;
        }
        case STAT_WEATHER_PCT:  return std::clamp((int)roundf(s.weatherIntensity * 100.0f), 0, 100);
        case STAT_ANNOUNCE_PCT: {
            if (s.gamePhase != GamePhase::WAVE_ANNOUNCE) return 0;
            return std::clamp((int)roundf((s.wave.announceTimer / WAVE_ANNOUNCE_TIME) * 100.0f), 1, 100);
        }
        case STAT_TOR_DIST_M: {
            glm::vec2 toTor(s.tornadoPos.x - s.camera.pos.x, s.tornadoPos.y - s.camera.pos.z);
            return (int)roundf(glm::length(toTor));
        }
        case STAT_TOR_BEARING_DEG: {
            float yawRad = glm::radians(s.camera.yaw);
            glm::vec2 camFwd(cosf(yawRad), sinf(yawRad));
            glm::vec2 camRight(-sinf(yawRad), cosf(yawRad));
            glm::vec2 toTor(s.tornadoPos.x - s.camera.pos.x, s.tornadoPos.y - s.camera.pos.z);
            float d = glm::length(toTor);
            if (d <= 0.1f) return 0;
            glm::vec2 dir = toTor / d;
            return (int)roundf(glm::degrees(atan2f(glm::dot(dir, camRight), glm::dot(dir, camFwd))));
        }
        case STAT_PU_MASK: {
            int mask = 0;
            for (const auto& ap : s.activePowerUps) mask |= (1 << (int)ap.type);
            return mask;
        }
        default:              return 0;
    }
}

// Spawn a signature landmark (Silo or Water Tower) ahead of the storm when entering a new sector
static void spawnLevelLandmark(const LevelSpec& lvl) {
    auto& s = app;
    float yawRad = glm::radians(s.camera.yaw);
    glm::vec2 fwd(cosf(yawRad), sinf(yawRad));
    glm::vec2 rgt(-fwd.y, fwd.x);
    for (int attempt = 0; attempt < 8; ++attempt) {
        float dist = 16.0f + (float)attempt * 3.0f;
        float lat  = (attempt % 2 == 0 ? 1.0f : -1.0f) * (3.0f + (float)(attempt % 3) * 3.5f);
        float px = s.tornadoPos.x + fwd.x * dist + rgt.x * lat;
        float pz = s.tornadoPos.y + fwd.y * dist + rgt.y * lat;
        RoadSample road = sampleRoadNetwork(px, pz);
        if (road.dist < 5.0f) continue;
        float py = getTerrainHeight(px, pz);
        if (py < WATER_LEVEL + 0.3f) continue;
        DestructibleHouse h;
        h.pos = glm::vec3(px, py - 0.14f, pz);
        h.health = 1.0f;
        h.destroyed = false;
        h.chunkX = (int)floorf(px / CHUNK_SIZE);
        h.chunkZ = (int)floorf(pz / CHUNK_SIZE);
        h.genIdx = 900 + s.wave.number;
        h.yaw = road.tangentYaw;
        h.scale = 1.62f;
        h.variant = lvl.preferWaterTower ? 4 : 3;
        h.wallTint = glm::vec3(1.0f);
        h.isLandmark = true;
        s.houses.push_back(h);
        break;
    }
}

#ifdef PLATFORM_EMSCRIPTEN
extern "C" {
    EMSCRIPTEN_KEEPALIVE void touch_set_move(float x, float y) {
        g_touchMoveX = std::isfinite(x) ? std::clamp(x, -1.0f, 1.0f) : 0.0f;
        g_touchMoveY = std::isfinite(y) ? std::clamp(y, -1.0f, 1.0f) : 0.0f;
    }
    EMSCRIPTEN_KEEPALIVE void touch_set_look(float dx, float dy, int active) {
        g_touchLookDX = std::isfinite(dx) ? std::clamp(dx, -500.0f, 500.0f) : 0.0f;
        g_touchLookDY = std::isfinite(dy) ? std::clamp(dy, -500.0f, 500.0f) : 0.0f;
        g_touchLookActive = (active != 0);
    }
    EMSCRIPTEN_KEEPALIVE void touch_set_cursor(float nx, float ny) {
        g_mouseX = std::isfinite(nx) ? (double)std::clamp(nx, -2.0f, 2.0f) : 0.0;
        g_mouseY = std::isfinite(ny) ? (double)std::clamp(ny, -2.0f, 2.0f) : 0.0;
    }
    // Quality preset: 0=low(600, no shadows), 1=medium(1400, 768 shadows), 2=high(2200, 1024 shadows)
    EMSCRIPTEN_KEEPALIVE void set_quality(int level) {
        int q = std::clamp(level, 0, 2);
        const int counts[3] = {600, 1400, MAX_PARTICLES};
        g_activeParticles = counts[q];
        if (q != g_qualityLevel) {
            g_qualityLevel = q;
            if (q == 0) {
                app.shadowMap.destroy();
            } else if (app.program) {
                int res = (q >= 2) ? 1024 : 768;
                if (!app.shadowMap.ready || app.shadowMap.size != res) {
                    app.shadowMap.init(res);
                }
            }
        }
    }
    EMSCRIPTEN_KEEPALIVE void toggle_sound(int muted) {
        g_soundMuted = (muted != 0);
    }
    EMSCRIPTEN_KEEPALIVE void set_paused(int paused) {
        g_paused = (paused != 0);
        setAudioPaused(g_paused);
    }
    EMSCRIPTEN_KEEPALIVE void set_tornado_skin(int skin) {
        g_tornadoSkin = std::clamp(skin, 0, 4);
    }
    EMSCRIPTEN_KEEPALIVE void set_camera_follow(int on) {
        g_cameraFollow = (on != 0);
    }
    EMSCRIPTEN_KEEPALIVE void camera_zoom(float delta) {
        if (std::isfinite(delta)) {
            g_cameraZoom = std::clamp(g_cameraZoom + delta, 0.55f, 2.2f);
        }
    }
    EMSCRIPTEN_KEEPALIVE void snap_camera_to_tornado() {
        snapCameraToTornado();
    }
    EMSCRIPTEN_KEEPALIVE void set_difficulty(int level) {
        g_pendingDifficulty = std::clamp(level, 0, 2);
        // No run in progress: nothing to protect, apply right away.
        if (app.gamePhase == GamePhase::MENU) g_difficulty = g_pendingDifficulty;
    }
    // Called from JS on the first user gesture: unlock audio + haptics.
    EMSCRIPTEN_KEEPALIVE void notify_user_gesture() {
        g_userInteracted = true;
        if (!app.soundInitialized) { initSound(); app.soundInitialized = true; }
    }
    EMSCRIPTEN_KEEPALIVE void restart_game() {
        resetRun(currentMode());
    }
    EMSCRIPTEN_KEEPALIVE void start_time_attack() {
        setWorldSeed(0);
        resetRun(MODE_TIME_ATTACK);
    }
    // mode: 0 = classic waves, 1 = Time Attack (daily: start_daily)
    EMSCRIPTEN_KEEPALIVE void start_run(int mode) {
        setWorldSeed(0);
        resetRun(mode == 1 ? MODE_TIME_ATTACK : MODE_CLASSIC);
    }
    // Daily challenge on the world of `seed` (the page derives it from the
    // UTC date, so everyone gets the same one; 0 is reserved for classic).
    EMSCRIPTEN_KEEPALIVE void start_daily(unsigned int seed) {
        setWorldSeed(seed ? seed : 1u);
        resetRun(MODE_DAILY);
    }
    // Back to the attract-mode menu (no run in progress, no run token)
    EMSCRIPTEN_KEEPALIVE void enter_menu() {
        resetRun(MODE_CLASSIC, false);
        app.gamePhase = GamePhase::MENU;
        g_paused = false;
    }
    EMSCRIPTEN_KEEPALIVE int continue_endless() {
        return continueEndless() ? 1 : 0;
    }
    EMSCRIPTEN_KEEPALIVE void set_reduced_motion(int on) {
        g_reducedMotion = (on != 0);
    }
    // HUD language: 0 = Romanian, 1 = English (see i18n.h).
    EMSCRIPTEN_KEEPALIVE void set_language(int lang) {
        g_lang = (lang == LANG_EN) ? LANG_EN : LANG_RO;
    }
    EMSCRIPTEN_KEEPALIVE int get_run_stat(int which) {
        return runStat(which);
    }
    EMSCRIPTEN_KEEPALIVE int get_score_points() {
        return app.score.scorePoints;
    }
    // 0=PLAYING, 1=WAVE_ANNOUNCE, 2=VICTORY, 3=GAME_OVER
    EMSCRIPTEN_KEEPALIVE int get_game_phase() {
        return (int)app.gamePhase;
    }
    // Remaining tenths of a second for active power-up `type` (0..5), or 0 if inactive
    EMSCRIPTEN_KEEPALIVE int get_powerup_remaining(int type) {
        for (const auto& ap : app.activePowerUps) {
            if ((int)ap.type == type)
                return std::max(0, (int)ceilf(ap.remaining * 10.0f));
        }
        return 0;
    }
    // Toggle the legacy 5x7 OpenGL bitmap HUD (web build uses HTML/SVG storm HUD)
    EMSCRIPTEN_KEEPALIVE void set_canvas_hud(int enabled) {
        g_canvasHud = (enabled != 0);
    }
    // Compact radar snapshot for the HTML Doppler radar canvas.
    // Writes triples [nx, nz, kind] into an internal static buffer (or `outBuf` if non-null).
    // Kinds: 1=house, 2=landmark, 3=vehicle, 4=powerup, 5=trail, 6=tornado
    static float g_radarBuf[180 * 3];
    EMSCRIPTEN_KEEPALIVE int get_radar_snapshot(float* outBuf, int maxItems) {
        float* dst = outBuf ? outBuf : g_radarBuf;
        int cap = outBuf ? maxItems : std::min(maxItems > 0 ? maxItems : 180, 180);
        if (cap <= 0) return 0;
        const auto& s = app;
        int n = 0;
        float yawRad = glm::radians(s.camera.yaw);
        glm::vec2 camFwd(cosf(yawRad), sinf(yawRad));
        glm::vec2 camRgt(-sinf(yawRad), cosf(yawRad));
        auto push = [&](float wx, float wz, float kind) {
            if (n >= cap) return;
            glm::vec2 d(wx - s.camera.pos.x, wz - s.camera.pos.z);
            float rx = glm::dot(d, camRgt) / MINIMAP_RADIUS;
            float ry = glm::dot(d, camFwd) / MINIMAP_RADIUS;
            if (rx * rx + ry * ry > 1.05f) return;
            dst[n * 3 + 0] = rx;
            dst[n * 3 + 1] = ry;
            dst[n * 3 + 2] = kind;
            ++n;
        };
        for (const auto& tp : s.tornadoTrail) push(tp.x, tp.y, 5.0f);
        for (const auto& h : s.houses) {
            if (h.destroyed) continue;
            push(h.pos.x, h.pos.z, h.isLandmark ? 2.0f : 1.0f);
        }
        for (const auto& v : s.vehicles) {
            if (v.destroyed) continue;
            push(v.pos.x, v.pos.z, 3.0f);
        }
        for (const auto& pu : s.powerUps) {
            if (pu.collected) continue;
            push(pu.pos.x, pu.pos.z, 4.0f);
        }
        if (n < cap) {
            glm::vec2 d(s.tornadoPos.x - s.camera.pos.x, s.tornadoPos.y - s.camera.pos.z);
            float rx = glm::dot(d, camRgt) / MINIMAP_RADIUS;
            float ry = glm::dot(d, camFwd) / MINIMAP_RADIUS;
            float r2 = rx * rx + ry * ry;
            if (r2 > 0.92f) { float sc = 0.95f / sqrtf(r2); rx *= sc; ry *= sc; }
            dst[n * 3 + 0] = rx;
            dst[n * 3 + 1] = ry;
            dst[n * 3 + 2] = 6.0f;
            ++n;
        }
        return n;
    }
    EMSCRIPTEN_KEEPALIVE float get_radar_val(int idx) {
        return (idx >= 0 && idx < 180 * 3) ? g_radarBuf[idx] : 0.0f;
    }
}
#endif

// ── Utility: file loading ────────────────────────────────────────────
static std::string loadFile(const char* path) {
    std::vector<std::string> tries;
    tries.push_back(std::string(path));
    tries.push_back(std::string("./") + path);
    tries.push_back(std::string("../") + path);
    char cwd[4096];
    if (GET_CWD(cwd, sizeof(cwd)) != nullptr) {
        tries.push_back(std::string(cwd) + "/" + path);
        tries.push_back(std::string(cwd) + "/../" + path);
    }
    for (const auto &p : tries) {
        std::ifstream in(p);
        if (in) {
            std::ostringstream ss;
            ss << in.rdbuf();
            return ss.str();
        }
    }
    std::cerr << "Failed to open (tried multiple): " << path << std::endl;
    return {};
}

// Patch GLSL version line for the current platform.
// Desktop  -> #version 330 core
// WebGL 2  -> #version 300 es  (+ precision qualifier for fragment shaders)
static std::string adaptShaderSource(const std::string& src, bool isFragment) {
#ifdef PLATFORM_EMSCRIPTEN
    std::string out = src;
    auto pos = out.find("#version 330 core");
    if (pos != std::string::npos) {
        std::string rep = "#version 300 es\n";
        if (isFragment) rep += "precision highp float;\nprecision highp int;\nprecision highp sampler2D;\n";
        out.replace(pos, 17, rep);
    }
    return out;
#else
    (void)isFragment;
    return src;
#endif
}

// ── Shader helpers ───────────────────────────────────────────────────
static GLuint compileShader(GLenum type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint len = 0; glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
        std::string log(len, '\0');
        glGetShaderInfoLog(shader, len, nullptr, &log[0]);
        std::cerr << "Shader compile error:\n" << log << "\nSource:\n" << src << std::endl;
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLuint linkProgram(GLuint v, GLuint f) {
    if (!v || !f) return 0; // shader compilation already reported its error
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint len = 0; glGetProgramiv(p, GL_INFO_LOG_LENGTH, &len);
        std::string log(len, '\0');
        glGetProgramInfoLog(p, len, nullptr, &log[0]);
        std::cerr << "Program link error: " << log << std::endl;
        glDeleteProgram(p);
        return 0;
    }
    return p;
}

// ── Particle respawn ─────────────────────────────────────────────────
static void respawnParticle(Particle& p, bool inner) {
    auto& rng   = app.rng;
    auto& rnd01 = app.rnd01;
    float a = rnd01(rng) * 2.0f * (float)M_PI;
    float r = inner ? (0.02f + rnd01(rng)*0.6f)
                    : (0.6f  + rnd01(rng)*(0.6f + rnd01(rng)*1.4f));
    float y = inner ? (0.05f + rnd01(rng)*0.6f)
                    : (0.0f  + rnd01(rng)*2.0f);
    p.pos = glm::vec3(r * cosf(a), y, r * sinf(a));
    if (inner)
        p.vel = glm::vec3(-p.pos.z*3.0f, 2.0f + rnd01(rng)*1.5f, p.pos.x*3.0f);
    else
        p.vel = glm::vec3(-p.pos.z*1.2f + (rnd01(rng)-0.5f)*2.0f,
                           0.6f + rnd01(rng)*1.5f,
                           p.pos.x*1.2f + (rnd01(rng)-0.5f)*2.0f);
    p.life = inner ? (0.4f + rnd01(rng)*1.2f) : (0.8f + rnd01(rng)*2.0f);
}

// ── Rain respawn ─────────────────────────────────────────────────────
static void respawnRain(RainParticle& r, const glm::vec3& camPos) {
    auto& rng   = app.rng;
    auto& rnd01 = app.rnd01;
    r.pos.x = camPos.x + (rnd01(rng) - 0.5f) * RAIN_AREA;
    r.pos.y = RAIN_HEIGHT + rnd01(rng) * 5.0f;
    r.pos.z = camPos.z + (rnd01(rng) - 0.5f) * RAIN_AREA;
}

// ── Spawn debris from destroyed position ─────────────────────────────
static void spawnDebris(const glm::vec3& pos, int count) {
    auto& rng   = app.rng;
    auto& rnd01 = app.rnd01;
    for (int i = 0; i < count && (int)app.debrisPieces.size() < MAX_DEBRIS; ++i) {
        Debris d;
        d.pos = pos + glm::vec3((rnd01(rng)-0.5f)*1.2f,
                                 rnd01(rng)*1.0f,
                                (rnd01(rng)-0.5f)*1.2f);
        d.vel = glm::vec3((rnd01(rng)-0.5f)*4.0f,
                           3.0f + rnd01(rng)*5.0f,
                          (rnd01(rng)-0.5f)*4.0f);
        d.rotAxis = glm::normalize(glm::vec3(rnd01(rng)-0.5f,
                                              rnd01(rng)-0.5f,
                                              rnd01(rng)-0.5f));
        d.rotAngle = rnd01(rng) * 6.28f;
        d.angVel   = (rnd01(rng)-0.5f) * 10.0f;
        d.life     = DEBRIS_LIFETIME * (0.5f + rnd01(rng)*0.5f);
        d.size     = 0.06f + rnd01(rng) * 0.14f;
        d.colorType = (int)(rnd01(rng) * 3.0f) % 3;
        app.debrisPieces.push_back(d);
    }
}

// Shared vertex layout for terrain-style meshes
struct SceneVert { glm::vec3 pos; glm::vec3 normal; glm::vec3 col; };

// (Re)build the terrain vertex grid centred on (centerX, centerZ) and upload
// it into the existing VBO. Called once at startup and again whenever the
// camera strays far from the current centre — the ground follows the player,
// making the world effectively infinite.
static void buildTerrainMesh(float centerX, float centerZ) {
    const int GN = TERRAIN_GRID + 1; // vertices per axis
    static std::vector<SceneVert> gv; // persistent to avoid realloc on rebuilds
    gv.resize((size_t)GN * GN);
    float step = (TERRAIN_EXTENT * 2.0f) / TERRAIN_GRID;

    for (int iz = 0; iz < GN; ++iz) {
        for (int ix = 0; ix < GN; ++ix) {
            float x = centerX - TERRAIN_EXTENT + ix * step;
            float z = centerZ - TERRAIN_EXTENT + iz * step;
            float y = getTerrainHeight(x, z);
            // Color based on height
            glm::vec3 col;
            if (y < WATER_LEVEL + 0.05f) {
                col = glm::vec3(0.55f, 0.50f, 0.38f); // sand/beach
            } else if (y < 2.0f) {
                col = glm::vec3(0.15f, 0.45f, 0.2f);  // grass
            } else if (y < 4.0f) {
                float t2 = (y - 2.0f) / 2.0f;
                col = glm::mix(glm::vec3(0.15f,0.45f,0.2f), glm::vec3(0.4f,0.35f,0.28f), t2); // grass→rock
            } else {
                float t2 = glm::clamp((y - 4.0f) / 2.0f, 0.0f, 1.0f);
                col = glm::mix(glm::vec3(0.4f,0.35f,0.28f), glm::vec3(0.85f,0.85f,0.9f), t2); // rock→snow
            }
            gv[iz * GN + ix] = {glm::vec3(x, y, z), glm::vec3(0,1,0), col};
        }
    }
    // Compute normals from adjacent heights
    for (int iz = 0; iz < GN; ++iz) {
        for (int ix = 0; ix < GN; ++ix) {
            float hL = (ix > 0)    ? gv[iz*GN + ix-1].pos.y : gv[iz*GN+ix].pos.y;
            float hR = (ix < GN-1) ? gv[iz*GN + ix+1].pos.y : gv[iz*GN+ix].pos.y;
            float hD = (iz > 0)    ? gv[(iz-1)*GN + ix].pos.y : gv[iz*GN+ix].pos.y;
            float hU = (iz < GN-1) ? gv[(iz+1)*GN + ix].pos.y : gv[iz*GN+ix].pos.y;
            gv[iz * GN + ix].normal = glm::normalize(glm::vec3(hL - hR, 2.0f * step, hD - hU));
        }
    }

    glBindBuffer(GL_ARRAY_BUFFER, app.groundVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
                    (GLsizeiptr)(gv.size() * sizeof(SceneVert)), gv.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    app.terrainCenter = glm::vec2(centerX, centerZ);
    buildWaterMesh(centerX, centerZ);
}

static const int WATER_GRID = 65;

static void buildWaterMesh(float centerX, float centerZ) {
    if (!app.waterVBO) return;
    static std::vector<SceneVert> wv;
    wv.resize((size_t)WATER_GRID * WATER_GRID);
    const float WE = TERRAIN_EXTENT;
    float wstep = (WE * 2.0f) / (WATER_GRID - 1);
    for (int iz = 0; iz < WATER_GRID; ++iz) {
        for (int ix = 0; ix < WATER_GRID; ++ix) {
            float lx = -WE + ix * wstep;
            float lz = -WE + iz * wstep;
            float wx = centerX + lx;
            float wz = centerZ + lz;
            float groundH = getTerrainHeight(wx, wz);
            float depth = glm::clamp((WATER_LEVEL - groundH) / 2.2f, 0.0f, 1.0f);
            wv[iz * WATER_GRID + ix] = {
                glm::vec3(lx, WATER_LEVEL, lz),
                glm::vec3(0.0f, 1.0f, 0.0f),
                glm::vec3(depth, 0.35f, 0.55f)
            };
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, app.waterVBO);
    glBufferSubData(GL_ARRAY_BUFFER, 0,
                    (GLsizeiptr)(wv.size() * sizeof(SceneVert)), wv.data());
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

// Pack (chunk coords, object category, per-chunk index) into a stable key.
// Categories: 0=house, 1=tree, 2=prop. 16-bit chunk coords cover ±655 km.
static uint64_t makeObjKey(int cx, int cz, int type, int idx) {
    return ((uint64_t)(uint16_t)(int16_t)cx << 48) |
           ((uint64_t)(uint16_t)(int16_t)cz << 32) |
           ((uint64_t)(uint32_t)type          << 16) |
           (uint64_t)(uint32_t)(idx & 0xFFFF);
}

// Realistic automotive & rural facade palettes
static glm::vec3 pickCarPaint(std::mt19937& rng) {
    static const glm::vec3 kPaints[8] = {
        {0.58f, 0.11f, 0.10f}, // crimson red
        {0.15f, 0.28f, 0.48f}, // steel blue
        {0.14f, 0.30f, 0.18f}, // forest green
        {0.82f, 0.80f, 0.74f}, // pearl cream
        {0.72f, 0.54f, 0.14f}, // ochre gold
        {0.24f, 0.26f, 0.29f}, // metallic charcoal
        {0.62f, 0.30f, 0.14f}, // burnt copper
        {0.54f, 0.58f, 0.62f}, // silver mist
    };
    return kPaints[rng() % 8];
}

static glm::vec3 pickFacadeTint(std::mt19937& rng) {
    static const glm::vec3 kTints[10] = {
        {1.00f, 0.96f, 0.89f}, // warm cream
        {0.94f, 0.80f, 0.60f}, // golden ochre plaster
        {0.78f, 0.86f, 0.78f}, // rural sage green
        {0.76f, 0.83f, 0.92f}, // Nordic slate blue
        {0.92f, 0.76f, 0.68f}, // warm terracotta wash
        {0.86f, 0.82f, 0.72f}, // weathered sandstone
        {0.88f, 0.78f, 0.76f}, // dusty rose stucco
        {0.80f, 0.84f, 0.80f}, // soft lichen gray
        {0.90f, 0.84f, 0.68f}, // pale mustard timber
        {0.95f, 0.94f, 0.90f}, // limewashed white
    };
    return kTints[rng() % 10];
}

// ── Generate objects for a chunk (deterministic by chunk coords) ─────
static void generateChunk(int cx, int cz) {
    ChunkKey key{cx, cz};
    if (app.loadedChunks.count(key)) return;
    app.loadedChunks.insert(key);

    // Deterministic seed from chunk coords — cast to uint32_t before multiply
    // so arithmetic wraps without undefined behaviour.
    uint32_t seed = ((uint32_t)cx * 73856093u) ^ ((uint32_t)cz * 19349663u) ^ (g_worldSeed * 2654435761u);
    std::mt19937 cRng(seed);
    std::uniform_real_distribution<float> r01(0.0f, 1.0f);

    float ox = cx * CHUNK_SIZE;
    float oz = cz * CHUNK_SIZE;

    // Keep track of house centers in this chunk so trees/props don't clip inside buildings
    std::vector<glm::vec2> houseSites;
    houseSites.reserve(HOUSES_PER_CHUNK);

    // Houses, barns, townhouses & occasional landmark silos / water towers
    for (int i = 0; i < HOUSES_PER_CHUNK; ++i) {
        float px = ox + r01(cRng) * CHUNK_SIZE;
        float pz = oz + r01(cRng) * CHUNK_SIZE;
        float variantRoll = r01(cRng);
        float scaleRoll   = r01(cRng);
        float sideSign    = (r01(cRng) < 0.5f) ? 1.0f : -1.0f;
        glm::vec3 facade  = pickFacadeTint(cRng);

        RoadSample road = sampleRoadNetwork(px, pz);
        // Never drop buildings onto asphalt — nudge gently onto the roadside lot!
        if (road.dist < 5.6f) {
            float push = (5.6f - road.dist) + 0.8f;
            float nx = road.isEW ? 0.0f : sideSign;
            float nz = road.isEW ? sideSign : 0.0f;
            px += nx * push;
            pz += nz * push;
            road = sampleRoadNetwork(px, pz);
        }

        float py = getTerrainHeight(px, pz);
        if (py < WATER_LEVEL + 0.25f) continue; // skip lakes/wetlands

        // Avoid overlapping a previously placed building in the same chunk
        bool overlap = false;
        for (const auto& hs : houseSites) {
            if (glm::length(glm::vec2(px, pz) - hs) < 5.2f) { overlap = true; break; }
        }
        if (overlap) continue;

        DestructibleHouse h;
        h.pos = glm::vec3(px, py - 0.14f, pz); // solid stone foundation embed on slopes
        h.health = 1.0f;
        h.destroyed = false;
        h.chunkX = cx;
        h.chunkZ = cz;
        h.genIdx = i;
        // Align neatly with the nearest county road (face toward/away from road)
        h.yaw = road.tangentYaw + (sideSign > 0.0f ? 0.0f : (float)M_PI);
        h.wallTint = facade;

        // Level-tailored architecture selection across all 8 distinct building archetypes
        const LevelSpec& lvl = getLevelSpec(app.wave.number);
        bool nearRoad = (road.dist < 13.5f);
        float subRoll = r01(cRng);
        if (i == 0 && (r01(cRng) < lvl.landmarkChance)) {
            int lmMod = std::abs(cx * 3 + cz * 5) % 5;
            if (lmMod == 0) {
                h.variant = 6; // Village Stone Church w/ Bell Tower & Spire
                h.scale = 1.56f;
            } else if (lvl.preferWaterTower ? (lmMod != 1) : (lmMod == 1)) {
                h.variant = 4; // Municipal Water Tower
                h.scale = 1.62f;
            } else {
                h.variant = 3; // Galvanized Grain Silo Complex
                h.scale = 1.60f;
            }
            h.wallTint = glm::vec3(1.0f);
            h.isLandmark = true;
        } else if (variantRoll < lvl.barnWeight) {
            h.variant = 1; // Red Timber Gambrel Barn
            h.scale = 1.48f + scaleRoll * 0.24f;
            h.wallTint = glm::vec3(1.0f);
        } else if (nearRoad && variantRoll < lvl.barnWeight + 0.12f) {
            h.variant = 7; // Roadside Gas Station / Country Store w/ Canopy
            h.scale = 1.42f + scaleRoll * 0.14f;
            h.wallTint = glm::vec3(1.0f);
        } else if (variantRoll < lvl.barnWeight + 0.12f + lvl.townWeight && nearRoad) {
            h.variant = 2; // Two-Story Brick + Siding Townhouse w/ Garage
            h.scale = 1.38f + scaleRoll * 0.20f;
        } else if (subRoll < 0.48f) {
            h.variant = 5; // Terracotta Brick Cottage w/ Hipped Clay-Tile Roof
            h.scale = 1.40f + scaleRoll * 0.24f;
            h.wallTint = glm::mix(glm::vec3(1.0f), facade, 0.30f);
        } else {
            h.variant = 0; // Clapboard Farmhouse w/ Veranda & Dormer
            h.scale = 1.42f + scaleRoll * 0.24f;
        }

        if (app.destroyedObjs.count(makeObjKey(cx, cz, 0, h.genIdx))) {
            h.destroyed = true; h.health = 0.0f;
        }
        houseSites.push_back(glm::vec2(px, pz));
        app.houses.push_back(h);
    }

    // Trees (organic groves of spruces & broadleaf oaks, kept clear of roads & buildings)
    for (int i = 0; i < TREES_PER_CHUNK; ++i) {
        float px = ox + r01(cRng) * CHUNK_SIZE;
        float pz = oz + r01(cRng) * CHUNK_SIZE;
        float varRoll = r01(cRng);
        float yawRoll = r01(cRng) * 6.28318f;
        float scRoll  = r01(cRng);
        float py = getTerrainHeight(px, pz);
        if (py < WATER_LEVEL + 0.14f) continue;

        RoadSample road = sampleRoadNetwork(px, pz);
        if (road.dist < 3.8f) continue; // keep road corridor clear

        bool tooCloseHouse = false;
        for (const auto& hs : houseSites) {
            if (glm::length(glm::vec2(px, pz) - hs) < 3.6f) { tooCloseHouse = true; break; }
        }
        if (tooCloseHouse) continue;

        ChunkTree t;
        t.pos = glm::vec3(px, py - 0.08f, pz);
        t.chunkX = cx;
        t.chunkZ = cz;
        t.health = 1.0f;
        t.destroyed = false;
        t.genIdx = i;
        // 5 distinct realistic tree species: Spruce(0), Oak(1), Silver Birch(2), Poplar(3), Autumn Maple(4)
        const LevelSpec& lvl = getLevelSpec(app.wave.number);
        float grove = getForestDensity(px, pz);
        float pineBias = (py > 2.2f) ? std::max(lvl.pineBias, 0.72f)
                                     : std::clamp(lvl.pineBias * 0.72f + 0.18f * grove, 0.14f, 0.78f);
        if (road.dist < 6.4f && varRoll < 0.42f) {
            t.variant = 3; // Tall roadside Poplar windbreak
        } else if (varRoll < pineBias) {
            t.variant = 0; // Nordic Spruce / Pine
        } else {
            float broadRoll = (varRoll - pineBias) / std::max(1.0f - pineBias, 0.01f);
            if (broadRoll < 0.40f)      t.variant = 1; // Broadleaf Oak
            else if (broadRoll < 0.68f) t.variant = 2; // Silver Birch
            else if (broadRoll < 0.84f) t.variant = 4; // Autumn Maple
            else                        t.variant = 3; // Columnar Poplar
        }
        t.yaw = yawRoll;
        t.scale = (1.68f + scRoll * 0.76f) * (0.88f + 0.28f * grove);
        if (app.destroyedObjs.count(makeObjKey(cx, cz, 1, t.genIdx))) {
            t.destroyed = true; t.health = 0.0f;
        }
        app.chunkTrees.push_back(t);
    }

    // Props: pasture/roadside fences, parked vehicles, utility power poles
    for (int i = 0; i < FENCES_PER_CHUNK; ++i) {
        float px = ox + r01(cRng) * CHUNK_SIZE;
        float pz = oz + r01(cRng) * CHUNK_SIZE;
        float yawJitter = (r01(cRng) - 0.5f) * 0.25f;
        float py = getTerrainHeight(px, pz);
        if (py < WATER_LEVEL + 0.15f) continue;
        RoadSample road = sampleRoadNetwork(px, pz);
        if (road.dist < 3.1f) continue;
        ChunkProp p;
        p.pos = glm::vec3(px, py - 0.04f, pz);
        p.chunkX = cx; p.chunkZ = cz;
        p.propType = 0; // post-and-rail wooden fence
        // Align fences cleanly parallel or perpendicular to nearby roads
        p.yaw = road.tangentYaw + ((i % 2 == 0) ? 0.0f : (float)M_PI * 0.5f) + yawJitter;
        p.genIdx = i;
        if (app.destroyedObjs.count(makeObjKey(cx, cz, 2, p.genIdx))) {
            p.destroyed = true; p.health = 0.0f;
        }
        app.chunkProps.push_back(p);
    }
    for (int i = 0; i < CARS_PER_CHUNK; ++i) {
        float px = ox + r01(cRng) * CHUNK_SIZE;
        float pz = oz + r01(cRng) * CHUNK_SIZE;
        float varRoll = r01(cRng);
        glm::vec3 paint = pickCarPaint(cRng);
        // Park beside a local house driveway if one exists in this chunk!
        if (!houseSites.empty()) {
            const glm::vec2& hs = houseSites[(size_t)i % houseSites.size()];
            px = hs.x + 2.8f * ((i % 2 == 0) ? 1.0f : -1.0f);
            pz = hs.y + 1.6f;
        }
        float py = getTerrainHeight(px, pz);
        if (py < WATER_LEVEL + 0.15f) continue;
        RoadSample road = sampleRoadNetwork(px, pz);
        ChunkProp p;
        p.pos = glm::vec3(px, py - 0.02f, pz);
        p.chunkX = cx; p.chunkZ = cz;
        p.propType = 1; // parked sedan / pickup / farm tractor / box truck
        int biome = sampleParcelBiome(px, pz);
        if (biome == 1 && varRoll > 0.55f) p.variant = 2; // Farm Tractor near wheat fields
        else if (varRoll < 0.42f) p.variant = 0;          // Contoured Sedan
        else if (varRoll < 0.78f) p.variant = 1;          // Pickup Truck
        else if (varRoll < 0.90f) p.variant = 2;          // Farm Tractor
        else                      p.variant = 3;          // Delivery Box Truck
        p.paintCol = paint;
        p.yaw = road.tangentYaw;
        p.genIdx = 100 + i;
        if (app.destroyedObjs.count(makeObjKey(cx, cz, 2, p.genIdx))) {
            p.destroyed = true; p.health = 0.0f;
        }
        app.chunkProps.push_back(p);
    }
    for (int i = 0; i < POLES_PER_CHUNK; ++i) {
        float px = ox + r01(cRng) * CHUNK_SIZE;
        float pz = oz + r01(cRng) * CHUNK_SIZE;
        RoadSample road = sampleRoadNetwork(px, pz);
        // Keep poles neatly along road edges instead of blocking lanes
        if (road.dist < 2.9f) {
            float push = 2.95f - road.dist;
            if (road.isEW) pz += push;
            else px += push;
            road = sampleRoadNetwork(px, pz);
        }
        float py = getTerrainHeight(px, pz);
        if (py < WATER_LEVEL + 0.12f) continue;
        ChunkProp p;
        p.pos = glm::vec3(px, py - 0.06f, pz);
        p.chunkX = cx; p.chunkZ = cz;
        p.propType = 2; // utility power pole with crossarms & transformer
        p.yaw = road.tangentYaw + (float)M_PI * 0.5f;
        p.genIdx = 200 + i;
        if (app.destroyedObjs.count(makeObjKey(cx, cz, 2, p.genIdx))) {
            p.destroyed = true; p.health = 0.0f;
        }
        app.chunkProps.push_back(p);
    }

    // Animals (cows + fluffy sheep grazing in open pastures)
    for (int i = 0; i < ANIMALS_PER_CHUNK; ++i) {
        float px = ox + r01(cRng) * CHUNK_SIZE;
        float pz = oz + r01(cRng) * CHUNK_SIZE;
        float py = getTerrainHeight(px, pz);
        float speciesRoll = r01(cRng);
        float yawRoll = r01(cRng) * 6.28318f;
        float timerRoll = r01(cRng);
        if (py < WATER_LEVEL + 0.15f) continue;
        if (sampleRoadNetwork(px, pz).dist < 3.2f) continue;
        ChunkAnimal a;
        a.pos = glm::vec3(px, py, pz);
        a.chunkX = cx; a.chunkZ = cz;
        a.genIdx = i;
        a.species = (speciesRoll < 0.52f) ? 0 : 1;
        a.yaw = yawRoll;
        a.wanderDir = glm::vec2(cosf(a.yaw), sinf(a.yaw));
        a.wanderTimer = 1.0f + timerRoll * 3.0f;
        if (app.destroyedObjs.count(makeObjKey(cx, cz, 3, a.genIdx))) {
            a.destroyed = true; a.health = 0.0f;
        }
        app.animals.push_back(a);
    }

    // Moving vehicles (sedans & pickups with realistic paint colors)
    for (int i = 0; i < VEHICLES_PER_CHUNK; ++i) {
        float px = ox + r01(cRng) * CHUNK_SIZE;
        float pz = oz + r01(cRng) * CHUNK_SIZE;
        float varRoll = r01(cRng);
        glm::vec3 paint = pickCarPaint(cRng);
        float angRoll = r01(cRng) * 6.28318f;
        float timerRoll = r01(cRng);
        float py = getTerrainHeight(px, pz);
        if (py < WATER_LEVEL + 0.2f) continue;
        ChunkVehicle v;
        v.pos = glm::vec3(px, py, pz);
        v.chunkX = cx; v.chunkZ = cz;
        v.genIdx = i;
        v.variant = (varRoll < 0.40f) ? 0 : (varRoll < 0.74f ? 1 : (varRoll < 0.88f ? 3 : 2));
        v.paintCol = paint;
        RoadSample road = sampleRoadNetwork(px, pz);
        float heading = (road.dist < 8.0f) ? road.tangentYaw : angRoll;
        v.dir = glm::vec2(cosf(heading), sinf(heading));
        v.yaw = atan2f(-v.dir.y, v.dir.x);
        v.turnTimer = 2.0f + timerRoll * 4.0f;
        if (app.destroyedObjs.count(makeObjKey(cx, cz, 4, v.genIdx))) {
            v.destroyed = true; v.health = 0.0f;
        }
        app.vehicles.push_back(v);
    }

    // Birds (spawn regardless of water — they fly)
    for (int i = 0; i < BIRDS_PER_CHUNK; ++i) {
        float px = ox + r01(cRng) * CHUNK_SIZE;
        float pz = oz + r01(cRng) * CHUNK_SIZE;
        ChunkBird b;
        b.pos = glm::vec3(px, getTerrainHeight(px, pz), pz); // y set each frame
        b.chunkX = cx; b.chunkZ = cz;
        b.genIdx = i;
        float a = r01(cRng) * 6.28318f;
        b.dir = glm::vec2(cosf(a), sinf(a));
        b.yaw = atan2f(-b.dir.y, b.dir.x);
        b.turnTimer = 2.0f + r01(cRng) * 4.0f;
        b.flapPhase = r01(cRng) * 6.28318f;
        b.baseHeight = BIRD_MIN_HEIGHT + r01(cRng) * (BIRD_MAX_HEIGHT - BIRD_MIN_HEIGHT);
        if (app.destroyedObjs.count(makeObjKey(cx, cz, 5, b.genIdx))) {
            b.destroyed = true; b.health = 0.0f;
        }
        app.birds.push_back(b);
    }
}

// ── Update loaded chunks around player position ──────────────────────
static void updateChunks(const glm::vec3& playerPos) {
    int pcx = (int)floorf(playerPos.x / CHUNK_SIZE);
    int pcz = (int)floorf(playerPos.z / CHUNK_SIZE);

    // Generate new chunks in radius
    for (int dx = -CHUNK_RADIUS; dx <= CHUNK_RADIUS; ++dx) {
        for (int dz = -CHUNK_RADIUS; dz <= CHUNK_RADIUS; ++dz) {
            generateChunk(pcx + dx, pcz + dz);
        }
    }

    // Remove chunks too far away
    int removeRadius = CHUNK_RADIUS + 2;
    auto chunkTooFar = [&](int cx, int cz) {
        return std::abs(cx - pcx) > removeRadius ||
               std::abs(cz - pcz) > removeRadius;
    };

    // Remove far houses (skip destroyed ones that had debris — keep debris alive)
    app.houses.erase(
        std::remove_if(app.houses.begin(), app.houses.end(),
            [&](const DestructibleHouse& h) {
                return chunkTooFar(h.chunkX, h.chunkZ);
            }),
        app.houses.end());

    // Remove far trees
    app.chunkTrees.erase(
        std::remove_if(app.chunkTrees.begin(), app.chunkTrees.end(),
            [&](const ChunkTree& t) {
                return chunkTooFar(t.chunkX, t.chunkZ);
            }),
        app.chunkTrees.end());

    // Remove far props
    app.chunkProps.erase(
        std::remove_if(app.chunkProps.begin(), app.chunkProps.end(),
            [&](const ChunkProp& p) {
                return chunkTooFar(p.chunkX, p.chunkZ);
            }),
        app.chunkProps.end());

    // Remove far animals
    app.animals.erase(
        std::remove_if(app.animals.begin(), app.animals.end(),
            [&](const ChunkAnimal& a) {
                return chunkTooFar(a.chunkX, a.chunkZ);
            }),
        app.animals.end());

    // Remove far vehicles
    app.vehicles.erase(
        std::remove_if(app.vehicles.begin(), app.vehicles.end(),
            [&](const ChunkVehicle& v) {
                return chunkTooFar(v.chunkX, v.chunkZ);
            }),
        app.vehicles.end());

    // Remove far birds
    app.birds.erase(
        std::remove_if(app.birds.begin(), app.birds.end(),
            [&](const ChunkBird& b) {
                return chunkTooFar(b.chunkX, b.chunkZ);
            }),
        app.birds.end());

    // Untrack removed chunks
    for (auto it = app.loadedChunks.begin(); it != app.loadedChunks.end(); ) {
        if (chunkTooFar(it->x, it->z))
            it = app.loadedChunks.erase(it);
        else
            ++it;
    }
}

// Real drawing-buffer size of the canvas / window.
// On Emscripten, GLFW caches the framebuffer size from glfwCreateWindow and
// does NOT track canvas resizes done from JavaScript, so glfwGetFramebufferSize
// keeps returning the initial 1280x720. Query the live canvas size instead —
// otherwise the game renders into a fixed corner of a larger canvas.
static void getFramebufferSize(GLFWwindow* window, int* w, int* h) {
#ifdef PLATFORM_EMSCRIPTEN
    if (emscripten_get_canvas_element_size("#canvas", w, h) == EMSCRIPTEN_RESULT_SUCCESS
            && *w > 0 && *h > 0)
        return;
    glfwGetFramebufferSize(window, w, h);
#else
    glfwGetFramebufferSize(window, w, h);
#endif
}

// ── GLFW callbacks ───────────────────────────────────────────────────
static void cursorPosCallback(GLFWwindow* window, double xpos, double ypos) {
    int w, h;
    glfwGetWindowSize(window, &w, &h);
    if (w <= 0 || h <= 0) return;
    g_mouseX =  (xpos / (double)w) * 2.0 - 1.0;
    g_mouseY = -((ypos / (double)h) * 2.0 - 1.0);
}

static void scrollCallback(GLFWwindow* /*window*/, double /*xoffset*/, double yoffset) {
    if (!std::isfinite(yoffset) || yoffset == 0.0) return;
    float step = (float)(-yoffset) * 0.1f;
    g_cameraZoom = std::clamp(g_cameraZoom + step, 0.55f, 2.2f);
    if (!g_cameraFollow && app.gamePhase != GamePhase::MENU) {
        float yawR = glm::radians(app.camera.yaw);
        float pitchR = glm::radians(app.camera.pitch);
        glm::vec3 dir(cosf(yawR) * cosf(pitchR), sinf(pitchR), sinf(yawR) * cosf(pitchR));
        app.camera.pos -= glm::normalize(dir) * (step * 8.0f);
    }
}



// ═════════════════════════════════════════════════════════════════════
// main_loop — called every frame by the browser (Emscripten) or by
//             the while-loop (desktop).
// ═════════════════════════════════════════════════════════════════════
static void main_loop() {
    auto& s = app;
    if (!s.window) return;

    // Skip physics/input updates while paused; glfwPollEvents keeps the
    // window responsive so the user can un-pause via button or keyboard.
    if (g_paused) {
        glfwPollEvents();
        return;
    }

#ifdef PLATFORM_EMSCRIPTEN
    {
        GLsync& slot = s.gpuSync[s.gpuSyncIdx];
        if (slot) {
            GLenum waitRes = glClientWaitSync(slot, 0, 0);
            bool done = (waitRes == GL_ALREADY_SIGNALED || waitRes == GL_CONDITION_SATISFIED);
            if (!done && (glfwGetTime() - s.gpuSyncTime[s.gpuSyncIdx]) < 0.45) {
                glFlush();
                return;
            }
            glDeleteSync(slot);
            slot = nullptr;
        }
    }
#endif

    // -- Timing --
    double nowT = glfwGetTime();
    float  dt   = (float)(nowT - s.lastT);
    s.lastT     = nowT;
    if (dt < 0.0f || dt > 4.0f) dt = 0.016f;
    else if (dt > 0.05f)        dt = 0.05f;

    s.gameTime += dt;
    float t = s.gameTime;

    // -- Update chunks around player --
    updateChunks(s.camera.pos);

    // -- Re-centre the terrain grid when the camera strays far from it --
    if (fabsf(s.camera.pos.x - s.terrainCenter.x) > TERRAIN_RECENTER_DIST ||
        fabsf(s.camera.pos.z - s.terrainCenter.y) > TERRAIN_RECENTER_DIST) {
        float cx = floorf(s.camera.pos.x / CHUNK_SIZE + 0.5f) * CHUNK_SIZE;
        float cz = floorf(s.camera.pos.z / CHUNK_SIZE + 0.5f) * CHUNK_SIZE;
        buildTerrainMesh(cx, cz);
    }

    // -- Atmosphere, Day/Night & Biome Progression --
    if (!s.timeAttack && s.gamePhase != GamePhase::MENU) {
        // Classic 10-level progression: smoothly morph lighting, storm weather & biome palette
        const LevelSpec& lvl = getLevelSpec(s.wave.number);
        float dayTarget = lvl.targetDayTime + 0.015f * sinf(t * 0.15f);
        float dDay = dayTarget - s.dayTime;
        if (dDay > 0.5f) dDay -= 1.0f;
        if (dDay < -0.5f) dDay += 1.0f;
        s.dayTime += dDay * std::min(1.0f, 0.55f * dt);
        if (s.dayTime > 1.0f) s.dayTime -= 1.0f;
        if (s.dayTime < 0.0f) s.dayTime += 1.0f;

        float wTarget = std::clamp(lvl.targetWeather + 0.06f * sinf(t * 0.23f), 0.15f, 1.0f);
        s.weatherIntensity += (wTarget - s.weatherIntensity) * std::min(1.0f, 0.55f * dt);
        s.biomeTint = glm::mix(s.biomeTint, lvl.biomeTint, std::min(1.0f, 0.75f * dt));
    } else {
        // Menu / Time Attack / Daily: continuous living day/night & storm cycle
        s.dayTime += DAY_CYCLE_SPEED * dt;
        if (s.dayTime > 1.0f) s.dayTime -= 1.0f;
        s.weatherTimer -= dt;
        if (s.weatherTimer <= 0.0f) {
            float r = s.rnd01(s.rng);
            s.weatherTarget = (r < 0.40f) ? (0.15f + s.rnd01(s.rng) * 0.22f)
                                          : (0.72f + s.rnd01(s.rng) * 0.28f);
            s.weatherTimer = 15.0f + s.rnd01(s.rng) * 20.0f;
        }
        s.weatherIntensity += (s.weatherTarget - s.weatherIntensity) * std::min(1.0f, 0.25f * dt);
        s.biomeTint = glm::mix(s.biomeTint, glm::vec3(1.0f, 1.0f, 1.0f), std::min(1.0f, 0.5f * dt));
    }

    // -- Tornado follows mouse via ground-plane raycast --
    // Now intersects terrain instead of y=0
    {
        int w, h;
        getFramebufferSize(s.window, &w, &h);
        float aspect = (w > 0 && h > 0) ? (float)w / (float)h : 1.0f;
        glm::mat4 proj = glm::perspective(glm::radians(45.0f), aspect, 0.1f, 200.0f);
        glm::mat4 view = s.camera.getView();
        glm::mat4 invVP = glm::inverse(proj * view);

        // NDC from mouse
        glm::vec4 nearNDC(g_mouseX, g_mouseY, -1.0f, 1.0f);
        glm::vec4 farNDC(g_mouseX, g_mouseY, 1.0f, 1.0f);
        glm::vec4 nearW = invVP * nearNDC; nearW /= nearW.w;
        glm::vec4 farW  = invVP * farNDC;  farW  /= farW.w;

        glm::vec3 rayO(nearW);
        glm::vec3 rayD = glm::normalize(glm::vec3(farW) - rayO);

        // March ray to find terrain intersection
        float bestT = -1.0f;
        for (float step = 0.5f; step < 150.0f; step += 0.5f) {
            glm::vec3 p = rayO + rayD * step;
            float th = getTerrainHeight(p.x, p.z);
            if (p.y <= th) {
                bestT = step;
                break;
            }
        }
        // Fallback: intersect y=0 plane
        if (bestT < 0.0f && fabsf(rayD.y) > 0.0001f) {
            float tHit = -rayO.y / rayD.y;
            if (tHit > 0.0f) bestT = tHit;
        }
        if (s.gamePhase == GamePhase::MENU) {
            // Attract mode: a lazy figure-eight in front of the camera
            float yawR = glm::radians(s.camera.yaw);
            glm::vec2 fwd(cosf(yawR), sinf(yawR));      // camera heading on XZ
            glm::vec2 rgt(-fwd.y, fwd.x);
            glm::vec2 c(s.camera.pos.x, s.camera.pos.z);
            glm::vec2 target = c + fwd * (16.0f + 4.0f * sinf(t * 0.21f))
                                 + rgt * (9.0f * sinf(t * 0.33f));
            s.tornadoPos = glm::mix(s.tornadoPos, target, 1.0f - expf(-1.5f * dt));
            s.hasTornadoTarget = false;
        } else if (bestT > 0.0f) {
            glm::vec3 hit = rayO + rayD * bestT;
            glm::vec2 target(hit.x, hit.z);
            s.tornadoTarget = target;
            s.hasTornadoTarget = true;
            s.tornadoPos = glm::mix(s.tornadoPos, target, 1.0f - expf(-6.0f * dt));
        }
    }

    // Audio is initialized from JS on the first user gesture (see
    // notify_user_gesture), not here — creating an AudioContext without a
    // gesture is blocked by browsers and spams the console.

    // ── Wave system logic ──
    if (s.gamePhase == GamePhase::WAVE_ANNOUNCE) {
        s.wave.announceTimer += dt;
        if (s.wave.announceTimer >= WAVE_ANNOUNCE_TIME) {
            s.gamePhase = GamePhase::PLAYING;
            s.wave.announceTimer = 0.0f;
        }
    }

    // ── Tornado decay (shrinks when idle) ──
    bool hasShield = false;
    bool timeFrozen = false;
    for (auto& ap : s.activePowerUps) {
        if (ap.type == PowerUpType::SHIELD) hasShield = true;
        if (ap.type == PowerUpType::FREEZE) timeFrozen = true;
    }

    if (s.gamePhase == GamePhase::PLAYING && !hasShield && !timeFrozen) {
        float timeSinceDestroy = t - s.lastDestroyTime;
        if (timeSinceDestroy > TORNADO_DECAY_GRACE) {
            s.tornadoScale -= TORNADO_DECAY_RATE * diffDecayMult() * dt;
            if (s.tornadoScale < TORNADO_MIN_SCALE) {
                s.tornadoScale = TORNADO_MIN_SCALE;
            }
        }
    }

    // ── Game over: tornado starved at minimum size for too long ──
    // (disabled in Time Attack — there the only end condition is the clock)
    if (s.gamePhase == GamePhase::PLAYING && !s.timeAttack) {
        if (s.tornadoScale <= TORNADO_MIN_SCALE + 0.001f && !hasShield && !timeFrozen)
            s.minScaleTimer += dt;
        else
            s.minScaleTimer = 0.0f;
        if (s.minScaleTimer >= GAMEOVER_FADE_TIME * diffFadeMult()) {
            s.gamePhase = GamePhase::GAME_OVER;
            s.victoryTimer = 0.0f;
            playGameOverSound();
            vibrate(120);
            notifyRunEnd(RUN_END_GAME_OVER);
        }
    }

    // ── Time Attack: countdown + EF ramp ──
    if (s.timeAttack && s.gamePhase == GamePhase::PLAYING) {
        s.timeAttackRemaining -= dt;
        float elapsed = TIME_ATTACK_SECONDS - s.timeAttackRemaining;
        s.wave.efScale = std::clamp((int)(elapsed / 30.0f), 0, 5);
        if (s.timeAttackRemaining <= 0.0f) {
            s.timeAttackRemaining = 0.0f;
            s.gamePhase = GamePhase::VICTORY;   // reuse the summary screen
            s.victoryTimer = 0.0f;
            playVictorySound();
            vibrate(60);
            notifyRunEnd(RUN_END_TIME_UP);
        }
    }

    // ── Update active power-ups ──
    float speedMult = 1.0f;
    float sizeMult  = 1.0f;
    bool hasMagnet = false;
    float scoreMult = 1.0f;
    for (auto it = s.activePowerUps.begin(); it != s.activePowerUps.end();) {
        it->remaining -= dt;
        if (it->remaining <= 0.0f) {
            it = s.activePowerUps.erase(it);
        } else {
            if (it->type == PowerUpType::SPEED_BOOST) speedMult = 1.8f;
            if (it->type == PowerUpType::SIZE_DOUBLE) sizeMult  = 2.0f;
            if (it->type == PowerUpType::MAGNET)      hasMagnet = true;
            if (it->type == PowerUpType::SCORE_2X)    scoreMult = 2.0f;
            ++it;
        }
    }
    // Difficulty scales destruction speed (speedMult only feeds damage rates)
    speedMult *= diffDamageMult();

    // ── Power-up spawning ──
    if (s.gamePhase == GamePhase::PLAYING) {
        s.powerUpSpawnTimer -= dt;
        if (s.powerUpSpawnTimer <= 0.0f && (int)s.powerUps.size() < MAX_POWERUPS) {
            // Easier difficulties hand out power-ups more often
            s.powerUpSpawnTimer = POWERUP_SPAWN_INTERVAL / diffPowerupMult();
            // Spawn near player but not too close
            float angle = s.rnd01(s.rng) * 6.28f;
            float dist  = 15.0f + s.rnd01(s.rng) * 25.0f;
            float px = s.camera.pos.x + cosf(angle) * dist;
            float pz = s.camera.pos.z + sinf(angle) * dist;
            float py = getTerrainHeight(px, pz);
            if (py > WATER_LEVEL) { // don't drop power-ups into lakes
                PowerUp pu;
                pu.pos = glm::vec3(px, py, pz);
                pu.type = (PowerUpType)((int)(s.rnd01(s.rng) * POWERUP_TYPE_COUNT) % POWERUP_TYPE_COUNT);
                pu.spawnTime = t;
                s.powerUps.push_back(pu);
            }
        }
    }

    // ── Power-up collection ──
    for (auto it = s.powerUps.begin(); it != s.powerUps.end();) {
        if (it->collected) { ++it; continue; }
        float camDist = glm::length(glm::vec2(it->pos.x - s.camera.pos.x,
                                              it->pos.z - s.camera.pos.z));
        if (t - it->spawnTime > POWERUP_LIFETIME || camDist > POWERUP_DESPAWN_DIST) {
            it = s.powerUps.erase(it);
            continue;
        }
        float dist = glm::length(glm::vec2(it->pos.x - s.tornadoPos.x,
                                            it->pos.z - s.tornadoPos.y));
        float collectR = POWERUP_COLLECT_RADIUS * s.tornadoScale;
        if (hasMagnet) collectR *= 3.0f;
        if (dist < collectR) {
            // Same type already active: refresh its timer instead of stacking
            bool refreshed = false;
            for (auto& ap : s.activePowerUps) {
                if (ap.type == it->type) {
                    ap.remaining = POWERUP_DURATION;
                    refreshed = true;
                    break;
                }
            }
            if (!refreshed) {
                ActivePowerUp ap;
                ap.type = it->type;
                ap.remaining = POWERUP_DURATION;
                s.activePowerUps.push_back(ap);
            }
            playPowerUpSound();
            vibrate(25);
            it = s.powerUps.erase(it);
        } else {
            // Magnet: pull power-ups toward tornado
            if (hasMagnet && dist < collectR * 2.0f) {
                glm::vec2 dir = glm::normalize(s.tornadoPos - glm::vec2(it->pos.x, it->pos.z));
                it->pos.x += dir.x * 8.0f * dt;
                it->pos.z += dir.y * 8.0f * dt;
                it->pos.y = getTerrainHeight(it->pos.x, it->pos.z);
            }
            ++it;
        }
    }

    // ── Update wind sound based on tornado size ──
    updateWindVolume(s.tornadoScale);

    // ── Combo timer decay ──
    if (s.comboTimer > 0.0f) {
        s.comboTimer -= dt;
        if (s.comboTimer <= 0.0f) {
            s.comboCount      = 0;
            s.comboMultiplier = 1.0f;
        }
    }

    // ── Destruction: damage houses near tornado ──
    float efMult = EF_RADIUS_MULT[std::clamp(s.wave.efScale, 0, 5)];
    float effectiveRadius = DESTRUCTION_RADIUS * s.tornadoScale * sizeMult * efMult;
    if (s.gamePhase == GamePhase::GAME_OVER || s.gamePhase == GamePhase::MENU)
        effectiveRadius = 0.0f; // dead tornado / attract mode

    bool destroyedSomething = false;
    float newPoints = 0.0f;
    for (auto& h : s.houses) {
        if (h.destroyed) continue;
        float dist = glm::length(glm::vec2(h.pos.x - s.tornadoPos.x,
                                            h.pos.z - s.tornadoPos.y));
        if (dist < effectiveRadius) {
            h.health -= DAMAGE_RATE * speedMult * dt;
            if (h.health <= 0.0f) {
                h.destroyed = true;
                s.destroyedObjs.insert(makeObjKey(h.chunkX, h.chunkZ, 0, h.genIdx));
                spawnDebris(h.pos, DEBRIS_PER_HOUSE);
                s.score.housesDestroyed++;
                s.score.totalDestroyed++;
                s.wave.destroyed++;
                destroyedSomething = true;
                newPoints += PTS_HOUSE;
                s.tornadoScale = std::min(s.tornadoScale + TORNADO_GROWTH_PER_OBJ, TORNADO_MAX_SCALE);
                if ((int)s.scorchMarks.size() >= MAX_SCORCH_MARKS)
                    s.scorchMarks.pop_front();
                s.scorchMarks.push_back({h.pos, 1.5f});
            }
        }
    }

    // ── Destruction: damage trees near tornado ──
    for (auto& tr : s.chunkTrees) {
        if (tr.destroyed) continue;
        float dist = glm::length(glm::vec2(tr.pos.x - s.tornadoPos.x,
                                            tr.pos.z - s.tornadoPos.y));
        if (dist < effectiveRadius) {
            tr.health -= DAMAGE_RATE * 1.5f * speedMult * dt;
            if (tr.health <= 0.0f) {
                tr.destroyed = true;
                s.destroyedObjs.insert(makeObjKey(tr.chunkX, tr.chunkZ, 1, tr.genIdx));
                spawnDebris(tr.pos, DEBRIS_PER_TREE);
                s.score.treesDestroyed++;
                s.score.totalDestroyed++;
                s.wave.destroyed++;
                destroyedSomething = true;
                newPoints += PTS_TREE;
                s.tornadoScale = std::min(s.tornadoScale + TORNADO_GROWTH_PER_OBJ * 0.5f, TORNADO_MAX_SCALE);
            }
        }
    }

    // ── Destruction: damage props near tornado ──
    for (auto& pr : s.chunkProps) {
        if (pr.destroyed) continue;
        float dist = glm::length(glm::vec2(pr.pos.x - s.tornadoPos.x,
                                            pr.pos.z - s.tornadoPos.y));
        if (dist < effectiveRadius) {
            float rate = (pr.propType == 1) ? DAMAGE_RATE * 0.8f : DAMAGE_RATE * 3.0f;
            pr.health -= rate * speedMult * dt;
            if (pr.health <= 0.0f) {
                pr.destroyed = true;
                s.destroyedObjs.insert(makeObjKey(pr.chunkX, pr.chunkZ, 2, pr.genIdx));
                int debrisCount = (pr.propType == 1) ? 25 : 8;
                spawnDebris(pr.pos, debrisCount);
                s.score.propsDestroyed++;
                s.score.totalDestroyed++;
                s.wave.destroyed++;
                destroyedSomething = true;
                int propPts = (pr.propType == 1) ? PTS_PARKED_CAR
                            : (pr.propType == 0 ? PTS_FENCE : PTS_POLE);
                newPoints += (float)propPts;
                s.tornadoScale = std::min(s.tornadoScale + TORNADO_GROWTH_PER_OBJ * 0.3f, TORNADO_MAX_SCALE);
            }
        }
    }

    // ── Animals: wander, flee from the tornado, get destroyed ──
    for (auto& an : s.animals) {
        if (an.destroyed) continue;
        glm::vec2 toTor(s.tornadoPos.x - an.pos.x, s.tornadoPos.y - an.pos.z);
        float torDist = glm::length(toTor);

        if (timeFrozen) an.speed = 0.0f;
        // Sheep are smaller, twitchier and flee a bit faster than cows
        float skittish = (an.species == 1) ? 1.25f : 1.0f;
        glm::vec2 moveDir;
        float moveSpeed;
        float panicR = ANIMAL_FLEE_RADIUS * s.tornadoScale * (an.species == 1 ? 1.2f : 1.0f);
        if (torDist < panicR && torDist > 0.01f) {
            moveDir = -toTor / torDist;                // run away from the tornado
            float panic = 1.0f - torDist / panicR;     // faster when it is closer
            moveSpeed = ANIMAL_FLEE_SPEED * skittish * (0.6f + 0.8f * panic);
        } else {
            an.wanderTimer -= dt;
            if (an.wanderTimer <= 0.0f) {
                float wa = s.rnd01(s.rng) * 6.28f;
                an.wanderDir = glm::vec2(cosf(wa), sinf(wa));
                an.wanderTimer = 2.0f + s.rnd01(s.rng) * 4.0f;
            }
            moveDir = an.wanderDir;
            moveSpeed = ANIMAL_WANDER_SPEED;
        }

        if (!timeFrozen) {
            float nx = an.pos.x + moveDir.x * moveSpeed * dt;
            float nz = an.pos.z + moveDir.y * moveSpeed * dt;
            float nh = getTerrainHeight(nx, nz);
            if (nh > WATER_LEVEL + 0.1f) {              // refuse to walk into water
                an.pos.x = nx; an.pos.z = nz; an.pos.y = nh;
                an.speed = moveSpeed;
                an.yaw = atan2f(-moveDir.y, moveDir.x);
            } else {
                an.wanderDir = -an.wanderDir;           // bounce off the shore
                an.speed = 0.0f;
            }
        }

        if (torDist < effectiveRadius) {
            an.health -= DAMAGE_RATE * 4.0f * speedMult * dt;
            if (an.health <= 0.0f) {
                an.destroyed = true;
                s.destroyedObjs.insert(makeObjKey(an.chunkX, an.chunkZ, 3, an.genIdx));
                spawnDebris(an.pos, 10);
                s.score.animalsDestroyed++;
                s.score.totalDestroyed++;
                s.wave.destroyed++;
                destroyedSomething = true;
                newPoints += (an.species == 1) ? PTS_SHEEP : PTS_COW;
                if (an.species == 1) playBaaSound(); else playMooSound();
                s.tornadoScale = std::min(s.tornadoScale + TORNADO_GROWTH_PER_OBJ * 0.3f, TORNADO_MAX_SCALE);
            }
        }
    }

    // ── Vehicles: follow roads, flee tornado, avoid water & camera lens ──
    for (auto& v : s.vehicles) {
        if (v.destroyed) continue;
        if (!timeFrozen) {
            v.turnTimer -= dt;
            // Flee away from approaching tornado
            glm::vec2 toTor(s.tornadoPos.x - v.pos.x, s.tornadoPos.y - v.pos.z);
            float torD = glm::length(toTor);
            // Smoothly steer clear of camera lens so cars never clip into the viewport
            glm::vec2 fromCam(v.pos.x - s.camera.pos.x, v.pos.z - s.camera.pos.z);
            float camD = glm::length(fromCam);
            if (camD < 5.0f && camD > 0.01f) {
                glm::vec2 avoid = fromCam / camD;
                v.dir = glm::normalize(v.dir + avoid * (4.5f * dt));
            } else if (torD < 16.0f * s.tornadoScale && torD > 0.1f) {
                glm::vec2 flee = -toTor / torD;
                v.dir = glm::normalize(v.dir + flee * (3.2f * dt));
            } else {
                RoadSample road = sampleRoadNetwork(v.pos.x, v.pos.z);
                if (road.dist < 5.5f) {
                    // Align smoothly with county road direction
                    glm::vec2 roadDir(cosf(road.tangentYaw), sinf(road.tangentYaw));
                    if (glm::dot(roadDir, v.dir) < 0.0f) roadDir = -roadDir;
                    v.dir = glm::normalize(glm::mix(v.dir, roadDir, std::min(1.0f, 2.2f * dt)));
                } else if (v.turnTimer <= 0.0f) {
                    float turn = (s.rnd01(s.rng) - 0.5f) * 1.4f;
                    float ca = cosf(turn), sa = sinf(turn);
                    v.dir = glm::vec2(v.dir.x * ca - v.dir.y * sa, v.dir.x * sa + v.dir.y * ca);
                    v.turnTimer = 2.0f + s.rnd01(s.rng) * 4.0f;
                }
            }
            float spd = (v.variant == 2) ? (VEHICLE_SPEED * 0.62f) : VEHICLE_SPEED;
            float nx = v.pos.x + v.dir.x * spd * dt;
            float nz = v.pos.z + v.dir.y * spd * dt;
            float nh = getTerrainHeight(nx, nz);
            if (nh > WATER_LEVEL + 0.15f) {
                v.pos.x = nx; v.pos.z = nz; v.pos.y = nh;
                v.yaw = atan2f(-v.dir.y, v.dir.x);
            } else {
                v.dir = -v.dir;
                v.turnTimer = 1.0f + s.rnd01(s.rng) * 2.0f;
            }
        }

        float vd = glm::length(glm::vec2(v.pos.x - s.tornadoPos.x, v.pos.z - s.tornadoPos.y));
        if (vd < effectiveRadius) {
            v.health -= DAMAGE_RATE * 2.5f * speedMult * dt;
            if (v.health <= 0.0f) {
                v.destroyed = true;
                s.destroyedObjs.insert(makeObjKey(v.chunkX, v.chunkZ, 4, v.genIdx));
                spawnDebris(v.pos, 30);
                s.score.vehiclesDestroyed++;
                s.score.totalDestroyed++;
                s.wave.destroyed++;
                destroyedSomething = true;
                newPoints += PTS_VEHICLE;
                playCarHornSound();
                s.tornadoScale = std::min(s.tornadoScale + TORNADO_GROWTH_PER_OBJ * 0.4f, TORNADO_MAX_SCALE);
            }
        }
    }

    // ── Birds: fly overhead, scatter from the tornado, get sucked in ──
    for (auto& b : s.birds) {
        if (b.destroyed) continue;
        glm::vec2 toTor(s.tornadoPos.x - b.pos.x, s.tornadoPos.y - b.pos.z);
        float torDist = glm::length(toTor);
        if (!timeFrozen) {
            b.flapPhase += dt * 12.0f;
            float scareR = 18.0f * s.tornadoScale;
            if (torDist < scareR && torDist > 0.01f) {
                // Steer away from the tornado
                glm::vec2 away = -toTor / torDist;
                b.dir = glm::normalize(b.dir + away * 2.0f * dt * 4.0f);
            } else {
                b.turnTimer -= dt;
                if (b.turnTimer <= 0.0f) {
                    float turn = (s.rnd01(s.rng) - 0.5f) * 1.2f;
                    float ca = cosf(turn), sa = sinf(turn);
                    b.dir = glm::vec2(b.dir.x * ca - b.dir.y * sa, b.dir.x * sa + b.dir.y * ca);
                    b.turnTimer = 2.0f + s.rnd01(s.rng) * 4.0f;
                }
            }
            b.pos.x += b.dir.x * BIRD_SPEED * dt;
            b.pos.z += b.dir.y * BIRD_SPEED * dt;
            // Cruise at baseHeight above terrain, gentle bobbing
            float targetY = getTerrainHeight(b.pos.x, b.pos.z) + b.baseHeight
                            + sinf(b.flapPhase * 0.25f) * 0.6f;
            b.pos.y += (targetY - b.pos.y) * std::min(1.0f, 3.0f * dt);
            b.yaw = atan2f(-b.dir.y, b.dir.x);
        }

        if (torDist < effectiveRadius * 1.3f) { // tall funnel reaches the birds
            b.health -= DAMAGE_RATE * 3.0f * speedMult * dt;
            if (b.health <= 0.0f) {
                b.destroyed = true;
                s.destroyedObjs.insert(makeObjKey(b.chunkX, b.chunkZ, 5, b.genIdx));
                spawnDebris(b.pos, 8);
                s.score.birdsDestroyed++;
                s.score.totalDestroyed++;
                s.wave.destroyed++;
                destroyedSomething = true;
                newPoints += PTS_BIRD;
                s.tornadoScale = std::min(s.tornadoScale + TORNADO_GROWTH_PER_OBJ * 0.25f, TORNADO_MAX_SCALE);
            }
        }
    }

    // ── Post-destruction: sounds, combo, scoring, wave check ──
    if (destroyedSomething) {
        s.lastDestroyTime = t;
        s.shakeAmp = std::min(s.shakeAmp + 0.05f + 0.03f * s.tornadoScale, 0.3f);
        // Short haptic tick, throttled so rapid destruction doesn't buzz nonstop
        if (t - s.lastHapticTime > 0.18f) { vibrate(12); s.lastHapticTime = t; }
        // Combo: increment, apply multiplier, reset timer
        s.comboCount++;
        playDestroySound(s.comboCount);
        s.comboTimer      = COMBO_WINDOW;
        s.comboMultiplier = 1.0f + std::min(s.comboCount / COMBO_STEP, COMBO_MAX_MULT - 1.0f);
        if (s.comboCount > s.maxCombo) s.maxCombo = s.comboCount;
        int awarded = (int)(newPoints * s.comboMultiplier * scoreMult);
        s.score.scorePoints += awarded;
        if (s.score.scorePoints > s.bestScore) s.bestScore = s.score.scorePoints;
        // Floating "+N" popup above the tornado
        if (s.scorePopups.size() < 24) {
            float py = getTerrainHeight(s.tornadoPos.x, s.tornadoPos.y) + 2.0f * s.tornadoScale;
            s.scorePopups.push_back({glm::vec3(s.tornadoPos.x, py, s.tornadoPos.y),
                                     awarded, 1.1f, 1.1f});
        }
    }

    // ── Update floating score popups (rise + fade) ──
    for (auto it = s.scorePopups.begin(); it != s.scorePopups.end();) {
        it->pos.y += 1.5f * dt;
        it->life  -= dt;
        if (it->life <= 0.0f) it = s.scorePopups.erase(it);
        else ++it;
    }

    // Wave completion check (Time Attack ignores waves entirely)
    if (s.gamePhase == GamePhase::PLAYING && !s.timeAttack &&
        s.wave.destroyed >= s.wave.target) {
        if (s.wave.number >= TOTAL_WAVES && !s.endlessMode) {
            s.gamePhase = GamePhase::VICTORY;
            s.victoryTimer = 0.0f;
            playVictorySound();
            vibrate(60);
            notifyRunEnd(RUN_END_VICTORY);
        } else {
            s.wave.number++;
            s.wave.target = WAVE_BASE_TARGET + (s.wave.number - 1) * WAVE_TARGET_STEP;
            s.wave.destroyed = 0;
            s.wave.announceTimer = 0.0f;
            s.wave.efScale = std::min(s.wave.number / 2, 5);
            s.gamePhase = GamePhase::WAVE_ANNOUNCE;
            // Celebratory supercell surge + fresh signature landmark ahead in the new sector!
            const LevelSpec& nextLvl = getLevelSpec(s.wave.number);
            s.lightning.intensity = std::max(s.lightning.intensity, 0.85f);
            s.shakeAmp = std::max(s.shakeAmp, 0.14f);
            spawnLevelLandmark(nextLvl);
            playWaveSound();
            vibrate(45);
        }
    }

    // ── Ground scorch: tornado leaves dark trail ──
    s.scorchTimer += dt;
    if (s.scorchTimer > 0.15f) {
        s.scorchTimer = 0.0f;
        if ((int)s.scorchMarks.size() >= MAX_SCORCH_MARKS)
            s.scorchMarks.pop_front();
        s.scorchMarks.push_back({glm::vec3(s.tornadoPos.x, 0.01f, s.tornadoPos.y),
                                  0.8f * s.tornadoScale});
    }

    // ── Tornado trail sampling ──
    s.trailSampleTimer += dt;
    if (s.trailSampleTimer >= 0.15f) {
        s.trailSampleTimer = 0.0f;
        s.tornadoTrail.push_back(s.tornadoPos);
        if ((int)s.tornadoTrail.size() > 40)
            s.tornadoTrail.pop_front();
    }

    // ── Debris physics ──
    for (auto it = s.debrisPieces.begin(); it != s.debrisPieces.end(); ) {
        Debris& d = *it;
        d.vel.y -= 9.8f * dt; // gravity
        // Vortex forces
        glm::vec3 toCenter = glm::vec3(s.tornadoPos.x, d.pos.y, s.tornadoPos.y) - d.pos;
        float dist = glm::length(glm::vec2(toCenter.x, toCenter.z));
        glm::vec3 tangent(-toCenter.z, 0, toCenter.x);
        if (dist > 0.01f) tangent /= dist;
        d.vel += tangent * 2.5f * dt;
        d.vel.y += 2.0f * dt;
        if (dist > 0.1f)
            d.vel += glm::normalize(glm::vec3(toCenter.x, 0, toCenter.z)) * 1.2f * dt;
        d.vel *= (1.0f - 1.2f * dt);
        d.pos += d.vel * dt;
        d.rotAngle += d.angVel * dt;
        // Ground bounce (terrain-aware)
        float groundH = getTerrainHeight(d.pos.x, d.pos.z);
        if (d.pos.y < groundH) {
            d.pos.y = groundH;
            d.vel.y = -d.vel.y * 0.3f;
            d.vel.x *= 0.7f; d.vel.z *= 0.7f;
            d.angVel *= 0.7f;
        }
        d.life -= dt;
        if (d.life <= 0.0f) { it = s.debrisPieces.erase(it); }
        else { ++it; }
    }

    // ── Lightning (only during stormy weather; spawns a real 3D jagged forked bolt!) ──
    auto spawnLightningBolt = [&](const glm::vec2& aroundXZ) {
        if (!s.boltVBO) return;
        float ang = s.rnd01(s.rng) * 6.2831853f;
        float dist = 9.0f + s.rnd01(s.rng) * 26.0f;
        float sx = aroundXZ.x + cosf(ang) * dist;
        float sz = aroundXZ.y + sinf(ang) * dist;
        float groundY = std::max(getTerrainHeight(sx, sz), WATER_LEVEL);
        float topY = 18.0f;

        std::vector<SceneVert> bv;
        bv.reserve(512);
        auto addSegmentQuad = [&](const glm::vec3& a, const glm::vec3& b, float halfW, const glm::vec3& col) {
            glm::vec3 d = b - a;
            float len = glm::length(d);
            if (len < 1e-4f) return;
            glm::vec3 dir = d / len;
            glm::vec3 toCam = glm::normalize(s.camera.pos - (a + b) * 0.5f);
            glm::vec3 side = glm::cross(dir, toCam);
            float sl = glm::length(side);
            side = (sl > 1e-4f) ? (side / sl * halfW) : glm::vec3(halfW, 0.0f, 0.0f);
            glm::vec3 n = toCam;
            SceneVert v0{a - side, n, col}, v1{a + side, n, col};
            SceneVert v2{b + side, n, col}, v3{b - side, n, col};
            bv.push_back(v0); bv.push_back(v1); bv.push_back(v2);
            bv.push_back(v0); bv.push_back(v2); bv.push_back(v3);
        };

        // Main jagged sky-to-ground trunk (14 segments) + 3 forked side branches
        glm::vec3 cur(sx + (s.rnd01(s.rng) - 0.5f) * 3.5f, topY, sz + (s.rnd01(s.rng) - 0.5f) * 3.5f);
        const int steps = 14;
        for (int i = 1; i <= steps; ++i) {
            float f = (float)i / (float)steps;
            glm::vec3 next(
                sx + (s.rnd01(s.rng) - 0.5f) * 3.0f * (1.0f - f * 0.85f),
                glm::mix(topY, groundY, f),
                sz + (s.rnd01(s.rng) - 0.5f) * 3.0f * (1.0f - f * 0.85f)
            );
            addSegmentQuad(cur, next, 0.14f * (1.0f - f * 0.35f), glm::vec3(1.8f, 2.0f, 2.6f));
            // Forked sub-branch off mid-altitude nodes
            if (i == 4 || i == 7 || i == 10) {
                glm::vec3 bCur = next;
                glm::vec3 bDir((s.rnd01(s.rng) - 0.5f) * 3.2f, -1.6f, (s.rnd01(s.rng) - 0.5f) * 3.2f);
                for (int k = 0; k < 4; ++k) {
                    glm::vec3 bNext = bCur + bDir * 0.68f + glm::vec3((s.rnd01(s.rng) - 0.5f) * 0.9f, -0.4f, (s.rnd01(s.rng) - 0.5f) * 0.9f);
                    addSegmentQuad(bCur, bNext, 0.065f * (1.0f - k * 0.2f), glm::vec3(1.1f, 1.4f, 2.2f));
                    bCur = bNext;
                }
            }
            cur = next;
        }
        s.boltVertCount = (GLsizei)bv.size();
        glBindBuffer(GL_ARRAY_BUFFER, s.boltVBO);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(bv.size() * sizeof(SceneVert)), bv.data(), GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    };

    s.lightning.nextFlash -= dt;
    if (s.lightning.nextFlash <= 0.0f) {
        if (s.weatherIntensity > 0.42f) {
            s.lightning.intensity = 0.78f + s.rnd01(s.rng) * 0.28f;
            spawnLightningBolt(s.tornadoPos);
            playThunderSound();
            s.shakeAmp = std::min(s.shakeAmp + 0.04f, 0.3f);
        }
        float stormScale = 1.0f / std::max(0.3f, s.weatherIntensity);
        s.lightning.nextFlash = (LIGHTNING_MIN_INTERVAL +
            s.rnd01(s.rng) * (LIGHTNING_MAX_INTERVAL - LIGHTNING_MIN_INTERVAL)) * stormScale;
    }
    s.lightning.intensity *= expf(-LIGHTNING_DECAY * dt);
    if (s.lightning.intensity < 0.01f) s.lightning.intensity = 0.0f;

    // ── Rain ──
    glm::vec2 windDir = glm::length(s.tornadoPos) > 0.01f
        ? glm::normalize(s.tornadoPos) * 0.3f
        : glm::vec2(0.1f, 0.0f);
    for (auto& r : s.rainDrops) {
        r.pos.y -= RAIN_SPEED * dt;
        r.pos.x += windDir.x * dt * 3.0f + (s.rnd01(s.rng) - 0.5f) * 0.02f;
        r.pos.z += windDir.y * dt * 3.0f;
        // Terrain rises up to ~7.5 — only pay the noise cost for low drops
        if (r.pos.y < 8.5f) {
            float floorY = std::max(getTerrainHeight(r.pos.x, r.pos.z), WATER_LEVEL);
            if (r.pos.y < floorY) respawnRain(r, s.camera.pos);
        }
    }

    // -- Camera: mouse-look (RMB) --
    if (glfwGetMouseButton(s.window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS) {
        double mx, my;
        glfwGetCursorPos(s.window, &mx, &my);
        if (!s.mouseLookActive) {
            s.mouseLookActive = true;
            s.lastMx = mx; s.lastMy = my;
        }
        double dx = mx - s.lastMx;
        double dy = s.lastMy - my;
        s.lastMx = mx; s.lastMy = my;
        s.camera.yaw   += (float)dx * s.camera.sensitivity;
        s.camera.pitch += (float)dy * s.camera.sensitivity;
        s.camera.pitch  = glm::clamp(s.camera.pitch, -89.0f, 89.0f);
    } else {
        s.mouseLookActive = false;
    }

    // Touch camera look (from virtual right-side drag on mobile)
    if (g_touchLookActive) {
        s.camera.yaw   += g_touchLookDX * s.camera.sensitivity;
        s.camera.pitch += g_touchLookDY * s.camera.sensitivity;
        s.camera.pitch  = glm::clamp(s.camera.pitch, -89.0f, 89.0f);
        g_touchLookDX = 0.0f;
        g_touchLookDY = 0.0f;
    }

    // -- Camera: WASD --
    glm::vec3 forward;
    forward.x = cosf(glm::radians(s.camera.yaw)) * cosf(glm::radians(s.camera.pitch));
    forward.y = sinf(glm::radians(s.camera.pitch));
    forward.z = sinf(glm::radians(s.camera.yaw)) * cosf(glm::radians(s.camera.pitch));
    forward = glm::normalize(forward);
    glm::vec3 right = glm::normalize(glm::cross(forward, glm::vec3(0,1,0)));
    auto key = [&](int a, int b) {
        return glfwGetKey(s.window, a) == GLFW_PRESS || glfwGetKey(s.window, b) == GLFW_PRESS;
    };
    if (key(GLFW_KEY_W, GLFW_KEY_UP))    s.camera.pos += forward * s.camera.speed * dt;
    if (key(GLFW_KEY_S, GLFW_KEY_DOWN))  s.camera.pos -= forward * s.camera.speed * dt;
    if (key(GLFW_KEY_A, GLFW_KEY_LEFT))  s.camera.pos -= right   * s.camera.speed * dt;
    if (key(GLFW_KEY_D, GLFW_KEY_RIGHT)) s.camera.pos += right   * s.camera.speed * dt;

    // Virtual joystick (mobile touch)
    if (fabsf(g_touchMoveX) > 0.05f || fabsf(g_touchMoveY) > 0.05f) {
        glm::vec3 fwd2d = glm::normalize(glm::vec3(forward.x, 0.0f, forward.z));
        glm::vec3 rgt2d = glm::normalize(glm::cross(fwd2d, glm::vec3(0,1,0)));
        s.camera.pos += fwd2d * g_touchMoveY * s.camera.speed * dt;
        s.camera.pos += rgt2d * g_touchMoveX * s.camera.speed * dt;
    }

    // Auto-follow camera: smoothly keeps the tornado within viewing range
    if (g_cameraFollow && (s.gamePhase == GamePhase::PLAYING || s.gamePhase == GamePhase::WAVE_ANNOUNCE)) {
        glm::vec2 camXZ(s.camera.pos.x, s.camera.pos.z);
        glm::vec2 toTor = s.tornadoPos - camXZ;
        float dist = glm::length(toTor);
        float minDist = 7.0f * g_cameraZoom;
        float maxDist = 17.5f * g_cameraZoom;
        if (dist > maxDist && dist > 0.01f) {
            glm::vec2 pull = (toTor / dist) * (dist - maxDist);
            s.camera.pos.x += pull.x * std::min(1.0f, 3.2f * dt);
            s.camera.pos.z += pull.y * std::min(1.0f, 3.2f * dt);
        } else if (dist < minDist && dist > 0.01f) {
            glm::vec2 push = (toTor / dist) * (minDist - dist);
            s.camera.pos.x -= push.x * std::min(1.0f, 2.2f * dt);
            s.camera.pos.z -= push.y * std::min(1.0f, 2.2f * dt);
        }
    }

    // Clamp camera above terrain (min 1.5 units above ground)
    float terrainAtCam = getTerrainHeight(s.camera.pos.x, s.camera.pos.z);
    float minCamY = terrainAtCam + 1.5f;
    if (minCamY < 0.5f) minCamY = 0.5f; // absolute minimum
    if (s.camera.pos.y < minCamY) s.camera.pos.y = minCamY;

    // -- Framebuffer / clear --
    int width, height;
    getFramebufferSize(s.window, &width, &height);
    if (width == 0 || height == 0) return;

    const float flash = s.lightning.intensity * (g_reducedMotion ? 0.25f : 1.0f);
    float aspect = (float)width / (float)height;
    float fovRad = glm::radians(45.0f);
    glm::mat4 proj = glm::perspective(fovRad, aspect, 0.1f, 220.0f);
    glm::mat4 view = s.camera.getView();

    // Camera shake: jitter in view space, decaying exponentially
    s.shakeAmp *= expf(-5.0f * dt);
    if (s.shakeAmp > 0.003f && !g_reducedMotion) {
        glm::vec3 jitter((s.rnd01(s.rng) - 0.5f) * s.shakeAmp,
                         (s.rnd01(s.rng) - 0.5f) * s.shakeAmp, 0.0f);
        view = glm::translate(glm::mat4(1.0f), jitter) * view;
    }

    // Extract camera basis vectors for the 3D sky raycaster
    glm::vec3 camRight(view[0][0], view[1][0], view[2][0]);
    glm::vec3 camUp(view[0][1], view[1][1], view[2][1]);
    glm::vec3 camForward(-view[0][2], -view[1][2], -view[2][2]);

    // -- Helper: compute normal matrix from model matrix (3x3 is 2.5x faster than 4x4) --
    auto normalMat3 = [](const glm::mat4& model) -> glm::mat3 {
        return glm::transpose(glm::inverse(glm::mat3(model)));
    };

    // ════════════════════════════════
    // SHADOW PASS (directional sun/moon depth map)
    // ════════════════════════════════
    glm::vec3 shadowFocus = glm::mix(s.camera.pos + glm::vec3(camForward.x, 0.0f, camForward.z) * 14.0f,
                                     glm::vec3(s.tornadoPos.x, 0.0f, s.tornadoPos.y), 0.45f);
    bool useShadows = (g_qualityLevel >= 1 && s.shadowMap.ready && s.shadowProgram != 0);
    glm::mat4 lightSpace(1.0f);
    // Fast frustum & shadow-bounds culling helpers (cuts ~65% wasted draw calls)
    auto inShadowRange = [&](const glm::vec3& pos) {
        float dx = pos.x - shadowFocus.x;
        float dz = pos.z - shadowFocus.z;
        return (dx * dx + dz * dz) < (40.0f * 40.0f);
    };
    auto inViewCone = [&](const glm::vec3& pos, float pad) {
        glm::vec3 d = pos - s.camera.pos;
        float fwd = glm::dot(d, camForward);
        if (fwd < -pad || fwd > 165.0f) return false;
        float dist2 = glm::dot(d, d);
        return dist2 < (165.0f * 165.0f);
    };

    // Shared helper: upload a batch of ObjInstance transforms & draw in ONE glDrawElementsInstanced call!
    auto drawBatch = [&](const SimpleModel& mdl, const std::vector<ObjInstance>& batch) {
        if (!mdl.vao || batch.empty()) return;
        glBindBuffer(GL_ARRAY_BUFFER, s.instVBO);
        if (batch.size() > s.instCapacity) {
            s.instCapacity = std::max(batch.size() * 2, (size_t)512);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(s.instCapacity * sizeof(ObjInstance)),
                         nullptr, GL_DYNAMIC_DRAW);
        }
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        (GLsizeiptr)(batch.size() * sizeof(ObjInstance)), batch.data());
        glBindVertexArray(mdl.vao);
        glDrawElementsInstanced(GL_TRIANGLES, mdl.indexCount, GL_UNSIGNED_INT,
                                nullptr, (GLsizei)batch.size());
    };

    // Reusable per-frame instance buckets (zero per-frame heap churn)
    static std::vector<ObjInstance> houseBatches[8];
    static std::vector<ObjInstance> treeBatches[5];
    static std::vector<ObjInstance> vehBatches[4];
    static std::vector<ObjInstance> fenceBatch, poleBatch, cowBatch, sheepBatch, birdBatch;

    if (useShadows) {
        lightSpace = s.shadowMap.computeLightSpace(shadowFocus, s.dayTime, 34.0f);
        glBindFramebuffer(GL_FRAMEBUFFER, s.shadowMap.fbo);
        glViewport(0, 0, s.shadowMap.size, s.shadowMap.size);
        glClear(GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        glEnable(GL_POLYGON_OFFSET_FILL);
        glPolygonOffset(1.8f, 3.0f);

        glUseProgram(s.shadowProgram);
        glUniformMatrix4fv(s.shu.lightSpace, 1, GL_FALSE, glm::value_ptr(lightSpace));
        glUniform1i(s.shu.instanced, 1);
        glUniform1i(s.shu.useCutout, 0);
        glUniform1f(s.shu.time, t);
        glUniform3f(s.shu.windSource, s.tornadoPos.x, 0.0f, s.tornadoPos.y);
        glUniform1f(s.shu.windBend, 0.0f);

        for (auto& b : houseBatches) b.clear();
        for (const auto& h : s.houses) {
            if (h.destroyed || !inShadowRange(h.pos)) continue;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), h.pos);
            m = glm::rotate(m, h.yaw, glm::vec3(0, 1, 0));
            m = glm::scale(m, glm::vec3(h.scale));
            houseBatches[std::clamp(h.variant, 0, 7)].push_back({m, glm::vec4(1.0f)});
        }
        for (int i = 0; i < 8; ++i) drawBatch(s.houseModels[i], houseBatches[i]);

        // Trees cast swaying bark + dappled alpha-cutout leaf shadows!
        for (auto& b : treeBatches) b.clear();
        for (const auto& ct : s.chunkTrees) {
            if (ct.destroyed || !inShadowRange(ct.pos)) continue;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), ct.pos);
            m = glm::rotate(m, ct.yaw, glm::vec3(0, 1, 0));
            m = glm::scale(m, glm::vec3(ct.scale));
            treeBatches[std::clamp(ct.variant, 0, 4)].push_back({m, glm::vec4(1.0f)});
        }
        glUniform1f(s.shu.windBend, 1.5f);
        for (int i = 0; i < 5; ++i) drawBatch(s.treeTrunks[i], treeBatches[i]);
        // Dappled leaf-card shadows
        glUniform1i(s.shu.useCutout, 1);
        glActiveTexture(GL_TEXTURE0);
        glUniform1i(s.shu.cutoutTex, 0);
        glBindTexture(GL_TEXTURE_2D, s.pineTex);
        drawBatch(s.treeCanopies[0], treeBatches[0]);
        glBindTexture(GL_TEXTURE_2D, s.leafTex);
        for (int i = 1; i < 5; ++i) drawBatch(s.treeCanopies[i], treeBatches[i]);
        glUniform1i(s.shu.useCutout, 0);
        glUniform1f(s.shu.windBend, 0.0f);

        // Props & vehicles cast shadows
        fenceBatch.clear(); poleBatch.clear();
        for (auto& b : vehBatches) b.clear();
        for (const auto& pr : s.chunkProps) {
            if (pr.destroyed || !inShadowRange(pr.pos)) continue;
            float sc = (pr.propType == 1) ? 0.92f : 1.0f;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), pr.pos);
            m = glm::rotate(m, pr.yaw, glm::vec3(0, 1, 0));
            m = glm::scale(m, glm::vec3(sc));
            if (pr.propType == 0) fenceBatch.push_back({m, glm::vec4(1.0f)});
            else if (pr.propType == 1) vehBatches[std::clamp(pr.variant, 0, 3)].push_back({m, glm::vec4(1.0f)});
            else poleBatch.push_back({m, glm::vec4(1.0f)});
        }
        for (const auto& v : s.vehicles) {
            if (v.destroyed || !inShadowRange(v.pos)) continue;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), v.pos);
            m = glm::rotate(m, v.yaw, glm::vec3(0, 1, 0));
            m = glm::scale(m, glm::vec3(0.95f));
            vehBatches[std::clamp(v.variant, 0, 3)].push_back({m, glm::vec4(1.0f)});
        }
        drawBatch(s.fence, fenceBatch);
        drawBatch(s.pole, poleBatch);
        for (int i = 0; i < 4; ++i) drawBatch(s.vehicleModels[i], vehBatches[i]);

        // Animals cast shadows
        cowBatch.clear(); sheepBatch.clear();
        for (const auto& an : s.animals) {
            if (an.destroyed || !inShadowRange(an.pos)) continue;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), an.pos);
            m = glm::rotate(m, an.yaw, glm::vec3(0, 1, 0));
            m = glm::scale(m, glm::vec3(an.species == 1 ? 0.82f : 0.95f));
            if (an.species == 1 && s.sheep.vao) sheepBatch.push_back({m, glm::vec4(1.0f)});
            else cowBatch.push_back({m, glm::vec4(1.0f)});
        }
        drawBatch(s.cow, cowBatch);
        drawBatch(s.sheep, sheepBatch);

        glDisable(GL_POLYGON_OFFSET_FILL);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // ════════════════════════════════
    // MAIN SHADER — opaque scene first (Early-Z skips ~60% of sky raycasting pixels)
    // ════════════════════════════════
    glUseProgram(s.program);
    auto& mu = s.mu;
    glUniformMatrix4fv(mu.proj, 1, GL_FALSE, glm::value_ptr(proj));
    glUniformMatrix4fv(mu.view, 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(mu.lightSpace, 1, GL_FALSE, glm::value_ptr(lightSpace));
    glUniform1i(mu.instanced, 0);
    glUniform1f(mu.time, t);
    glUniform3fv(mu.camPos, 1, glm::value_ptr(s.camera.pos));
    glUniform1f(mu.lightningFlash, flash);
    glUniform1f(mu.windBend, 0.0f);
    glUniform3f(mu.windSource, s.tornadoPos.x, 0.0f, s.tornadoPos.y);
    glUniform1f(mu.timeOfDay, s.dayTime);
    glUniform1f(mu.waterLevel, WATER_LEVEL);
    glUniform1f(mu.weather, s.weatherIntensity);
    glUniform1f(mu.efScale, (float)std::clamp(s.wave.efScale, 0, 5));
    glUniform2fv(mu.tornadoPos, 1, glm::value_ptr(s.tornadoPos));
    glUniform1f(mu.tornadoScale, s.tornadoScale);
    glUniform3fv(mu.biomeTint, 1, glm::value_ptr(s.biomeTint));
    glUniform2f(mu.roadOffset, (float)(g_worldSeed % 97u) * 0.5f, (float)((g_worldSeed / 97u) % 97u) * 0.5f);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, useShadows ? s.shadowMap.depthTex : 0);
    glUniform1i(mu.shadowMap, 1);
    glUniform1i(mu.shadowsEnabled, useShadows ? 1 : 0);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, s.sidingTex);
    glUniform1i(mu.texSiding, 2);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, s.roofTex);
    glUniform1i(mu.texRoof, 3);
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, s.metalTex);
    glUniform1i(mu.texMetal, 4);
    glActiveTexture(GL_TEXTURE0);

    // -- Terrain ground --
    {
        glm::mat4 model(1.0f);
        glm::mat3 nm = normalMat3(model);
        glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(model));
        glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(nm));
        glUniform1f(mu.enableSwirl, 0.0f);
        glUniform3f(mu.tint, 1.0f, 1.0f, 1.0f);
        glUniform1f(mu.opacity, 1.0f);
        glUniform1i(mu.objType, 3);
        glUniform1i(mu.hasAlbedo, 0);
        glBindVertexArray(s.groundVAO);
        glDrawElements(GL_TRIANGLES, s.terrainIndexCount, GL_UNSIGNED_INT, nullptr);
    }

    // ── Batched Hardware-Instanced 3D World Objects (8 buildings, 5 trees, 4 vehicles, props, livestock, birds) ──
    glUniform1i(mu.instanced, 1);

    // -- 8 Architectural Building Types (instanced!) --
    {
        glUniform1i(mu.objType, 1);
        glUniform1f(mu.enableSwirl, 0.0f);
        glUniform1f(mu.opacity, 1.0f);
        glUniform1i(mu.hasAlbedo, 1);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, s.brickTex);
        glUniform1i(mu.albedo, 0);

        for (auto& b : houseBatches) b.clear();
        for (auto& h : s.houses) {
            if (h.destroyed || !inViewCone(h.pos, 6.0f)) continue;
            glm::mat4 model = glm::translate(glm::mat4(1.0f), h.pos);
            float dmg = 1.0f - h.health;
            if (dmg > 0.001f) {
                float shake = dmg * 0.14f;
                model = glm::translate(model, glm::vec3(
                    (s.rnd01(s.rng) - 0.5f) * shake, dmg * 0.12f,
                    (s.rnd01(s.rng) - 0.5f) * shake));
                glm::vec2 toTor(s.tornadoPos.x - h.pos.x, s.tornadoPos.y - h.pos.z);
                float td = glm::length(toTor);
                if (td > 0.1f) {
                    glm::vec3 leanAxis = glm::normalize(glm::vec3(-toTor.y, 0.0f, toTor.x));
                    model = glm::rotate(model, dmg * 0.24f, leanAxis);
                }
            }
            model = glm::rotate(model, h.yaw, glm::vec3(0, 1, 0));
            model = glm::scale(model, glm::vec3(h.scale));
            glm::vec3 tint = h.wallTint * glm::vec3(1.0f, 1.0f - dmg * 0.28f, 1.0f - dmg * 0.36f);
            houseBatches[std::clamp(h.variant, 0, 7)].push_back({model, glm::vec4(tint, 1.0f)});
        }
        for (int i = 0; i < 8; ++i) drawBatch(s.houseModels[i], houseBatches[i]);
    }

    // -- 5 Botanical Tree Species (furrowed bark trunks + double-sided alpha-cutout leaf/needle cards!) --
    {
        for (auto& b : treeBatches) b.clear();
        for (auto& ct : s.chunkTrees) {
            if (ct.destroyed || !inViewCone(ct.pos, 5.5f)) continue;
            glm::mat4 model = glm::translate(glm::mat4(1.0f), ct.pos);
            float dmg = 1.0f - ct.health;
            if (dmg > 0.001f) {
                float shake = dmg * 0.25f;
                model = glm::translate(model, glm::vec3(
                    (s.rnd01(s.rng) - 0.5f) * shake, 0.0f,
                    (s.rnd01(s.rng) - 0.5f) * shake));
                glm::vec2 toTor(s.tornadoPos.x - ct.pos.x, s.tornadoPos.y - ct.pos.z);
                float td = glm::length(toTor);
                if (td > 0.1f) {
                    glm::vec3 leanAxis = glm::normalize(glm::vec3(-toTor.y, 0.0f, toTor.x));
                    model = glm::rotate(model, dmg * 0.42f, leanAxis);
                }
            }
            model = glm::rotate(model, ct.yaw, glm::vec3(0, 1, 0));
            model = glm::scale(model, glm::vec3(ct.scale));
            // Subtle per-tree hue/brightness variation so forests look deeply organic
            float shade = 0.86f + 0.26f * ((float)((ct.genIdx * 37) % 11) / 10.0f);
            treeBatches[std::clamp(ct.variant, 0, 4)].push_back({model, glm::vec4(shade, shade * 1.02f, shade * 0.96f, 1.0f)});
        }

        glUniform1f(mu.windBend, 1.5f);
        // Pass 1: Bark trunks & structural branches
        glUniform1i(mu.objType, 2);
        glUniform1i(mu.hasAlbedo, 0);
        for (int i = 0; i < 5; ++i) drawBatch(s.treeTrunks[i], treeBatches[i]);

        // Pass 2: Alpha-cutout needle/leaf cluster cards (double-sided, backlit SSS, fluttering in wind!)
        glDisable(GL_CULL_FACE);
        glUniform1i(mu.objType, 9);
        glUniform1i(mu.hasAlbedo, 1);
        glActiveTexture(GL_TEXTURE0);
        glUniform1i(mu.albedo, 0);
        glBindTexture(GL_TEXTURE_2D, s.pineTex);
        drawBatch(s.treeCanopies[0], treeBatches[0]);
        glBindTexture(GL_TEXTURE_2D, s.leafTex);
        for (int i = 1; i < 5; ++i) drawBatch(s.treeCanopies[i], treeBatches[i]);
        glUniform1f(mu.windBend, 0.0f);
    }

    // -- Props, Parked & Moving Vehicles (Sedan, Pickup, Farm Tractor, Box Truck), Livestock & Birds --
    {
        glUniform1i(mu.objType, 5);
        glUniform1f(mu.enableSwirl, 0.0f);
        glUniform1i(mu.hasAlbedo, 0);
        glUniform1f(mu.opacity, 1.0f);

        fenceBatch.clear(); poleBatch.clear();
        for (auto& b : vehBatches) b.clear();
        for (auto& pr : s.chunkProps) {
            if (pr.destroyed || !inViewCone(pr.pos, 4.0f)) continue;
            glm::mat4 model = glm::translate(glm::mat4(1.0f), pr.pos);
            model = glm::rotate(model, pr.yaw, glm::vec3(0, 1, 0));
            if (pr.health < 1.0f) {
                float shake = (1.0f - pr.health) * 0.16f;
                model = glm::translate(model, glm::vec3(
                    (s.rnd01(s.rng) - 0.5f) * shake, 0.0f,
                    (s.rnd01(s.rng) - 0.5f) * shake));
            }
            if (pr.propType == 0) {
                model = glm::scale(model, glm::vec3(1.05f));
                fenceBatch.push_back({model, glm::vec4(1.0f)});
            } else if (pr.propType == 1) {
                model = glm::scale(model, glm::vec3(0.92f));
                vehBatches[std::clamp(pr.variant, 0, 3)].push_back({model, glm::vec4(pr.paintCol, 1.0f)});
            } else {
                poleBatch.push_back({model, glm::vec4(1.0f)});
            }
        }
        for (const auto& v : s.vehicles) {
            if (v.destroyed || !inViewCone(v.pos, 4.0f)) continue;
            glm::mat4 model = glm::translate(glm::mat4(1.0f), v.pos);
            model = glm::rotate(model, v.yaw, glm::vec3(0, 1, 0));
            model = glm::scale(model, glm::vec3(0.95f));
            vehBatches[std::clamp(v.variant, 0, 3)].push_back({model, glm::vec4(v.paintCol, 1.0f)});
        }
        drawBatch(s.fence, fenceBatch);
        drawBatch(s.pole, poleBatch);
        for (int i = 0; i < 4; ++i) drawBatch(s.vehicleModels[i], vehBatches[i]);

        // Cows & Sheep
        cowBatch.clear(); sheepBatch.clear();
        for (const auto& an : s.animals) {
            if (an.destroyed || !inViewCone(an.pos, 3.0f)) continue;
            float bobSpeed = (an.species == 1) ? 11.0f : 9.0f;
            float bob = (an.speed > 0.1f)
                ? fabsf(sinf(t * bobSpeed + (float)an.genIdx * 2.1f)) * 0.055f : 0.0f;
            glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(an.pos.x, an.pos.y + bob, an.pos.z));
            model = glm::rotate(model, an.yaw, glm::vec3(0, 1, 0));
            model = glm::scale(model, glm::vec3(an.species == 1 ? 0.82f : 0.95f));
            if (an.species == 1 && s.sheep.vao) {
                sheepBatch.push_back({model, glm::vec4(1.0f, 1.0f, 0.98f, 1.0f)});
            } else {
                glm::vec3 tint = (an.genIdx % 2 == 0) ? glm::vec3(1.0f) : glm::vec3(0.76f, 0.56f, 0.42f);
                cowBatch.push_back({model, glm::vec4(tint, 1.0f)});
            }
        }
        drawBatch(s.cow, cowBatch);
        drawBatch(s.sheep, sheepBatch);

        // Birds
        birdBatch.clear();
        for (const auto& b : s.birds) {
            if (b.destroyed) continue;
            float flap = 0.5f + 0.5f * sinf(b.flapPhase);
            glm::mat4 model = glm::translate(glm::mat4(1.0f), b.pos);
            model = glm::rotate(model, b.yaw, glm::vec3(0, 1, 0));
            model = glm::scale(model, glm::vec3(0.9f, 0.6f + 0.7f * flap, 0.9f));
            glm::vec3 tint = (b.genIdx % 2 == 0) ? glm::vec3(0.20f, 0.20f, 0.24f) : glm::vec3(0.35f, 0.28f, 0.22f);
            birdBatch.push_back({model, glm::vec4(tint, 1.0f)});
        }
        drawBatch(s.bird, birdBatch);
    }

    // Return to standard single-object mode for translucent passes (water, power-ups, tornado, debris)
    glUniform1i(mu.instanced, 0);

    // ── Hardware-instanced 3D Ground Cover (boulders, hay bales & wind-swaying grass/wheat) ──
    if (s.coverProgram) {
        s.groundCover.update(s.camera.pos, g_qualityLevel, s.biomeTint);
        glUseProgram(s.coverProgram);
        glUniformMatrix4fv(s.cu.proj, 1, GL_FALSE, glm::value_ptr(proj));
        glUniformMatrix4fv(s.cu.view, 1, GL_FALSE, glm::value_ptr(view));
        glUniformMatrix4fv(s.cu.lightSpace, 1, GL_FALSE, glm::value_ptr(lightSpace));
        glUniform3fv(s.cu.camPos, 1, glm::value_ptr(s.camera.pos));
        glUniform1f(s.cu.time, t);
        glUniform2fv(s.cu.tornadoPos, 1, glm::value_ptr(s.tornadoPos));
        glUniform1f(s.cu.tornadoScale, s.tornadoScale);
        glUniform1f(s.cu.weather, s.weatherIntensity);
        glUniform1f(s.cu.efScale, (float)std::clamp(s.wave.efScale, 0, 5));
        glUniform1f(s.cu.timeOfDay, s.dayTime);
        glUniform1f(s.cu.lightningFlash, flash);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, useShadows ? s.shadowMap.depthTex : 0);
        glUniform1i(s.cu.shadowMap, 1);
        glUniform1i(s.cu.shadowsEnabled, useShadows ? 1 : 0);
        glActiveTexture(GL_TEXTURE0);

        // Solid rocks & hay bales (1 draw call each)
        glUniform1i(s.cu.useCutout, 0);
        glUniform1f(s.cu.windFactor, 0.0f);
        glUniform1f(s.cu.fadeNear, 42.0f);
        glUniform1f(s.cu.fadeFar, 58.0f);
        if (s.groundCover.rocks.instanceCount > 0) {
            glBindVertexArray(s.groundCover.rocks.vao);
            glDrawElementsInstanced(GL_TRIANGLES, s.groundCover.rocks.indexCount, GL_UNSIGNED_INT,
                                    nullptr, s.groundCover.rocks.instanceCount);
        }
        if (s.groundCover.bales.instanceCount > 0) {
            glBindVertexArray(s.groundCover.bales.vao);
            glDrawElementsInstanced(GL_TRIANGLES, s.groundCover.bales.indexCount, GL_UNSIGNED_INT,
                                    nullptr, s.groundCover.bales.instanceCount);
        }

        // Alpha-cutout wind-swaying 3D grass & golden wheat tufts (1 draw call, double-sided!)
        if (s.groundCover.grass.instanceCount > 0) {
            glDisable(GL_CULL_FACE);
            glUniform1i(s.cu.useCutout, 1);
            glUniform1f(s.cu.windFactor, 1.0f);
            float gNear = (g_qualityLevel == 0) ? 12.0f : (g_qualityLevel == 1 ? 18.0f : 23.0f);
            float gFar  = (g_qualityLevel == 0) ? 18.0f : (g_qualityLevel == 1 ? 26.0f : 33.0f);
            glUniform1f(s.cu.fadeNear, gNear);
            glUniform1f(s.cu.fadeFar, gFar);
            glBindTexture(GL_TEXTURE_2D, s.grassTex);
            glUniform1i(s.cu.albedo, 0);
            glBindVertexArray(s.groundCover.grass.vao);
            glDrawElementsInstanced(GL_TRIANGLES, s.groundCover.grass.indexCount, GL_UNSIGNED_INT,
                                    nullptr, s.groundCover.grass.instanceCount);
        }
        glBindVertexArray(0);
    }

    // ── 3D Supercell Sky & Overhead Mesocyclone Wall Cloud (Early-Z at depth 1.0) ──
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glUseProgram(s.skyProgram);
    glUniform1f(s.su.lightningFlash, flash);
    glUniform1f(s.su.time, t);
    glUniform1f(s.su.timeOfDay, s.dayTime);
    glUniform1f(s.su.weather, s.weatherIntensity);
    glUniform1f(s.su.efScale, (float)std::clamp(s.wave.efScale, 0, 5));
    glUniform3fv(s.su.camPos, 1, glm::value_ptr(s.camera.pos));
    glUniform3fv(s.su.camForward, 1, glm::value_ptr(camForward));
    glUniform3fv(s.su.camRight, 1, glm::value_ptr(camRight));
    glUniform3fv(s.su.camUp, 1, glm::value_ptr(camUp));
    glUniform1f(s.su.tanHalfFov, tanf(fovRad * 0.5f));
    glUniform1f(s.su.aspect, aspect);
    glUniform2fv(s.su.tornadoPos, 1, glm::value_ptr(s.tornadoPos));
    glUniform1f(s.su.tornadoScale, s.tornadoScale);
    glBindVertexArray(s.skyVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);

    // ── Translucent 3D passes (water, power-ups, scorch marks, tornado, fading debris, particles, rain) ──
    glUseProgram(s.program);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // -- Water plane (follows the terrain grid so it is also infinite) --
    {
        glm::mat4 model = glm::translate(glm::mat4(1.0f),
                              glm::vec3(s.terrainCenter.x, 0.0f, s.terrainCenter.y));
        glm::mat3 nm = normalMat3(model);
        glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(model));
        glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(nm));
        glUniform1f(mu.enableSwirl, 0.0f);
        glUniform3f(mu.tint, 1.0f, 1.0f, 1.0f);
        glUniform1f(mu.opacity, 0.65f);
        glUniform1i(mu.objType, 6);  // water type
        glUniform1i(mu.hasAlbedo, 0);
        glBindVertexArray(s.waterVAO);
        glDrawElements(GL_TRIANGLES, s.waterIndexCount, GL_UNSIGNED_INT, nullptr);
    }

    // -- Power-ups (floating glowing beacons) --
    if (!s.powerUps.empty() && s.debrisCube.vao) {
        glUniform1i(mu.objType, 8);
        glUniform1f(mu.enableSwirl, 0.0f);
        glUniform1i(mu.hasAlbedo, 0);
        glUniform1f(mu.opacity, 0.90f);
        glBindVertexArray(s.debrisCube.vao);

        for (const auto& pu : s.powerUps) {
            if (pu.collected) continue;
            // Per-type color
            glm::vec3 puColor(1.0f);
            switch (pu.type) {
                case PowerUpType::SPEED_BOOST: puColor = glm::vec3(0.2f, 1.0f, 0.3f); break; // green
                case PowerUpType::SIZE_DOUBLE: puColor = glm::vec3(1.0f, 0.3f, 0.8f); break; // pink
                case PowerUpType::MAGNET:      puColor = glm::vec3(0.3f, 0.5f, 1.0f); break; // blue
                case PowerUpType::SHIELD:      puColor = glm::vec3(1.0f, 0.9f, 0.2f); break; // gold
                case PowerUpType::SCORE_2X:    puColor = glm::vec3(1.0f, 0.55f, 0.0f); break; // orange
                case PowerUpType::FREEZE:      puColor = glm::vec3(0.5f, 0.9f, 1.0f); break; // ice cyan
            }
            float bob = sinf(t * POWERUP_BOB_SPEED + pu.spawnTime * 3.0f) * POWERUP_BOB_HEIGHT;
            float spin = t * 2.0f + pu.spawnTime;
            glm::mat4 model = glm::translate(glm::mat4(1.0f),
                                  glm::vec3(pu.pos.x, pu.pos.y + 0.8f + bob, pu.pos.z));
            model = glm::rotate(model, spin, glm::vec3(0, 1, 0));
            model = glm::scale(model, glm::vec3(0.35f));
            glm::mat3 nm = normalMat3(model);
            glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(model));
            glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(nm));
            // Pulse glow
            float pulse = 0.7f + 0.3f * sinf(t * 5.0f + pu.spawnTime);
            glUniform3f(mu.tint, puColor.x * pulse, puColor.y * pulse, puColor.z * pulse);
            glDrawElements(GL_TRIANGLES, s.debrisCube.indexCount, GL_UNSIGNED_INT, nullptr);
        }
        glUniform1f(mu.opacity, 1.0f);
    }

    // -- Ground steering target beacon & nearby Landmark base rings --
    if (s.groundRing.vao && s.gamePhase != GamePhase::MENU) {
        // Draw front faces only on tornado layers so back-wall rings never overlap/band!
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glDepthMask(GL_FALSE);
        glUniform1i(mu.objType, 8);
        glUniform1i(mu.hasAlbedo, 0);
        glUniform1f(mu.enableSwirl, 0.0f);
        glBindVertexArray(s.groundRing.vao);

        // Steering target cursor ring on terrain (crisp amber meteorological reticle)
        if (s.hasTornadoTarget) {
            float tx = s.tornadoTarget.x, tz = s.tornadoTarget.y;
            float ty = std::max(getTerrainHeight(tx, tz), WATER_LEVEL) + 0.10f;
            float pulse = 0.92f + 0.08f * sinf(t * 5.0f);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(tx, ty, tz));
            m = glm::scale(m, glm::vec3(1.15f * s.tornadoScale * pulse, 1.0f, 1.15f * s.tornadoScale * pulse));
            glm::mat3 nm = normalMat3(m);
            glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(m));
            glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(nm));
            glUniform3f(mu.tint, 0.95f, 0.68f, 0.18f);
            glUniform1f(mu.opacity, 0.42f);
            glDrawElements(GL_TRIANGLES, s.groundRing.indexCount, GL_UNSIGNED_INT, nullptr);
        }

        // Subtle golden pulse under intact nearby Landmarks (Silos & Water Towers)
        for (const auto& h : s.houses) {
            if (h.destroyed || !h.isLandmark || !inViewCone(h.pos, 6.0f)) continue;
            float lp = 0.95f + 0.07f * sinf(t * 3.4f + h.pos.x * 0.2f);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(h.pos.x, h.pos.y + 0.22f, h.pos.z));
            m = glm::scale(m, glm::vec3(2.3f * lp, 1.0f, 2.3f * lp));
            glm::mat3 nm = normalMat3(m);
            glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(m));
            glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(nm));
            glUniform3f(mu.tint, 1.0f, 0.78f, 0.24f);
            glUniform1f(mu.opacity, 0.30f);
            glDrawElements(GL_TRIANGLES, s.groundRing.indexCount, GL_UNSIGNED_INT, nullptr);
        }
        glDepthMask(GL_TRUE);
    }

    // -- Soft churned-earth tornado scars on ground --
    if (!s.scorchMarks.empty() && s.scorchVAO) {
        // Draw front faces only on tornado layers so back-wall rings never overlap/band!
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glDepthMask(GL_FALSE);
        glUniform1i(mu.objType, 7);
        glUniform1i(mu.hasAlbedo, 0);
        glUniform1f(mu.enableSwirl, 0.0f);
        glUniform3f(mu.tint, 1.0f, 1.0f, 1.0f);
        glUniform1f(mu.opacity, 0.85f);
        glBindVertexArray(s.scorchVAO);
        for (const auto& sm : s.scorchMarks) {
            float sx = sm.pos.x, sz = sm.pos.z;
            float sy = getTerrainHeight(sx, sz) + 0.06f;
            float hL = getTerrainHeight(sx - 0.6f, sz);
            float hR = getTerrainHeight(sx + 0.6f, sz);
            float hD = getTerrainHeight(sx, sz - 0.6f);
            float hU = getTerrainHeight(sx, sz + 0.6f);
            glm::vec3 up = glm::normalize(glm::vec3(hL - hR, 1.2f, hD - hU));
            glm::vec3 right = glm::normalize(glm::cross(glm::vec3(0.0f, 0.0f, 1.0f), up));
            glm::vec3 fwd = glm::cross(up, right);
            glm::mat4 align(1.0f);
            align[0] = glm::vec4(right * sm.radius, 0.0f);
            align[1] = glm::vec4(up, 0.0f);
            align[2] = glm::vec4(fwd * sm.radius, 0.0f);
            align[3] = glm::vec4(sx, sy, sz, 1.0f);
            glm::mat3 nm = normalMat3(align);
            glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(align));
            glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(nm));
            glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
        }
        glUniform1f(mu.opacity, 1.0f);
        glDepthMask(GL_TRUE);
    }

    // (The path is shown on the minimap and via ground scorch marks; no 3D
    //  ghost cones — they read as multiple tornadoes and confuse the motion.)

    // -- Multi-shape 3D debris pieces (timber planks, roof sheets & masonry chunks) --
    if (!s.debrisPieces.empty() && s.debrisModels[0].vao) {
        glUniform1i(mu.objType, 5);
        glUniform1f(mu.enableSwirl, 0.0f);
        glUniform1i(mu.hasAlbedo, 0);

        for (const auto& d : s.debrisPieces) {
            int dt = std::clamp(d.colorType, 0, 2);
            const SimpleModel& mdl = s.debrisModels[dt];
            glm::mat4 model = glm::translate(glm::mat4(1.0f), d.pos);
            model = glm::rotate(model, d.rotAngle, d.rotAxis);
            model = glm::scale(model, glm::vec3(d.size * 1.45f));
            glm::mat3 nm = normalMat3(model);
            glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(model));
            glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(nm));
            glUniform3f(mu.tint, 1.0f, 1.0f, 1.0f);
            float alpha = glm::clamp(d.life / 1.0f, 0.0f, 1.0f);
            glUniform1f(mu.opacity, alpha);
            glBindVertexArray(mdl.vao);
            glDrawElements(GL_TRIANGLES, mdl.indexCount, GL_UNSIGNED_INT, nullptr);
        }
    }

    // -- Volumetric Multi-Layer Tornado (inner core + outer condensation funnel + ground dust skirt) --
    {
        static const glm::vec3 SKIN_FUNNEL_LOW[5] = {
            {0.82f, 0.84f, 0.88f}, // 0: classic storm condensation vapor
            {1.15f, 0.52f, 0.16f}, // 1: firestorm
            {0.78f, 0.96f, 1.05f}, // 2: blizzard
            {0.86f, 0.44f, 1.10f}, // 3: plasma
            {1.08f, 0.88f, 0.36f}, // 4: solar gold
        };
        static const glm::vec3 SKIN_FUNNEL_HIGH[5] = {
            {0.46f, 0.49f, 0.54f},
            {0.85f, 0.22f, 0.06f},
            {0.34f, 0.64f, 0.94f},
            {0.48f, 0.18f, 0.84f},
            {0.84f, 0.56f, 0.14f},
        };
        int sk = std::clamp(g_tornadoSkin, 0, 4);
        float tornadoTerrainY = getTerrainHeight(s.tornadoPos.x, s.tornadoPos.y);
        glm::mat4 model = glm::translate(glm::mat4(1.0f),
                              glm::vec3(s.tornadoPos.x, tornadoTerrainY - 0.15f, s.tornadoPos.y));
        // Tall dramatic funnel column reaching cleanly up into the supercell wall cloud
        float hScale = std::max(s.tornadoScale, 0.92f);
        model = glm::scale(model, glm::vec3(s.tornadoScale, hScale, s.tornadoScale));
        glm::mat3 nm = normalMat3(model);

        float ef = std::clamp(s.wave.efScale, 0, 5) / 5.0f;
        glm::vec3 tornadoTint = glm::mix(SKIN_FUNNEL_LOW[sk], SKIN_FUNNEL_HIGH[sk], ef);

        // Draw front faces only on tornado layers so back-wall rings never overlap/band!
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glDepthMask(GL_FALSE);
        glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(model));
        glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(nm));
        glUniform1i(mu.hasAlbedo, 0);

        // Pass 1: Inner dense turbulent core (uObjType == 0 -> full vertical column, no skirt cutoff!)
        glUniform1i(mu.objType, 0);
        if (s.tornadoCoreVAO) {
            glUniform1f(mu.enableSwirl, 2.0f);
            glm::vec3 coreTint = tornadoTint * 0.56f;
            glUniform3fv(mu.tint, 1, glm::value_ptr(coreTint));
            glUniform1f(mu.opacity, 0.94f);
            glBindVertexArray(s.tornadoCoreVAO);
            glDrawElements(GL_TRIANGLES, s.tornadoCoreIndexCount, GL_UNSIGNED_INT, nullptr);
        }

        // Pass 2: Outer swirling condensation sheath + flared wall-cloud collar (uObjType == 0)
        glUniform1f(mu.enableSwirl, 1.0f);
        glUniform3fv(mu.tint, 1, glm::value_ptr(tornadoTint));
        glUniform1f(mu.opacity, 0.84f + 0.14f * ef);
        glBindVertexArray(s.tornadoVAO);
        glDrawElements(GL_TRIANGLES, s.tornadoIndexCount, GL_UNSIGNED_INT, nullptr);

        // Pass 2b: Orbiting multi-vortex suction sub-funnels on intense EF2–EF5 storms!
        int subCount = (s.wave.efScale >= 4) ? 3 : (s.wave.efScale >= 2 ? 2 : 0);
        if (subCount > 0 && s.tornadoCoreVAO) {
            glUniform1f(mu.enableSwirl, 2.0f);
            glUniform3fv(mu.tint, 1, glm::value_ptr(tornadoTint * 0.78f));
            glUniform1f(mu.opacity, 0.55f + 0.15f * ef);
            glBindVertexArray(s.tornadoCoreVAO);
            for (int sv = 0; sv < subCount; ++sv) {
                float orbA = t * (2.6f + 0.35f * sv) + (float)sv * (6.2831853f / subCount);
                float orbR = (1.15f + 0.35f * ef) * s.tornadoScale;
                glm::mat4 sm = glm::translate(glm::mat4(1.0f),
                    glm::vec3(s.tornadoPos.x + cosf(orbA) * orbR, tornadoTerrainY - 0.10f,
                              s.tornadoPos.y + sinf(orbA) * orbR));
                sm = glm::scale(sm, glm::vec3(s.tornadoScale * 0.38f, hScale * 0.88f, s.tornadoScale * 0.38f));
                glm::mat3 snm = normalMat3(sm);
                glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(sm));
                glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(snm));
                glDrawElements(GL_TRIANGLES, s.tornadoCoreIndexCount, GL_UNSIGNED_INT, nullptr);
            }
            glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(model));
            glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(nm));
        }

        // Pass 3: Wide churning ground debris / dust skirt (uObjType == 4 -> smooth bell-curve top fade!)
        if (s.tornadoDustVAO) {
            glUniform1i(mu.objType, 4);
            glUniform1f(mu.enableSwirl, 3.0f);
            glm::vec3 dustTint = glm::mix(glm::vec3(0.42f, 0.34f, 0.25f), tornadoTint, sk == 0 ? 0.20f : 0.65f);
            glUniform3fv(mu.tint, 1, glm::value_ptr(dustTint));
            glUniform1f(mu.opacity, 0.68f + 0.20f * ef);
            glBindVertexArray(s.tornadoDustVAO);
            glDrawElements(GL_TRIANGLES, s.tornadoDustIndexCount, GL_UNSIGNED_INT, nullptr);
        }
        glDisable(GL_CULL_FACE);

        // Pass 4: 3D Jagged Branching Lightning Bolt during active strikes!
        if (s.lightning.intensity > 0.14f && s.boltVAO && s.boltVertCount > 0) {
            glBlendFunc(GL_SRC_ALPHA, GL_ONE); // electric additive glow!
            glUniform1i(mu.objType, 8);
            glUniform1f(mu.enableSwirl, 0.0f);
            glm::mat4 id(1.0f);
            glm::mat3 id3(1.0f);
            glUniformMatrix4fv(mu.model, 1, GL_FALSE, glm::value_ptr(id));
            glUniformMatrix3fv(mu.normalMat, 1, GL_FALSE, glm::value_ptr(id3));
            // Realistic double-stroke flicker modulation
            float flicker = (0.65f + 0.35f * sinf(t * 75.0f)) * s.lightning.intensity;
            glUniform3f(mu.tint, 0.85f * flicker, 0.92f * flicker, 1.15f * flicker);
            glUniform1f(mu.opacity, glm::clamp(flicker * 1.1f, 0.0f, 1.0f));
            glBindVertexArray(s.boltVAO);
            glDrawArrays(GL_TRIANGLES, 0, s.boltVertCount);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }

        glUniform1f(mu.enableSwirl, 0.0f);
        glDepthMask(GL_TRUE);
    }

    // ════════════════════════════════
    // PARTICLES — update, upload, draw
    // ════════════════════════════════
    for (int i = 0; i < g_activeParticles; ++i) {
        Particle& p = s.particles[i];
        bool inner = (i < INNER_PARTICLES);

        glm::vec3 toCenter = glm::vec3(s.tornadoPos.x, p.pos.y, s.tornadoPos.y) - p.pos;
        float dist = glm::length(glm::vec2(toCenter.x, toCenter.z));
        glm::vec3 tangent = glm::vec3(-toCenter.z, 0.0f, toCenter.x);
        if (dist > 0.01f) tangent /= dist;

        float vortex = inner ? VORTEX_INNER : VORTEX_OUTER;
        float up     = inner ? UPLIFT_INNER : UPLIFT_OUTER;
        float pull   = inner ? PULL_INNER   : PULL_OUTER;

        p.vel += tangent * vortex * dt;
        p.vel.y += up * dt;
        if (dist > 0.1f)
            p.vel += glm::normalize(glm::vec3(toCenter.x, 0, toCenter.z)) * pull * dt;
        p.vel *= (1.0f - VEL_DAMPING * dt);
        p.pos += p.vel * dt;
        p.life -= dt;

        if (p.life <= 0.0f) {
            respawnParticle(p, inner);
            p.pos.x += s.tornadoPos.x;
            p.pos.z += s.tornadoPos.y;
        }
    }

    // Upload to GPU (vec3 pos + float life per particle) — persistent buffer
    {
        for (int i = 0; i < g_activeParticles; ++i) {
            s.particleBuf[i*4+0] = s.particles[i].pos.x;
            s.particleBuf[i*4+1] = s.particles[i].pos.y;
            s.particleBuf[i*4+2] = s.particles[i].pos.z;
            s.particleBuf[i*4+3] = s.particles[i].life;
        }
        glBindBuffer(GL_ARRAY_BUFFER, s.particleVBO);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        g_activeParticles * 4 * sizeof(float), s.particleBuf.data());
    }

    // Draw particles (perspective-attenuated volumetric dust/vapor puffs)
    float sunAngleNow = (s.dayTime - 0.25f) * 6.2831853f;
    float dayBrightNow = glm::smoothstep(-0.12f, 0.25f, sinf(sunAngleNow));

    glUseProgram(s.particleProgram);
    auto& pu = s.pu;
    glUniformMatrix4fv(pu.proj, 1, GL_FALSE, glm::value_ptr(proj));
    glUniformMatrix4fv(pu.view, 1, GL_FALSE, glm::value_ptr(view));
    glUniformMatrix4fv(pu.model, 1, GL_FALSE, glm::value_ptr(glm::mat4(1.0f)));
    glUniform1f(pu.dayBright, dayBrightNow);
    glUniform1f(pu.lightningFlash, flash);

#ifndef PLATFORM_EMSCRIPTEN
    glEnable(GL_PROGRAM_POINT_SIZE);
#endif

    glBindVertexArray(s.particleVAO);
    glDepthMask(GL_FALSE);

    int innerDraw = std::min(INNER_PARTICLES, g_activeParticles);
    int outerDraw = std::max(0, g_activeParticles - INNER_PARTICLES);

    // Debris darkens with EF scale so a violent tornado looks dirtier
    float efp = std::clamp(s.wave.efScale, 0, 5) / 5.0f;
    float efDark = 1.0f - 0.30f * efp;

    static const glm::vec3 SKIN_PARTICLE_INNER[5] = {
        {0.34f, 0.30f, 0.25f}, // 0: earthy swirling dust
        {0.75f, 0.24f, 0.06f}, // 1: fire embers
        {0.45f, 0.70f, 0.90f}, // 2: arctic frost
        {0.50f, 0.22f, 0.78f}, // 3: plasma
        {0.72f, 0.54f, 0.14f}, // 4: solar gold
    };
    static const glm::vec3 SKIN_PARTICLE_OUTER[5] = {
        {0.58f, 0.54f, 0.46f},
        {1.05f, 0.55f, 0.16f},
        {0.82f, 0.96f, 1.05f},
        {0.80f, 0.50f, 1.08f},
        {1.02f, 0.84f, 0.32f},
    };
    int sk = std::clamp(g_tornadoSkin, 0, 4);
    glm::vec3 inCol  = SKIN_PARTICLE_INNER[sk] * efDark;
    glm::vec3 outCol = SKIN_PARTICLE_OUTER[sk] * efDark;

    // inner (dense dark dust puffs)
    glUniform3fv(pu.color, 1, glm::value_ptr(inCol));
    glUniform1f(pu.pointScale, 1.6f * std::max(s.tornadoScale, 0.8f));
    if (innerDraw > 0) glDrawArrays(GL_POINTS, 0, innerDraw);

    // outer (billowing mist & lighter dirt clouds)
    glUniform3fv(pu.color, 1, glm::value_ptr(outCol));
    glUniform1f(pu.pointScale, 2.5f * std::max(s.tornadoScale, 0.8f));
    if (outerDraw > 0) glDrawArrays(GL_POINTS, INNER_PARTICLES, outerDraw);

    glBindVertexArray(0);

    // ════════════════════════════════
    // RAIN — upload + draw as wind-slanted streak lines
    // ════════════════════════════════
    int rainCap = (g_qualityLevel == 0) ? (MAX_RAIN / 3) : (g_qualityLevel == 1 ? (MAX_RAIN * 2 / 3) : MAX_RAIN);
    int rainDraw = (int)(rainCap * glm::clamp(s.weatherIntensity, 0.0f, 1.0f));
    if (!s.rainDrops.empty() && rainDraw > 0) {
        for (int i = 0; i < rainDraw; ++i) {
            const glm::vec3& rp = s.rainDrops[i].pos;
            glm::vec2 toTor(s.tornadoPos.x - rp.x, s.tornadoPos.y - rp.z);
            float td = glm::length(toTor);
            glm::vec2 slant = windDir * 0.45f;
            if (td > 0.2f && td < 28.0f) {
                glm::vec2 rdir = toTor / td;
                glm::vec2 tang(-rdir.y, rdir.x);
                slant += (rdir * 0.35f + tang * 0.55f) * (1.0f - td / 28.0f) * 0.55f;
            }
            float streakLen = 0.52f + 0.30f * s.weatherIntensity;
            int base = i * 8;
            // Top of rain streak (fades out cleanly)
            s.rainBuf[base + 0] = rp.x - slant.x;
            s.rainBuf[base + 1] = rp.y + streakLen;
            s.rainBuf[base + 2] = rp.z - slant.y;
            s.rainBuf[base + 3] = 0.0f;
            // Bottom of rain streak
            s.rainBuf[base + 4] = rp.x;
            s.rainBuf[base + 5] = rp.y;
            s.rainBuf[base + 6] = rp.z;
            s.rainBuf[base + 7] = 1.0f;
        }
        glBindBuffer(GL_ARRAY_BUFFER, s.rainVBO);
        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        (GLsizeiptr)(rainDraw * 8 * sizeof(float)), s.rainBuf.data());

        glUseProgram(s.rainProgram);
        glUniformMatrix4fv(s.ru.proj, 1, GL_FALSE, glm::value_ptr(proj));
        glUniformMatrix4fv(s.ru.view, 1, GL_FALSE, glm::value_ptr(view));
        glUniform1f(s.ru.dayBright, dayBrightNow);
        glUniform1f(s.ru.lightningFlash, flash);
        glBindVertexArray(s.rainVAO);
        glDrawArrays(GL_LINES, 0, rainDraw * 2);
        glBindVertexArray(0);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);

    // ════════════════════════════════
    // HUD — score, wave, power-ups, minimap, overlays (none in the menu)
    // ════════════════════════════════
    if (s.gamePhase != GamePhase::MENU) {
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        // All HUD elements are appended into one vertex buffer and drawn with
        // a single call at the end of this block (order = append order).
        auto& hb = s.hudBuf;
        hb.clear();
        auto pushVert = [&](float x, float y, float u, float v,
                            const glm::vec3& c, float a, float mode) {
            hb.insert(hb.end(), {x, y, u, v, c.x, c.y, c.z, a, mode});
        };

        // Append a text line: each char is a textured quad (font atlas mode)
        auto renderLine = [&](const char* text, float startX, float startY,
                              float charW, float charH, glm::vec3 color) {
            float cx = startX;
            int _rlCount = 0;
            for (const char* c = text; *c && _rlCount < 256; ++c, ++_rlCount) {
                int ch = (int)(unsigned char)*c;
                if (ch < 32 || ch > 126) ch = 32;
                int col = (ch - 32) % 16;
                int row = (ch - 32) / 16;
                float u0 = col / 16.0f, u1 = (col+1) / 16.0f;
                float v0 = row / 6.0f,  v1 = (row+1) / 6.0f;
                float x0 = cx, x1 = cx + charW;
                float y0 = startY, y1 = startY + charH;
                pushVert(x0,y0,u0,v1,color,1.0f,1.0f);
                pushVert(x1,y0,u1,v1,color,1.0f,1.0f);
                pushVert(x1,y1,u1,v0,color,1.0f,1.0f);
                pushVert(x0,y0,u0,v1,color,1.0f,1.0f);
                pushVert(x1,y1,u1,v0,color,1.0f,1.0f);
                pushVert(x0,y1,u0,v0,color,1.0f,1.0f);
                cx += charW;
            }
        };

        // Append a filled quad with explicit alpha (solid, no texture)
        auto renderQuadA = [&](float x0, float y0, float x1, float y1,
                                glm::vec3 color, float alpha) {
            pushVert(x0,y0,0,0,color,alpha,0.0f);
            pushVert(x1,y0,0,0,color,alpha,0.0f);
            pushVert(x1,y1,0,0,color,alpha,0.0f);
            pushVert(x0,y0,0,0,color,alpha,0.0f);
            pushVert(x1,y1,0,0,color,alpha,0.0f);
            pushVert(x0,y1,0,0,color,alpha,0.0f);
        };

        // Append a fully opaque filled quad
        auto renderQuad = [&](float x0, float y0, float x1, float y1, glm::vec3 color) {
            renderQuadA(x0, y0, x1, y1, color, 1.0f);
        };

        float cw = 0.022f, ch = 0.045f;
        float scw = cw * 0.8f, sch = ch * 0.8f;
        char buf[64];

        // ── Floating "+N" score popups (world → screen; always rendered in 3D space!) ──
        for (const auto& sp : s.scorePopups) {
            glm::vec4 clip = proj * view * glm::vec4(sp.pos, 1.0f);
            if (clip.w <= 0.05f) continue;                 // behind camera
            float nx = clip.x / clip.w, ny = clip.y / clip.w;
            if (nx < -1.1f || nx > 1.1f || ny < -1.1f || ny > 1.1f) continue;
            float a = glm::clamp(sp.life / sp.maxLife, 0.0f, 1.0f);
            snprintf(buf, sizeof(buf), "+%d", sp.points);
            float pcw = 0.02f, pch = 0.04f;
            float w = (float)strlen(buf) * pcw;
            renderLine(buf, nx - w * 0.5f, ny, pcw, pch,
                       glm::vec3(1.0f, 0.84f, 0.28f) * a);
        }

        // Legacy 5x7 OpenGL HUD (desktop always; web disables once HTML Storm HUD mounts)
        if (g_canvasHud) {

        // ── Top-left: score info ──
        snprintf(buf, sizeof(buf), tr(S_SCORE), s.score.scorePoints);
        renderLine(buf, -0.98f, 0.92f, cw, ch, glm::vec3(1.0f, 0.85f, 0.0f));

        snprintf(buf, sizeof(buf), tr(S_DESTROYED), s.score.totalDestroyed);
        renderLine(buf, -0.98f, 0.86f, scw, sch, glm::vec3(1.0f, 0.9f, 0.3f));

        snprintf(buf, sizeof(buf), tr(S_BREAKDOWN),
                 s.score.housesDestroyed, s.score.treesDestroyed, s.score.propsDestroyed);
        renderLine(buf, -0.98f, 0.81f, scw * 0.85f, sch * 0.85f, glm::vec3(0.8f, 0.8f, 0.8f));

        snprintf(buf, sizeof(buf), tr(S_TORNADO_SCALE), s.tornadoScale);
        renderLine(buf, -0.98f, 0.76f, scw * 0.85f, sch * 0.85f, glm::vec3(1.0f, 0.5f, 0.3f));

        // ── Combo multiplier display ──
        if (s.comboCount > 0) {
            float comboPulse = 0.7f + 0.3f * sinf(t * 8.0f);
            snprintf(buf, sizeof(buf), tr(S_COMBO), s.comboCount, s.comboMultiplier);
            renderLine(buf, -0.98f, 0.70f, scw * 0.85f, sch * 0.85f,
                       glm::vec3(1.0f, 0.4f, 0.1f) * comboPulse);
        }

        // ── Top-right: wave info / Time Attack clock ──
        if (s.timeAttack) {
            int secs = (int)ceilf(s.timeAttackRemaining);
            snprintf(buf, sizeof(buf), tr(S_TA_CLOCK), secs / 60, secs % 60, s.wave.efScale);
            // Red pulse in the final 10 seconds
            glm::vec3 clockCol = (secs <= 10)
                ? glm::vec3(1.0f, 0.3f, 0.2f) * (0.6f + 0.4f * sinf(t * 8.0f))
                : glm::vec3(0.5f, 0.9f, 1.0f);
            renderLine(buf, 0.52f, 0.92f, cw, ch, clockCol);

            // Time bar
            float frac = glm::clamp(s.timeAttackRemaining / TIME_ATTACK_SECONDS, 0.0f, 1.0f);
            float barX0 = 0.52f, barX1 = 0.96f, barY = 0.88f, barH = 0.02f;
            renderQuad(barX0, barY, barX1, barY + barH, glm::vec3(0.2f, 0.2f, 0.2f));
            renderQuad(barX0, barY, barX0 + (barX1 - barX0) * frac, barY + barH,
                       glm::vec3(1.0f, 0.7f, 0.2f));
        } else {
            if (s.endlessMode)
                snprintf(buf, sizeof(buf), tr(S_WAVE_ENDLESS),
                         s.wave.number, s.wave.efScale);
            else
                snprintf(buf, sizeof(buf), tr(S_WAVE_OF),
                         s.wave.number, TOTAL_WAVES, s.wave.efScale);
            renderLine(buf, 0.52f, 0.92f, cw, ch, glm::vec3(0.5f, 0.9f, 1.0f));

            // Wave progress bar
            float progress = (s.wave.target > 0) ?
                (float)s.wave.destroyed / (float)s.wave.target : 0.0f;
            progress = glm::clamp(progress, 0.0f, 1.0f);
            float barX0 = 0.52f, barX1 = 0.96f, barY = 0.88f, barH = 0.02f;
            renderQuad(barX0, barY, barX1, barY + barH, glm::vec3(0.2f, 0.2f, 0.2f));
            renderQuad(barX0, barY, barX0 + (barX1 - barX0) * progress, barY + barH,
                       glm::vec3(0.3f, 0.8f, 1.0f));

            snprintf(buf, sizeof(buf), "%d/%d", s.wave.destroyed, s.wave.target);
            renderLine(buf, 0.52f, 0.83f, scw * 0.8f, sch * 0.8f, glm::vec3(0.7f, 0.7f, 0.7f));
        }

        // ── Active power-ups (left side, below score) ──
        float puY = 0.63f;
        for (const auto& ap : s.activePowerUps) {
            const char* name = "";
            glm::vec3 puCol(1.0f);
            switch (ap.type) {
                case PowerUpType::SPEED_BOOST: name = tr(S_PU_SPEED); puCol = glm::vec3(0.2f, 1.0f, 0.3f); break;
                case PowerUpType::SIZE_DOUBLE: name = tr(S_PU_SIZE); puCol = glm::vec3(1.0f, 0.3f, 0.8f); break;
                case PowerUpType::MAGNET:      name = tr(S_PU_MAGNET); puCol = glm::vec3(0.3f, 0.5f, 1.0f); break;
                case PowerUpType::SHIELD:      name = tr(S_PU_SHIELD); puCol = glm::vec3(1.0f, 0.9f, 0.2f); break;
                case PowerUpType::SCORE_2X:    name = tr(S_PU_SCORE); puCol = glm::vec3(1.0f, 0.55f, 0.0f); break;
                case PowerUpType::FREEZE:      name = tr(S_PU_FREEZE); puCol = glm::vec3(0.5f, 0.9f, 1.0f); break;
            }
            snprintf(buf, sizeof(buf), "%s %.1fs", name, ap.remaining);
            // Flash when about to expire
            float alpha = (ap.remaining < 2.0f) ? (0.5f + 0.5f * sinf(t * 8.0f)) : 1.0f;
            renderLine(buf, -0.98f, puY, scw * 0.75f, sch * 0.75f,
                       puCol * alpha);
            puY -= 0.05f;
        }

        // ── Compass: tornado direction indicator (top-center) ──
        {
            // Camera forward/right vectors in world XZ
            float yawRad = glm::radians(s.camera.yaw);
            glm::vec2 camFwd( cosf(yawRad), sinf(yawRad));
            glm::vec2 camRight(-sinf(yawRad), cosf(yawRad));
            glm::vec2 toTornado = glm::vec2(s.tornadoPos.x - s.camera.pos.x,
                                            s.tornadoPos.y - s.camera.pos.z);
            float dist3d = glm::length(toTornado);
            float bearing = 0.0f;
            if (dist3d > 0.1f) {
                glm::vec2 dir = toTornado / dist3d;
                float fwdComp   = glm::dot(dir, camFwd);
                float rightComp = glm::dot(dir, camRight);
                bearing = atan2f(rightComp, fwdComp);
            }

            float cX = 0.0f, cY = 0.73f;
            float outerR = 0.07f;
            float dotS2 = 0.006f;

            // Circle outline (12 dots) — x compressed by aspect so it stays round
            for (int i = 0; i < 12; ++i) {
                float a = (float)i * (float)M_PI / 6.0f;
                float dx = outerR * sinf(a) / aspect, dy = outerR * cosf(a);
                renderQuadA(cX+dx-dotS2/aspect, cY+dy-dotS2, cX+dx+dotS2/aspect, cY+dy+dotS2,
                            glm::vec3(0.4f, 0.5f, 0.6f), 0.6f);
            }
            // Tornado indicator dot
            float iR = outerR * 0.8f;
            float idx = iR * sinf(bearing) / aspect, idy = iR * cosf(bearing);
            float bigS = 0.013f;
            renderQuad(cX+idx-bigS/aspect, cY+idy-bigS, cX+idx+bigS/aspect, cY+idy+bigS,
                       glm::vec3(1.0f, 0.4f, 0.1f));
            // Distance text
            snprintf(buf, sizeof(buf), "%.0fm", dist3d);
            float tw = (float)strlen(buf) * scw * 0.7f;
            renderLine(buf, cX - tw * 0.5f, cY - outerR - sch * 0.75f,
                       scw * 0.7f, sch * 0.7f, glm::vec3(0.9f, 0.7f, 0.5f));
        }

        // ── Minimap (bottom-right corner, square on screen) ──
        {
            float mmR  = MINIMAP_NDC_SIZE;         // half-height in NDC
            float mmRx = mmR / aspect;             // half-width, aspect-corrected
            float mmX  = 1.0f - 0.05f - mmRx;      // center X in NDC
            float mmY  = -0.72f;                   // center Y in NDC

            // Background
            renderQuad(mmX - mmRx, mmY - mmR, mmX + mmRx, mmY + mmR,
                       glm::vec3(0.05f, 0.08f, 0.05f));

            // Border
            float bw = 0.005f, bwx = 0.005f / aspect;
            renderQuad(mmX - mmRx - bwx, mmY - mmR - bw, mmX + mmRx + bwx, mmY - mmR,
                       glm::vec3(0.3f, 0.5f, 0.3f));
            renderQuad(mmX - mmRx - bwx, mmY + mmR, mmX + mmRx + bwx, mmY + mmR + bw,
                       glm::vec3(0.3f, 0.5f, 0.3f));
            renderQuad(mmX - mmRx - bwx, mmY - mmR, mmX - mmRx, mmY + mmR,
                       glm::vec3(0.3f, 0.5f, 0.3f));
            renderQuad(mmX + mmRx, mmY - mmR, mmX + mmRx + bwx, mmY + mmR,
                       glm::vec3(0.3f, 0.5f, 0.3f));

            // Convert world pos to minimap NDC
            auto worldToMM = [&](float wx, float wz) -> glm::vec2 {
                float dx = wx - s.camera.pos.x;
                float dz = wz - s.camera.pos.z;
                float mx = mmX + (dx / MINIMAP_RADIUS) * mmRx;
                float my = mmY - (dz / MINIMAP_RADIUS) * mmR;
                return glm::vec2(mx, my);
            };
            auto inMM = [&](glm::vec2 p) {
                return p.x > mmX - mmRx && p.x < mmX + mmRx &&
                       p.y > mmY - mmR && p.y < mmY + mmR;
            };
            // Square dot regardless of screen aspect
            auto renderDot = [&](glm::vec2 p, float hs, glm::vec3 color, float alphaV) {
                renderQuadA(p.x - hs / aspect, p.y - hs, p.x + hs / aspect, p.y + hs,
                            color, alphaV);
            };

            float dotS = 0.006f;

            // Houses (red dots)
            for (const auto& h : s.houses) {
                if (h.destroyed) continue;
                glm::vec2 p = worldToMM(h.pos.x, h.pos.z);
                if (inMM(p)) renderDot(p, dotS, glm::vec3(0.9f, 0.3f, 0.2f), 1.0f);
            }
            // Trees (green dots)
            for (const auto& tr : s.chunkTrees) {
                if (tr.destroyed) continue;
                glm::vec2 p = worldToMM(tr.pos.x, tr.pos.z);
                if (inMM(p)) renderDot(p, dotS*0.7f, glm::vec3(0.2f, 0.7f, 0.2f), 1.0f);
            }
            // Props (gray dots)
            for (const auto& pr : s.chunkProps) {
                if (pr.destroyed) continue;
                glm::vec2 p = worldToMM(pr.pos.x, pr.pos.z);
                if (inMM(p)) renderDot(p, dotS*0.5f, glm::vec3(0.5f, 0.5f, 0.5f), 1.0f);
            }
            // Animals (pinkish dots)
            for (const auto& an : s.animals) {
                if (an.destroyed) continue;
                glm::vec2 p = worldToMM(an.pos.x, an.pos.z);
                if (inMM(p)) renderDot(p, dotS*0.7f, glm::vec3(1.0f, 0.75f, 0.75f), 1.0f);
            }
            // Vehicles (blue dots)
            for (const auto& v : s.vehicles) {
                if (v.destroyed) continue;
                glm::vec2 p = worldToMM(v.pos.x, v.pos.z);
                if (inMM(p)) renderDot(p, dotS*0.7f, glm::vec3(0.3f, 0.55f, 1.0f), 1.0f);
            }
            // Birds (small pale dots)
            for (const auto& b : s.birds) {
                if (b.destroyed) continue;
                glm::vec2 p = worldToMM(b.pos.x, b.pos.z);
                if (inMM(p)) renderDot(p, dotS*0.45f, glm::vec3(0.85f, 0.85f, 0.9f), 1.0f);
            }
            // Power-ups (bright colored dots)
            for (const auto& pu : s.powerUps) {
                if (pu.collected) continue;
                glm::vec2 p = worldToMM(pu.pos.x, pu.pos.z);
                if (inMM(p)) renderDot(p, dotS, glm::vec3(1.0f, 1.0f, 0.0f), 1.0f);
            }
            // Tornado trail (faded gray dots)
            {
                int trailLen = (int)s.tornadoTrail.size();
                for (int ti = 0; ti < trailLen; ++ti) {
                    float age = (trailLen > 1) ? (float)(trailLen - 1 - ti) / (float)(trailLen - 1) : 0.0f;
                    float trailAlpha = (1.0f - age) * 0.45f;
                    if (trailAlpha < 0.05f) continue;
                    glm::vec2 p = worldToMM(s.tornadoTrail[ti].x, s.tornadoTrail[ti].y);
                    if (inMM(p)) renderDot(p, dotS*0.4f, glm::vec3(0.6f, 0.6f, 0.7f), trailAlpha);
                }
            }
            // Tornado (white cross)
            {
                glm::vec2 tp = worldToMM(s.tornadoPos.x, s.tornadoPos.y);
                float cs = dotS * 2.0f;
                if (inMM(tp)) {
                    renderQuad(tp.x-cs/aspect, tp.y-dotS*0.5f, tp.x+cs/aspect, tp.y+dotS*0.5f,
                               glm::vec3(1.0f, 1.0f, 1.0f));
                    renderQuad(tp.x-dotS*0.5f/aspect, tp.y-cs, tp.x+dotS*0.5f/aspect, tp.y+cs,
                               glm::vec3(1.0f, 1.0f, 1.0f));
                }
            }
            // Player (cyan dot at center)
            renderDot(glm::vec2(mmX, mmY), dotS, glm::vec3(0.0f, 1.0f, 1.0f), 1.0f);
        }

        // ── Tornado fading warning (game over countdown) ──
        if (s.gamePhase == GamePhase::PLAYING && s.minScaleTimer > 0.5f) {
            float remain = GAMEOVER_FADE_TIME * diffFadeMult() - s.minScaleTimer;
            float wPulse = 0.6f + 0.4f * sinf(t * 6.0f);
            snprintf(buf, sizeof(buf), tr(S_FADING), (int)ceilf(remain));
            float ww = (float)strlen(buf) * 0.028f;
            renderLine(buf, -ww * 0.5f, 0.55f, 0.028f, 0.056f,
                       glm::vec3(1.0f, 0.25f, 0.15f) * wPulse);
        }

        // ── Wave announcement overlay ──
        if (s.gamePhase == GamePhase::WAVE_ANNOUNCE) {
            float alpha = 1.0f;
            if (s.wave.announceTimer > WAVE_ANNOUNCE_TIME - 0.5f)
                alpha = (WAVE_ANNOUNCE_TIME - s.wave.announceTimer) * 2.0f;

            float bigCW = 0.05f, bigCH = 0.1f;
            if (s.timeAttack)
                snprintf(buf, sizeof(buf), "%s", tr(s.daily ? S_DAILY : S_TIME_ATTACK));
            else
                snprintf(buf, sizeof(buf), tr(S_WAVE_N), s.wave.number);
            float textW = (float)strlen(buf) * bigCW;
            renderLine(buf, -textW * 0.5f, 0.1f, bigCW, bigCH,
                       glm::vec3(0.5f, 0.9f, 1.0f) * alpha);

            float smCW = 0.025f, smCH = 0.05f;
            if (s.timeAttack) {
                const char* sub = tr(S_TA_SUBTITLE);
                float stW = (float)strlen(sub) * smCW;
                renderLine(sub, -stW * 0.5f, -0.02f, smCW, smCH,
                           glm::vec3(1.0f, 0.7f, 0.3f) * alpha);
            } else {
                // EF scale label
                static const glm::vec3 EF_COLORS[6] = {
                    {0.5f,0.9f,0.5f}, {0.8f,0.9f,0.3f}, {1.0f,0.8f,0.2f},
                    {1.0f,0.55f,0.1f}, {1.0f,0.25f,0.05f}, {1.0f,0.1f,0.1f}
                };
                const LevelSpec& lvl = getLevelSpec(s.wave.number);
                const char* secName = (g_lang == LANG_EN) ? lvl.asciiEn : lvl.asciiRo;
                float snW = (float)strlen(secName) * 0.024f;
                renderLine(secName, -snW * 0.5f, 0.04f, 0.024f, 0.048f,
                           glm::vec3(0.98f, 0.82f, 0.34f) * alpha);

                snprintf(buf, sizeof(buf), tr(S_EF), s.wave.efScale);
                float efW = (float)strlen(buf) * 0.030f;
                renderLine(buf, -efW * 0.5f, -0.02f, 0.030f, 0.060f,
                           EF_COLORS[std::clamp(s.wave.efScale, 0, 5)] * alpha);

                snprintf(buf, sizeof(buf), tr(S_DESTROY_N), s.wave.target);
                float stW = (float)strlen(buf) * smCW;
                renderLine(buf, -stW * 0.5f, -0.09f, smCW, smCH,
                           glm::vec3(0.85f, 0.85f, 0.85f) * alpha);
            }
        }
        } // end if (g_canvasHud)

        // Shared centered line + end-of-run stat breakdown
        auto centerLine = [&](const char* txt, float y, float cwv, float chv, glm::vec3 col) {
            float w = (float)strlen(txt) * cwv;
            renderLine(txt, -w * 0.5f, y, cwv, chv, col);
        };
        auto drawEndStats = [&](float y) {
            float cwv = 0.016f, chv = 0.032f;
            snprintf(buf, sizeof(buf), tr(S_END_LINE1),
                     s.score.housesDestroyed, s.score.treesDestroyed, s.score.propsDestroyed);
            centerLine(buf, y, cwv, chv, glm::vec3(0.8f, 0.8f, 0.85f));
            snprintf(buf, sizeof(buf), tr(S_END_LINE2),
                     s.score.animalsDestroyed, s.score.vehiclesDestroyed, s.score.birdsDestroyed);
            centerLine(buf, y - 0.045f, cwv, chv, glm::vec3(0.8f, 0.8f, 0.85f));
            int secs = (int)std::max(0.0f, t - s.runStartT);
            snprintf(buf, sizeof(buf), tr(S_END_LINE3),
                     s.maxCombo, secs / 60, secs % 60);
            centerLine(buf, y - 0.09f, cwv, chv, glm::vec3(1.0f, 0.6f, 0.3f));
        };

        // ── Victory screen (native only; the web page shows an HTML panel) ──
        if (s.gamePhase == GamePhase::VICTORY && !kWebUi) {
            s.victoryTimer += dt;

            renderQuadA(-0.64f, -0.50f, 0.64f, 0.52f,
                       glm::vec3(0.02f, 0.02f, 0.05f), 0.88f);

            float bigCW = 0.055f, bigCH = 0.11f;
            const char* victoryText = s.timeAttack ? tr(S_TIME_UP) : tr(S_VICTORY);
            float pulse = 0.7f + 0.3f * sinf(t * 3.0f);
            centerLine(victoryText, 0.34f, bigCW, bigCH, glm::vec3(1.0f, 0.85f, 0.0f) * pulse);

            float smCW = 0.02f, smCH = 0.04f;
            if (s.timeAttack) snprintf(buf, sizeof(buf), "%s", tr(s.daily ? S_DAILY : S_TA_3MIN));
            else snprintf(buf, sizeof(buf), tr(S_ALL_WAVES), TOTAL_WAVES);
            centerLine(buf, 0.26f, smCW * 0.85f, smCH * 0.85f, glm::vec3(0.7f, 0.9f, 1.0f));

            snprintf(buf, sizeof(buf), tr(S_SCORE), s.score.scorePoints);
            centerLine(buf, 0.18f, smCW, smCH, glm::vec3(1.0f, 0.9f, 0.2f));

            drawEndStats(0.10f);

            snprintf(buf, sizeof(buf), tr(S_MAX_AND_BEST),
                     s.tornadoScale, std::max(s.bestScore, getHighScore()));
            centerLine(buf, -0.07f, smCW * 0.8f, smCH * 0.8f, glm::vec3(1.0f, 0.7f, 0.3f));

            if (s.victoryTimer > 1.5f) {
                float blink = (sinf(t * 4.0f) > 0.0f) ? 1.0f : 0.3f;
                centerLine(tr(S_PRESS_C_R), -0.18f,
                           smCW * 0.72f, smCH * 0.72f, glm::vec3(0.5f, 0.9f, 0.9f) * blink);
                if (!s.timeAttack)
                    centerLine(tr(S_PRESS_E), -0.26f,
                               smCW * 0.72f, smCH * 0.72f, glm::vec3(0.9f, 0.6f, 1.0f) * blink);
            }
        }

        // ── Game over screen (native only) ──
        if (s.gamePhase == GamePhase::GAME_OVER && !kWebUi) {
            s.victoryTimer += dt;

            renderQuadA(-0.64f, -0.50f, 0.64f, 0.52f,
                        glm::vec3(0.06f, 0.02f, 0.02f), 0.88f);

            float bigCW = 0.055f, bigCH = 0.11f;
            centerLine(tr(S_GAME_OVER), 0.34f, bigCW, bigCH, glm::vec3(1.0f, 0.25f, 0.2f));

            float smCW = 0.02f, smCH = 0.04f;
            centerLine(tr(S_DISSIPATED), 0.26f, smCW * 0.85f, smCH * 0.85f,
                       glm::vec3(0.8f, 0.7f, 0.7f));

            snprintf(buf, sizeof(buf), tr(S_SCORE), s.score.scorePoints);
            centerLine(buf, 0.18f, smCW, smCH, glm::vec3(1.0f, 0.9f, 0.2f));

            drawEndStats(0.10f);

            snprintf(buf, sizeof(buf), tr(S_WAVE_REACHED),
                     s.wave.number, TOTAL_WAVES, std::max(s.bestScore, getHighScore()));
            centerLine(buf, -0.07f, smCW * 0.8f, smCH * 0.8f, glm::vec3(0.7f, 0.85f, 1.0f));

            if (s.victoryTimer > 1.5f) {
                float blink = (sinf(t * 4.0f) > 0.0f) ? 1.0f : 0.3f;
                centerLine(tr(S_PRESS_R), -0.18f, smCW, smCH,
                           glm::vec3(0.6f, 0.8f, 0.6f) * blink);
            }
        }

        // ── Time-freeze icy tint ──
        if (timeFrozen) {
            float pulse = 0.10f + 0.04f * sinf(t * 3.0f);
            renderQuadA(-1.0f, -1.0f, 1.0f, 1.0f, glm::vec3(0.5f, 0.8f, 1.0f), pulse);
        }

        // ── Lightning full-screen flash ──
        if (s.lightning.intensity > 0.01f) {
            float flashAlpha = flash * 0.28f;
            renderQuadA(-1.0f, -1.0f, 1.0f, 1.0f,
                        glm::vec3(0.9f, 0.95f, 1.0f), flashAlpha);
        }

        // ── Upload the whole HUD once and draw it in a single call ──
        if (!hb.empty()) {
            glUseProgram(s.hudProgram);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, s.fontTex);
            glUniform1i(s.hu.fontTex, 0);
            glBindVertexArray(s.hudVAO);
            glBindBuffer(GL_ARRAY_BUFFER, s.hudVBO);
            size_t bytes = hb.size() * sizeof(float);
            if (bytes > s.hudVBOCapacity) {
                s.hudVBOCapacity = bytes * 2;
                glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)s.hudVBOCapacity,
                             nullptr, GL_STREAM_DRAW);
            }
            glBufferSubData(GL_ARRAY_BUFFER, 0, (GLsizeiptr)bytes, hb.data());
            glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(hb.size() / 9));
            glBindVertexArray(0);
        }

        glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);
    }

#ifndef PLATFORM_EMSCRIPTEN
    // Desktop build: E = endless after victory, R = restart on the end screens,
    // SPACE = snap camera to tornado, V = toggle camera follow.
    // (The web page drives these from JavaScript and its own buttons.)
    if (glfwGetKey(s.window, GLFW_KEY_E) == GLFW_PRESS) continueEndless();
    if (glfwGetKey(s.window, GLFW_KEY_SPACE) == GLFW_PRESS) snapCameraToTornado();
    if ((s.gamePhase == GamePhase::VICTORY || s.gamePhase == GamePhase::GAME_OVER) &&
        glfwGetKey(s.window, GLFW_KEY_R) == GLFW_PRESS)
        resetRun(currentMode());
#endif

#ifndef PLATFORM_EMSCRIPTEN
    // -- FPS in the window title (desktop only: on the web it would overwrite
    //    document.title, and the page has its own FPS meter in Settings) --
    s.fpsFrames++;
    double nowF = glfwGetTime();
    if (nowF - s.fpsTimer >= 1.0) {
        int fps = (int)((double)s.fpsFrames / (nowF - s.fpsTimer));
        s.fpsFrames = 0;
        s.fpsTimer  = nowF;
        std::string title = std::string(g_lang == LANG_EN ? "Tornado 3D" : "Tornada 3D") +
                            " - FPS: " + std::to_string(fps);
        glfwSetWindowTitle(s.window, title.c_str());
    }
#endif

#ifndef PLATFORM_EMSCRIPTEN
    glfwSwapBuffers(s.window);
    glfwPollEvents();
#else
    s.gpuSync[s.gpuSyncIdx] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    s.gpuSyncTime[s.gpuSyncIdx] = glfwGetTime();
    s.gpuSyncIdx ^= 1;
    glFlush();
#endif
}

// ═════════════════════════════════════════════════════════════════════
// main() — one-time setup, then enter loop
// ═════════════════════════════════════════════════════════════════════
int main() {
#ifndef PLATFORM_EMSCRIPTEN
    // Desktop: HUD language from the locale (the web page calls set_language).
    static const char* const kLocaleVars[] = {"LC_ALL", "LC_MESSAGES", "LANG"};
    for (const char* var : kLocaleVars) {
        const char* v = std::getenv(var);
        if (v && *v) { g_lang = (std::strncmp(v, "ro", 2) == 0) ? LANG_RO : LANG_EN; break; }
    }
#endif
    if (!glfwInit()) { std::cerr << "glfwInit failed\n"; return -1; }

#ifdef PLATFORM_EMSCRIPTEN
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
#else
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#endif

    GLFWwindow* window = glfwCreateWindow(
        1280, 720, g_lang == LANG_EN ? "Tornado 3D" : "Tornada 3D", nullptr, nullptr);
    if (!window) { glfwTerminate(); return -1; }
    glfwMakeContextCurrent(window);
    glfwSetCursorPosCallback(window, cursorPosCallback);
    glfwSetScrollCallback(window, scrollCallback);
    app.window = window;

#ifndef PLATFORM_EMSCRIPTEN
    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::cerr << "Failed to init GLAD\n";
        return -1;
    }
#endif

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // ── Load & compile main shaders ──
    std::string vertSrc = loadFile("shaders/vertex.glsl");
    std::string fragSrc = loadFile("shaders/fragment.glsl");
    if (vertSrc.empty() || fragSrc.empty()) {
        vertSrc = loadFile("../shaders/vertex.glsl");
        fragSrc = loadFile("../shaders/fragment.glsl");
    }
    if (vertSrc.empty() || fragSrc.empty()) {
        std::cerr << "Couldn't load main shader files.\n"; return -1;
    }
    vertSrc = adaptShaderSource(vertSrc, false);
    fragSrc = adaptShaderSource(fragSrc, true);

    GLuint vs = compileShader(GL_VERTEX_SHADER,   vertSrc.c_str());
    GLuint fs = compileShader(GL_FRAGMENT_SHADER,  fragSrc.c_str());
    app.program = linkProgram(vs, fs);
    glDeleteShader(vs); glDeleteShader(fs);
    if (!app.program) { std::cerr << "Main shader program failed.\n"; return -1; }

    // ── Load & compile particle shaders ──
    std::string pvs = loadFile("shaders/particle_vertex.glsl");
    std::string pfs = loadFile("shaders/particle_fragment.glsl");
    if (pvs.empty() || pfs.empty()) {
        pvs = loadFile("../shaders/particle_vertex.glsl");
        pfs = loadFile("../shaders/particle_fragment.glsl");
    }
    pvs = adaptShaderSource(pvs, false);
    pfs = adaptShaderSource(pfs, true);

    GLuint pvsi = compileShader(GL_VERTEX_SHADER,   pvs.c_str());
    GLuint pfsi = compileShader(GL_FRAGMENT_SHADER,  pfs.c_str());
    app.particleProgram = linkProgram(pvsi, pfsi);
    glDeleteShader(pvsi); glDeleteShader(pfsi);
    if (!app.particleProgram) { std::cerr << "Particle shader program failed.\n"; return -1; }

    // ── Load & compile sky shaders ──
    {
        std::string svs = loadFile("shaders/sky_vertex.glsl");
        std::string sfs = loadFile("shaders/sky_fragment.glsl");
        if (svs.empty() || sfs.empty()) {
            svs = loadFile("../shaders/sky_vertex.glsl");
            sfs = loadFile("../shaders/sky_fragment.glsl");
        }
        svs = adaptShaderSource(svs, false);
        sfs = adaptShaderSource(sfs, true);
        GLuint sv = compileShader(GL_VERTEX_SHADER, svs.c_str());
        GLuint sf = compileShader(GL_FRAGMENT_SHADER, sfs.c_str());
        app.skyProgram = linkProgram(sv, sf);
        glDeleteShader(sv); glDeleteShader(sf);
        if (!app.skyProgram) { std::cerr << "Sky shader program failed.\n"; return -1; }
    }

    // ── Load & compile rain shaders ──
    {
        std::string rvs = loadFile("shaders/rain_vertex.glsl");
        std::string rfs = loadFile("shaders/rain_fragment.glsl");
        if (rvs.empty() || rfs.empty()) {
            rvs = loadFile("../shaders/rain_vertex.glsl");
            rfs = loadFile("../shaders/rain_fragment.glsl");
        }
        rvs = adaptShaderSource(rvs, false);
        rfs = adaptShaderSource(rfs, true);
        GLuint rv = compileShader(GL_VERTEX_SHADER, rvs.c_str());
        GLuint rf = compileShader(GL_FRAGMENT_SHADER, rfs.c_str());
        app.rainProgram = linkProgram(rv, rf);
        glDeleteShader(rv); glDeleteShader(rf);
        if (!app.rainProgram) { std::cerr << "Rain shader program failed.\n"; return -1; }
    }

    // ── Load & compile HUD shaders ──
    {
        std::string hvs = loadFile("shaders/hud_vertex.glsl");
        std::string hfs = loadFile("shaders/hud_fragment.glsl");
        if (hvs.empty() || hfs.empty()) {
            hvs = loadFile("../shaders/hud_vertex.glsl");
            hfs = loadFile("../shaders/hud_fragment.glsl");
        }
        hvs = adaptShaderSource(hvs, false);
        hfs = adaptShaderSource(hfs, true);
        GLuint hv = compileShader(GL_VERTEX_SHADER, hvs.c_str());
        GLuint hf = compileShader(GL_FRAGMENT_SHADER, hfs.c_str());
        app.hudProgram = linkProgram(hv, hf);
        glDeleteShader(hv); glDeleteShader(hf);
        if (!app.hudProgram) { std::cerr << "HUD shader program failed.\n"; return -1; }
    }

    // ── Load & compile shadow shaders ──
    {
        std::string shvs = loadFile("shaders/shadow_vertex.glsl");
        std::string shfs = loadFile("shaders/shadow_fragment.glsl");
        if (shvs.empty() || shfs.empty()) {
            shvs = loadFile("../shaders/shadow_vertex.glsl");
            shfs = loadFile("../shaders/shadow_fragment.glsl");
        }
        shvs = adaptShaderSource(shvs, false);
        shfs = adaptShaderSource(shfs, true);
        GLuint shv = compileShader(GL_VERTEX_SHADER, shvs.c_str());
        GLuint shf = compileShader(GL_FRAGMENT_SHADER, shfs.c_str());
        app.shadowProgram = linkProgram(shv, shf);
        glDeleteShader(shv); glDeleteShader(shf);
        if (!app.shadowProgram) { std::cerr << "Shadow shader program failed (shadows disabled).\n"; }
        else if (g_qualityLevel >= 1) {
            app.shadowMap.init(g_qualityLevel >= 2 ? 1024 : 768);
        }
    }

    // ── Load & compile instanced ground-cover shaders (grass/wheat tufts, boulders, hay bales) ──
    {
        std::string cvs = loadFile("shaders/cover_vertex.glsl");
        std::string cfs = loadFile("shaders/cover_fragment.glsl");
        if (cvs.empty() || cfs.empty()) {
            cvs = loadFile("../shaders/cover_vertex.glsl");
            cfs = loadFile("../shaders/cover_fragment.glsl");
        }
        cvs = adaptShaderSource(cvs, false);
        cfs = adaptShaderSource(cfs, true);
        GLuint cv = compileShader(GL_VERTEX_SHADER, cvs.c_str());
        GLuint cf = compileShader(GL_FRAGMENT_SHADER, cfs.c_str());
        app.coverProgram = linkProgram(cv, cf);
        glDeleteShader(cv); glDeleteShader(cf);
        if (!app.coverProgram) { std::cerr << "Ground cover shader program failed (disabled).\n"; }
    }

    // ── Cache uniform locations ──
    {
        GLuint p = app.program;
        auto& m = app.mu;
        m.proj        = glGetUniformLocation(p, "uProj");
        m.view        = glGetUniformLocation(p, "uView");
        m.model       = glGetUniformLocation(p, "uModel");
        m.normalMat   = glGetUniformLocation(p, "uNormalMat");
        m.lightSpace  = glGetUniformLocation(p, "uLightSpace");
        m.instanced   = glGetUniformLocation(p, "uInstanced");
        m.time        = glGetUniformLocation(p, "uTime");
        m.camPos      = glGetUniformLocation(p, "uCamPos");
        m.enableSwirl = glGetUniformLocation(p, "uEnableSwirl");
        m.tint        = glGetUniformLocation(p, "uTint");
        m.opacity     = glGetUniformLocation(p, "uOpacity");
        m.objType     = glGetUniformLocation(p, "uObjType");
        m.hasAlbedo   = glGetUniformLocation(p, "uHasAlbedo");
        m.albedo      = glGetUniformLocation(p, "uAlbedo");
        m.texSiding   = glGetUniformLocation(p, "uTexSiding");
        m.texRoof     = glGetUniformLocation(p, "uTexRoof");
        m.texMetal    = glGetUniformLocation(p, "uTexMetal");
        m.shadowMap   = glGetUniformLocation(p, "uShadowMap");
        m.shadowsEnabled = glGetUniformLocation(p, "uShadowsEnabled");
        m.lightningFlash = glGetUniformLocation(p, "uLightningFlash");
        m.windBend    = glGetUniformLocation(p, "uWindBend");
        m.windSource  = glGetUniformLocation(p, "uWindSource");
        m.timeOfDay   = glGetUniformLocation(p, "uTimeOfDay");
        m.waterLevel  = glGetUniformLocation(p, "uWaterLevel");
        m.weather     = glGetUniformLocation(p, "uWeather");
        m.efScale     = glGetUniformLocation(p, "uEFScale");
        m.tornadoPos  = glGetUniformLocation(p, "uTornadoPos");
        m.tornadoScale = glGetUniformLocation(p, "uTornadoScale");
        m.biomeTint   = glGetUniformLocation(p, "uBiomeTint");
        m.roadOffset  = glGetUniformLocation(p, "uRoadOffset");
    }
    if (app.shadowProgram) {
        GLuint p = app.shadowProgram;
        app.shu.lightSpace = glGetUniformLocation(p, "uLightSpace");
        app.shu.model      = glGetUniformLocation(p, "uModel");
        app.shu.instanced  = glGetUniformLocation(p, "uInstanced");
        app.shu.time       = glGetUniformLocation(p, "uTime");
        app.shu.windBend   = glGetUniformLocation(p, "uWindBend");
        app.shu.windSource = glGetUniformLocation(p, "uWindSource");
        app.shu.useCutout  = glGetUniformLocation(p, "uUseCutout");
        app.shu.cutoutTex  = glGetUniformLocation(p, "uCutoutTex");
    }
    {
        GLuint p = app.particleProgram;
        auto& u = app.pu;
        u.proj           = glGetUniformLocation(p, "uProj");
        u.view           = glGetUniformLocation(p, "uView");
        u.model          = glGetUniformLocation(p, "uModel");
        u.color          = glGetUniformLocation(p, "uColor");
        u.pointScale     = glGetUniformLocation(p, "uPointScale");
        u.dayBright      = glGetUniformLocation(p, "uDayBright");
        u.lightningFlash = glGetUniformLocation(p, "uLightningFlash");
    }
    // Sky shader uniforms
    {
        GLuint p = app.skyProgram;
        app.su.lightningFlash = glGetUniformLocation(p, "uLightningFlash");
        app.su.time           = glGetUniformLocation(p, "uTime");
        app.su.timeOfDay      = glGetUniformLocation(p, "uTimeOfDay");
        app.su.weather        = glGetUniformLocation(p, "uWeather");
        app.su.efScale        = glGetUniformLocation(p, "uEFScale");
        app.su.camPos         = glGetUniformLocation(p, "uCamPos");
        app.su.camForward     = glGetUniformLocation(p, "uCamForward");
        app.su.camRight       = glGetUniformLocation(p, "uCamRight");
        app.su.camUp          = glGetUniformLocation(p, "uCamUp");
        app.su.tanHalfFov     = glGetUniformLocation(p, "uTanHalfFov");
        app.su.aspect         = glGetUniformLocation(p, "uAspect");
        app.su.tornadoPos     = glGetUniformLocation(p, "uTornadoPos");
        app.su.tornadoScale   = glGetUniformLocation(p, "uTornadoScale");
    }
    // Rain shader uniforms
    {
        GLuint p = app.rainProgram;
        app.ru.proj           = glGetUniformLocation(p, "uProj");
        app.ru.view           = glGetUniformLocation(p, "uView");
        app.ru.dayBright      = glGetUniformLocation(p, "uDayBright");
        app.ru.lightningFlash = glGetUniformLocation(p, "uLightningFlash");
    }
    // HUD shader uniforms
    {
        GLuint p = app.hudProgram;
        app.hu.fontTex = glGetUniformLocation(p, "uFontTex");
    }
    if (app.coverProgram) {
        GLuint p = app.coverProgram;
        app.cu.proj           = glGetUniformLocation(p, "uProj");
        app.cu.view           = glGetUniformLocation(p, "uView");
        app.cu.lightSpace     = glGetUniformLocation(p, "uLightSpace");
        app.cu.camPos         = glGetUniformLocation(p, "uCamPos");
        app.cu.time           = glGetUniformLocation(p, "uTime");
        app.cu.tornadoPos     = glGetUniformLocation(p, "uTornadoPos");
        app.cu.tornadoScale   = glGetUniformLocation(p, "uTornadoScale");
        app.cu.weather        = glGetUniformLocation(p, "uWeather");
        app.cu.efScale        = glGetUniformLocation(p, "uEFScale");
        app.cu.windFactor     = glGetUniformLocation(p, "uWindFactor");
        app.cu.fadeNear       = glGetUniformLocation(p, "uFadeNear");
        app.cu.fadeFar        = glGetUniformLocation(p, "uFadeFar");
        app.cu.albedo         = glGetUniformLocation(p, "uAlbedo");
        app.cu.useCutout      = glGetUniformLocation(p, "uUseCutout");
        app.cu.shadowMap      = glGetUniformLocation(p, "uShadowMap");
        app.cu.shadowsEnabled = glGetUniformLocation(p, "uShadowsEnabled");
        app.cu.timeOfDay      = glGetUniformLocation(p, "uTimeOfDay");
        app.cu.lightningFlash = glGetUniformLocation(p, "uLightningFlash");
    }

    // ══════════════════════════════════════
    // Procedural PBR architectural & alpha-cutout foliage textures (src/textures.h)
    // ══════════════════════════════════════
    app.brickTex  = createBrickTexture();
    app.sidingTex = createSidingTexture();
    app.roofTex   = createRoofTexture();
    app.metalTex  = createMetalTexture();
    app.leafTex   = createOakLeafClusterTexture();
    app.pineTex   = createPineBoughTexture();
    app.grassTex  = createGrassTuftTexture();
    app.groundCover.init();

    // ══════════════════════════════════════
    // Procedural bitmap font (16x6 grid, chars 32-127)
    // ══════════════════════════════════════
    {
        // Tiny 5x7 bitmap patterns for printable ASCII
        // Each char is 5 wide, 7 tall, packed in a 16x6 grid → 80x42 texture
        const int GW = 5, GH = 7, COLS = 16, ROWS = 6;
        const int TW = GW * COLS, TH = GH * ROWS;
        std::vector<unsigned char> font(TW * TH, 0);

        // Minimal bitmaps for digits 0-9, A-Z, a-z, and some punctuation
        // Each string is 7 rows of 5 bits
        for (auto& g : FONT_GLYPHS) {
            int idx = g.ch - 32;
            int col = idx % COLS, row = idx / COLS;
            for (int gy = 0; gy < GH; ++gy) {
                for (int gx = 0; gx < GW; ++gx) {
                    if (g.bits[gy][gx] == '1') {
                        int px_x = col * GW + gx;
                        int px_y = row * GH + gy;
                        font[px_y * TW + px_x] = 255;
                    }
                }
            }
        }

        glGenTextures(1, &app.fontTex);
        glBindTexture(GL_TEXTURE_2D, app.fontTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, TW, TH, 0, GL_RED, GL_UNSIGNED_BYTE, font.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    // ══════════════════════════════════════
    // HUD VAO/VBO (dynamic text quads)
    // ══════════════════════════════════════
    {
        glGenVertexArrays(1, &app.hudVAO);
        glGenBuffers(1, &app.hudVBO);
        glBindVertexArray(app.hudVAO);
        glBindBuffer(GL_ARRAY_BUFFER, app.hudVBO);
        app.hudVBOCapacity = 4096 * 9 * sizeof(float);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)app.hudVBOCapacity, nullptr, GL_STREAM_DRAW);
        // layout: vec2 pos, vec2 uv, vec4 color, float mode per vertex
        const GLsizei stride = 9 * sizeof(float);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, stride, (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, stride, (void*)(2*sizeof(float)));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, stride, (void*)(4*sizeof(float)));
        glEnableVertexAttribArray(3);
        glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, stride, (void*)(8*sizeof(float)));
        glBindVertexArray(0);
    }

    // ══════════════════════════════════════
    // Shared hardware-instancing VBO + 3D props, 4 contoured vehicles, livestock & birds
    // ══════════════════════════════════════
    glGenBuffers(1, &app.instVBO);
    glBindBuffer(GL_ARRAY_BUFFER, app.instVBO);
    app.instCapacity = 512;
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(app.instCapacity * sizeof(ObjInstance)), nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    auto attachInst = [&](SimpleModel& mdl) {
        if (!mdl.vao) return;
        glBindVertexArray(mdl.vao);
        glBindBuffer(GL_ARRAY_BUFFER, app.instVBO);
        for (int col = 0; col < 4; ++col) {
            glEnableVertexAttribArray(4 + col);
            glVertexAttribPointer(4 + col, 4, GL_FLOAT, GL_FALSE, sizeof(ObjInstance),
                                  (void*)(col * sizeof(glm::vec4)));
            glVertexAttribDivisor(4 + col, 1);
        }
        glEnableVertexAttribArray(8);
        glVertexAttribPointer(8, 4, GL_FLOAT, GL_FALSE, sizeof(ObjInstance),
                              (void*)offsetof(ObjInstance, tint));
        glVertexAttribDivisor(8, 1);
        glBindVertexArray(0);
    };

    buildFenceMesh(app.fence);              attachInst(app.fence);
    buildPowerPoleMesh(app.pole);           attachInst(app.pole);
    buildSedanMesh(app.vehicleModels[0]);   attachInst(app.vehicleModels[0]);
    buildPickupMesh(app.vehicleModels[1]);  attachInst(app.vehicleModels[1]);
    buildTractorMesh(app.vehicleModels[2]); attachInst(app.vehicleModels[2]);
    buildBoxTruckMesh(app.vehicleModels[3]);attachInst(app.vehicleModels[3]);
    buildCowMesh(app.cow);                  attachInst(app.cow);
    buildSheepMesh(app.sheep);              attachInst(app.sheep);
    buildBirdMesh(app.bird);                attachInst(app.bird);

    // ══════════════════════════════════════
    // Tornado meshes — 3 volumetric layers:
    //  1) Outer tall trumpet condensation funnel flaring into overhead wall cloud
    //  2) Inner dense dark counter-swirling vortex core
    //  3) Wide churning ground debris / dust collar
    // ══════════════════════════════════════
    {
        auto buildFunnelLayer = [](GLuint& vao, GLuint& vbo, GLuint& ebo, GLsizei& idxCount,
                                   int segments, int rings, float ht, auto radiusFn) {
            std::vector<Vertex> verts;
            std::vector<unsigned int> idx;
            verts.reserve((size_t)(rings + 1) * (segments + 1));
            for (int r = 0; r <= rings; ++r) {
                float rt = (float)r / (float)rings;
                float y  = rt * ht;
                float rad = radiusFn(rt);
                float rtNext = std::min(1.0f, rt + 0.02f);
                float rtPrev = std::max(0.0f, rt - 0.02f);
                float dr_dy = (radiusFn(rtNext) - radiusFn(rtPrev)) / std::max((rtNext - rtPrev) * ht, 0.001f);
                for (int ss = 0; ss <= segments; ++ss) {
                    float ang = ss / (float)segments * 2.0f * (float)M_PI;
                    float ca = cosf(ang), sa = sinf(ang);
                    glm::vec3 p(rad * ca, y, rad * sa);
                    glm::vec3 n = glm::normalize(glm::vec3(ca, -dr_dy, sa));
                    glm::vec3 c = glm::vec3(0.75f, 0.77f, 0.80f);
                    verts.push_back({p, n, c});
                }
            }
            for (int r = 0; r < rings; ++r) for (int ss = 0; ss < segments; ++ss) {
                unsigned int i0 = r * (segments + 1) + ss;
                unsigned int i1 = (r + 1) * (segments + 1) + ss;
                unsigned int i2 = r * (segments + 1) + (ss + 1);
                unsigned int i3 = (r + 1) * (segments + 1) + (ss + 1);
                idx.push_back(i0); idx.push_back(i1); idx.push_back(i2);
                idx.push_back(i2); idx.push_back(i1); idx.push_back(i3);
            }
            glGenVertexArrays(1, &vao);
            glGenBuffers(1, &vbo);
            glGenBuffers(1, &ebo);
            glBindVertexArray(vao);
            glBindBuffer(GL_ARRAY_BUFFER, vbo);
            glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vertex), verts.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(unsigned int), idx.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, pos));
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, col));
            glBindVertexArray(0);
            idxCount = (GLsizei)idx.size();
        };

        // 1. Outer condensation funnel: grounded narrow base -> dramatic hyperbolic trumpet into overhead wall cloud (14.5m!)
        buildFunnelLayer(app.tornadoVAO, app.tornadoVBO, app.tornadoEBO, app.tornadoIndexCount,
            TORNADO_SEGMENTS, TORNADO_RINGS + 6, 14.5f,
            [](float rt) {
                float base = 0.26f + 0.92f * powf(rt, 1.25f);
                float collar = 4.2f * powf(glm::smoothstep(0.58f, 1.0f, rt), 2.1f);
                return base + collar;
            });

        // 2. Inner dense core funnel (reaches 13.6m up into the mesocyclone)
        buildFunnelLayer(app.tornadoCoreVAO, app.tornadoCoreVBO, app.tornadoCoreEBO, app.tornadoCoreIndexCount,
            36, 30, 13.6f,
            [](float rt) {
                return 0.18f + 0.64f * powf(rt, 1.28f) + 2.1f * powf(glm::smoothstep(0.64f, 1.0f, rt), 2.0f);
            });

        // 3. Ground debris / dust collar hugging terrain (0..2.9m, wide billowing bell skirt)
        buildFunnelLayer(app.tornadoDustVAO, app.tornadoDustVBO, app.tornadoDustEBO, app.tornadoDustIndexCount,
            40, 16, 2.9f,
            [](float rt) {
                float bell = 1.85f * (1.0f - 0.56f * rt) + 0.42f * sinf(rt * (float)M_PI);
                return bell;
            });

        // 4. Dynamic VAO/VBO for 3D branching lightning bolts
        glGenVertexArrays(1, &app.boltVAO);
        glGenBuffers(1, &app.boltVBO);
        glBindVertexArray(app.boltVAO);
        glBindBuffer(GL_ARRAY_BUFFER, app.boltVBO);
        glBufferData(GL_ARRAY_BUFFER, 512 * sizeof(SceneVert), nullptr, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SceneVert), (void*)offsetof(SceneVert, pos));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(SceneVert), (void*)offsetof(SceneVert, normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(SceneVert), (void*)offsetof(SceneVert, col));
        glBindVertexArray(0);
    }

    // ══════════════════════════════════════
    // Terrain heightmap grid
    // ══════════════════════════════════════
    {
        const int GN = TERRAIN_GRID + 1; // vertices per axis
        // Static topology; vertex data is filled in by buildTerrainMesh()
        std::vector<unsigned int> gi;
        gi.reserve(TERRAIN_GRID * TERRAIN_GRID * 6);
        for (int iz = 0; iz < TERRAIN_GRID; ++iz) {
            for (int ix = 0; ix < TERRAIN_GRID; ++ix) {
                unsigned int i0 = iz * GN + ix;
                unsigned int i1 = iz * GN + ix + 1;
                unsigned int i2 = (iz+1) * GN + ix;
                unsigned int i3 = (iz+1) * GN + ix + 1;
                gi.push_back(i0); gi.push_back(i1); gi.push_back(i2);
                gi.push_back(i2); gi.push_back(i1); gi.push_back(i3);
            }
        }
        app.terrainIndexCount = (GLsizei)gi.size();

        glGenVertexArrays(1, &app.groundVAO);
        glGenBuffers(1, &app.groundVBO);
        glGenBuffers(1, &app.groundEBO);
        glBindVertexArray(app.groundVAO);
        glBindBuffer(GL_ARRAY_BUFFER, app.groundVBO);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)GN * GN * sizeof(SceneVert)),
                     nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, app.groundEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, gi.size()*sizeof(unsigned int), gi.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(SceneVert),(void*)offsetof(SceneVert,pos));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(SceneVert),(void*)offsetof(SceneVert,normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,sizeof(SceneVert),(void*)offsetof(SceneVert,col));
        glBindVertexArray(0);

        buildTerrainMesh(0.0f, 0.0f);
    }

    // ══════════════════════════════════════
    // Water plane (depth-aware dynamic VBO rebuilt alongside terrain)
    // ══════════════════════════════════════
    {
        const int WN = WATER_GRID;
        std::vector<unsigned int> wi;
        wi.reserve((WN - 1) * (WN - 1) * 6);
        for (int iz = 0; iz < WN - 1; ++iz) {
            for (int ix = 0; ix < WN - 1; ++ix) {
                unsigned int i0 = iz * WN + ix;
                unsigned int i1 = iz * WN + ix + 1;
                unsigned int i2 = (iz + 1) * WN + ix;
                unsigned int i3 = (iz + 1) * WN + ix + 1;
                wi.push_back(i0); wi.push_back(i1); wi.push_back(i2);
                wi.push_back(i2); wi.push_back(i1); wi.push_back(i3);
            }
        }
        app.waterIndexCount = (GLsizei)wi.size();

        glGenVertexArrays(1, &app.waterVAO);
        glGenBuffers(1, &app.waterVBO);
        glGenBuffers(1, &app.waterEBO);
        glBindVertexArray(app.waterVAO);
        glBindBuffer(GL_ARRAY_BUFFER, app.waterVBO);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)WN * WN * sizeof(SceneVert)),
                     nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, app.waterEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, wi.size() * sizeof(unsigned int), wi.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(SceneVert), (void*)offsetof(SceneVert, pos));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(SceneVert), (void*)offsetof(SceneVert, normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(SceneVert), (void*)offsetof(SceneVert, col));
        glBindVertexArray(0);

        buildWaterMesh(0.0f, 0.0f);
    }

    // ══════════════════════════════════════
    // Scorch mark quad (simple flat square)
    // ══════════════════════════════════════
    {
        struct SV { glm::vec3 pos; glm::vec3 normal; glm::vec3 col; };
        std::vector<SV> sv = {
            {{-1,0,-1},{0,1,0},{0.15f,0.45f,0.2f}},
            {{ 1,0,-1},{0,1,0},{0.15f,0.45f,0.2f}},
            {{ 1,0, 1},{0,1,0},{0.15f,0.45f,0.2f}},
            {{-1,0, 1},{0,1,0},{0.15f,0.45f,0.2f}},
        };
        std::vector<unsigned int> si = {0,1,2, 0,2,3};
        glGenVertexArrays(1, &app.scorchVAO);
        glGenBuffers(1, &app.scorchVBO);
        glGenBuffers(1, &app.scorchEBO);
        glBindVertexArray(app.scorchVAO);
        glBindBuffer(GL_ARRAY_BUFFER, app.scorchVBO);
        glBufferData(GL_ARRAY_BUFFER, sv.size()*sizeof(SV), sv.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, app.scorchEBO);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, si.size()*sizeof(unsigned int), si.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(SV),(void*)offsetof(SV,pos));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(SV),(void*)offsetof(SV,normal));
        glEnableVertexAttribArray(2);
        glVertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,sizeof(SV),(void*)offsetof(SV,col));
        glBindVertexArray(0);
    }

    // ══════════════════════════════════════
    // 8 Architectural Buildings, 5 Leaf-Card Tree Species, Debris & Beacon Ring (src/meshes.h)
    // ══════════════════════════════════════
    buildFarmhouseMesh(app.houseModels[0]);    attachInst(app.houseModels[0]);
    buildBarnMesh(app.houseModels[1]);         attachInst(app.houseModels[1]);
    buildTownhouseMesh(app.houseModels[2]);    attachInst(app.houseModels[2]);
    buildSiloMesh(app.houseModels[3]);         attachInst(app.houseModels[3]);
    buildWaterTowerMesh(app.houseModels[4]);   attachInst(app.houseModels[4]);
    buildBrickCottageMesh(app.houseModels[5]); attachInst(app.houseModels[5]);
    buildChurchMesh(app.houseModels[6]);       attachInst(app.houseModels[6]);
    buildGasStationMesh(app.houseModels[7]);   attachInst(app.houseModels[7]);

    buildSpruceTree(app.treeTrunks[0], app.treeCanopies[0]);
    buildOakTree   (app.treeTrunks[1], app.treeCanopies[1]);
    buildBirchTree (app.treeTrunks[2], app.treeCanopies[2]);
    buildPoplarTree(app.treeTrunks[3], app.treeCanopies[3]);
    buildMapleTree (app.treeTrunks[4], app.treeCanopies[4]);
    for (int i = 0; i < 5; ++i) {
        attachInst(app.treeTrunks[i]);
        attachInst(app.treeCanopies[i]);
    }

    buildDebrisShapes(app.debrisModels[0], app.debrisModels[1], app.debrisModels[2]);
    buildGroundRingMesh(app.groundRing, 0.78f, 1.02f, 36);

    // ══════════════════════════════════════
    // Sky — empty VAO for fullscreen triangle via gl_VertexID
    // ══════════════════════════════════════
    glGenVertexArrays(1, &app.skyVAO);

    // ══════════════════════════════════════
    // Debris cube (unit cube for tumbling debris pieces)
    // ══════════════════════════════════════
    {
        struct DV { glm::vec3 p; glm::vec3 n; };
        std::vector<DV> dv;
        std::vector<unsigned int> di;
        auto addFace = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d,
                            glm::vec3 n) {
            unsigned int base = (unsigned int)dv.size();
            dv.push_back({a, n}); dv.push_back({b, n}); dv.push_back({c, n}); dv.push_back({d, n});
            di.push_back(base); di.push_back(base+1); di.push_back(base+2);
            di.push_back(base); di.push_back(base+2); di.push_back(base+3);
        };
        float h = 0.5f;
        glm::vec3 v[8] = {
            {-h,-h,-h},{h,-h,-h},{h,-h,h},{-h,-h,h},
            {-h, h,-h},{h, h,-h},{h, h,h},{-h, h,h}
        };
        addFace(v[3],v[2],v[1],v[0], { 0,-1, 0});
        addFace(v[4],v[5],v[6],v[7], { 0, 1, 0});
        addFace(v[0],v[1],v[5],v[4], { 0, 0,-1});
        addFace(v[1],v[2],v[6],v[5], { 1, 0, 0});
        addFace(v[2],v[3],v[7],v[6], { 0, 0, 1});
        addFace(v[3],v[0],v[4],v[7], {-1, 0, 0});

        glGenVertexArrays(1, &app.debrisCube.vao);
        glGenBuffers(1, &app.debrisCube.vbo);
        glGenBuffers(1, &app.debrisCube.ebo);
        glBindVertexArray(app.debrisCube.vao);
        glBindBuffer(GL_ARRAY_BUFFER, app.debrisCube.vbo);
        glBufferData(GL_ARRAY_BUFFER, dv.size()*sizeof(DV), dv.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, app.debrisCube.ebo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, di.size()*sizeof(unsigned int), di.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(DV),(void*)offsetof(DV,p));
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,sizeof(DV),(void*)offsetof(DV,n));
        glVertexAttrib3f(2, 0.7f, 0.7f, 0.7f); // default vertex color
        glBindVertexArray(0);
        app.debrisCube.indexCount = (GLsizei)di.size();
    }

    // ══════════════════════════════════════
    // Initialize world chunks around start position
    // ══════════════════════════════════════
    updateChunks(app.camera.pos);

    // ══════════════════════════════════════
    // Rain streaks (GL_LINES: 2 vertices per drop) + VAO/VBO
    // ══════════════════════════════════════
    {
        app.rainDrops.resize(MAX_RAIN);
        app.rainBuf.resize(MAX_RAIN * 8);
        glm::vec3 startCam = app.camera.pos;
        for (auto& r : app.rainDrops) respawnRain(r, startCam);

        glGenVertexArrays(1, &app.rainVAO);
        glGenBuffers(1, &app.rainVBO);
        glBindVertexArray(app.rainVAO);
        glBindBuffer(GL_ARRAY_BUFFER, app.rainVBO);
        glBufferData(GL_ARRAY_BUFFER, MAX_RAIN * 8 * sizeof(float), nullptr, GL_STREAM_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)(3*sizeof(float)));
        glBindVertexArray(0);
    }

    // ══════════════════════════════════════
    // Particles
    // ══════════════════════════════════════
    app.particles.resize(MAX_PARTICLES);
    app.particleBuf.resize(MAX_PARTICLES * 4);
    app.rng.seed((unsigned)std::chrono::high_resolution_clock::now().time_since_epoch().count());
    for (int i = 0; i < INNER_PARTICLES; ++i)  respawnParticle(app.particles[i], true);
    for (int i = INNER_PARTICLES; i < MAX_PARTICLES; ++i) respawnParticle(app.particles[i], false);

    glGenVertexArrays(1, &app.particleVAO);
    glGenBuffers(1, &app.particleVBO);
    glBindVertexArray(app.particleVAO);
    glBindBuffer(GL_ARRAY_BUFFER, app.particleVBO);
    glBufferData(GL_ARRAY_BUFFER, MAX_PARTICLES * 4 * sizeof(float), nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 4*sizeof(float), (void*)(3*sizeof(float)));
    glBindVertexArray(0);

    // ── Timing init ──
    app.startTime = (float)glfwGetTime();
    app.lastT     = glfwGetTime();
    app.fpsTimer  = glfwGetTime();
    app.lastDestroyTime = 0.0f;
    app.wave.target = WAVE_BASE_TARGET;
    // The web build waits behind its start screen until the player picks a
    // mode; the desktop build has no menu and starts right away.
    app.gamePhase = kWebUi ? GamePhase::MENU : GamePhase::WAVE_ANNOUNCE;

    // ══════════════════════════════════════
    // Enter main loop
    // ══════════════════════════════════════
    std::cout << "Tornado simulation started. WASD to move, RMB to look around, mouse to steer tornado.\n";

#ifdef PLATFORM_EMSCRIPTEN
    emscripten_set_main_loop(main_loop, 0, 1);
#else
    while (!glfwWindowShouldClose(window))
        main_loop();
#endif

    // ── Cleanup ──
#ifdef PLATFORM_EMSCRIPTEN
    for (int i = 0; i < 2; ++i) {
        if (app.gpuSync[i]) { glDeleteSync(app.gpuSync[i]); app.gpuSync[i] = nullptr; }
    }
#endif
    app.shadowMap.destroy();
    if (app.shadowProgram) glDeleteProgram(app.shadowProgram);
    glDeleteBuffers(1, &app.tornadoVBO);
    glDeleteBuffers(1, &app.tornadoEBO);
    glDeleteVertexArrays(1, &app.tornadoVAO);
    glDeleteBuffers(1, &app.tornadoCoreVBO);
    glDeleteBuffers(1, &app.tornadoCoreEBO);
    glDeleteVertexArrays(1, &app.tornadoCoreVAO);
    glDeleteBuffers(1, &app.tornadoDustVBO);
    glDeleteBuffers(1, &app.tornadoDustEBO);
    glDeleteVertexArrays(1, &app.tornadoDustVAO);
    if (app.boltVBO) glDeleteBuffers(1, &app.boltVBO);
    if (app.boltVAO) glDeleteVertexArrays(1, &app.boltVAO);
    glDeleteBuffers(1, &app.groundVBO);
    glDeleteBuffers(1, &app.groundEBO);
    glDeleteVertexArrays(1, &app.groundVAO);
    glDeleteBuffers(1, &app.waterVBO);
    glDeleteBuffers(1, &app.waterEBO);
    glDeleteVertexArrays(1, &app.waterVAO);
    glDeleteBuffers(1, &app.scorchVBO);
    glDeleteBuffers(1, &app.scorchEBO);
    glDeleteVertexArrays(1, &app.scorchVAO);
    auto delModel = [](SimpleModel& m) {
        if (m.vao) {
            glDeleteBuffers(1, &m.vbo);
            glDeleteBuffers(1, &m.ebo);
            glDeleteVertexArrays(1, &m.vao);
            m = {};
        }
    };
    for (auto& hm : app.houseModels) delModel(hm);
    for (auto& tm : app.treeTrunks) delModel(tm);
    for (auto& cm : app.treeCanopies) delModel(cm);
    for (auto& vm : app.vehicleModels) delModel(vm);
    for (auto& dm : app.debrisModels) delModel(dm);
    if (app.instVBO) { glDeleteBuffers(1, &app.instVBO); app.instVBO = 0; }
    delModel(app.sheep);
    delModel(app.groundRing);
    delModel(app.debrisCube);
    glDeleteBuffers(1, &app.particleVBO);
    glDeleteVertexArrays(1, &app.particleVAO);
    glDeleteBuffers(1, &app.rainVBO);
    glDeleteVertexArrays(1, &app.rainVAO);
    glDeleteVertexArrays(1, &app.skyVAO);
    app.groundCover.destroy();
    if (app.coverProgram) glDeleteProgram(app.coverProgram);
    glDeleteTextures(1, &app.brickTex);
    glDeleteTextures(1, &app.sidingTex);
    glDeleteTextures(1, &app.roofTex);
    glDeleteTextures(1, &app.metalTex);
    glDeleteTextures(1, &app.leafTex);
    glDeleteTextures(1, &app.pineTex);
    glDeleteTextures(1, &app.grassTex);
    glDeleteTextures(1, &app.fontTex);
    glDeleteBuffers(1, &app.hudVBO);
    glDeleteVertexArrays(1, &app.hudVAO);
    glDeleteProgram(app.hudProgram);
    delModel(app.fence);
    delModel(app.car);
    delModel(app.pole);
    delModel(app.cow);
    delModel(app.bird);
    glDeleteProgram(app.particleProgram);
    glDeleteProgram(app.skyProgram);
    glDeleteProgram(app.rainProgram);
    glDeleteProgram(app.program);
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
