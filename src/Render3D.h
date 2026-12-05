// Hollowroot - 2.5D renderer: 3D world on a tilted camera, gameplay stays on the z = 0 plane.
// Lit shader with shadow mapping, fog, point lights, wind sway; bloom/vignette post-process.
#pragma once
#include "raylib.h"
#include <cstdint>
#include <string>
#include <cmath>
#include <algorithm>
#include <vector>
#include <unordered_map>
#include "Game.h"
#include "GuardianTurn.h"
#include "BridgeMotion.h"

class Game;
struct Enemy;
namespace r3d { struct MB; struct Palette; }

class Renderer {
public:
    void Init();
    void DebugBridgeCenter(Game& g,int index);
    int CheckGearLayout(Game& g);
    int CheckPursuit(Game& g,int depth);
    int CheckWizard(Game& g,int depth,bool jump);
    bool CheckGolemModels();
    bool CheckHawkModels();
    void DebugHawk(Game& g,int phase);
    bool CheckRuinsAnatomy();
    void Unload();
    void Draw(Game& g);          // renders a full frame (Begin/EndDrawing inside)
    void Warm(const Game& g) { if (!built) Build(g); }   // build the level's meshes up front (behind the loading screen)
    const char* shotPath = nullptr;
    const char* levelHashPath = nullptr;       // --levelhash: write a hash of the built level geometry (refactor check)
    void WriteLevelHash() const;
    bool cypressCloseup = false; // inspect the nearest cypress at full height
    bool guardianTurnPreview = false; // explicit turn inspection mode
    bool creatureCloseup = false; // optional inspection camera for creature screenshots
    bool rtFx = true;                 // F6: ambient occlusion, contact shadows, stream reflections   // if set, the next frame is saved to this file
    float heroYawOff = 100;               // debug (--heroyaw): model yaw offset of the skinned hero
    // Renders the 3D characters into 256px pose-reference sprite sheets (+ .anim + per-animation strips)
    void BakePoseRefs(const Game& g, const char* outDir);

private:
    struct Anim  { int row, frames; float fps; };
    struct Sheet {
        Texture2D tex{}; bool ok = false;
        int cw = 256, ch = 256; float pivX = 128, pivY = 244, upp = 2.2f / 256;
        std::vector<std::pair<std::string, Anim>> anims;
        const Anim* Find(const char* n) const;
    };
    bool LoadSheet(Sheet& s, const std::string& base);
    void DrawSprite(const Sheet& s, const char* anim, float t01, bool loopByFps, float time, Vector3 feet, int facing, float flash, float scale = 1.0f);
    void InitSprites();
    void UnloadSprites();
    void SetFrameUniforms(Shader s, const float* sun, const float* sunCol, const float* sky, const float* gnd, const float* fog,
                                float fogNear, float fogFar, float texel, int nl, const Vector4* lp, const Vector4* lc);
    Shader spriteSh{}, spriteDepth{};
    Model quad{};
    Sheet sPlayer, sWolf[3];
    bool useSprites = true;
    struct Glow  { Vector3 p; float r; Color c; };
    struct Light { Vector3 p; float radius; Vector3 col; float power; };
    struct Mote  { Vector3 p; float phase; };
    struct Tri3  { Vector3 a, b, c; Color col; };

    void BuildHollowKing();
    void DrawHollowKing(const Game&,const Enemy&);
    void DrawThroneTerrace(const Game&);
    void DrawThroneSignals(const Game&);
    void DrawThroneMagic(const Game&);
    void BuildThroneSeal();
    void BuildThroneMasonry();
    Model throneSeal{};
    Model throneMasonry{};
    Model throneRuneStone{},throneChevronGlow{};
    std::vector<Vector4> throneRuneStones;
    void DrawThroneRuneStones(const Game&);
    float throneWardBlend=0;
    Model kingModels[14]{};
    Model kingSwordBlade{},kingSwordRunes{};
    std::vector<float> kingCapeBase;
    Texture2D kingClothTex{};
    Texture2D kingMetalTextures[2]{};
    Shader throneSky{};
    void BuildThroneStorm();
    void DrawThroneSky(const Game&);
    Texture2D kingBar{};
    void Build(const Game& g);
    struct LevelCtx;   // level-building context (R3DLevel.h)
    struct ChunkCtx;
    void BuildChunkTerrain(LevelCtx& lc, ChunkCtx& kc);      // R3DLevelTerrain.cpp
    void BuildChunkProps(LevelCtx& lc, ChunkCtx& kc);        // R3DLevelProps.cpp
    void BuildForestChunk(LevelCtx& lc, ChunkCtx& kc);       // R3DLevelForest.cpp
    void BuildForegroundFoliage(LevelCtx& lc, ChunkCtx& kc);
    void BuildFarForest(LevelCtx& lc, r3d::MB& fm);
    void BuildCaveChunk(LevelCtx& lc, ChunkCtx& kc);         // R3DLevelCaves.cpp
    void BuildCaveForeground(LevelCtx& lc, ChunkCtx& kc);
    void BuildFarCave(LevelCtx& lc, r3d::MB& fm);
    void BuildCatacombChunk(LevelCtx& lc, ChunkCtx& kc);     // R3DLevelRuins.cpp
    void BuildRuinCityChunk(LevelCtx& lc, ChunkCtx& kc);
    void BuildFarRuins(LevelCtx& lc, r3d::MB& fm);
    void FinishChunk(LevelCtx& lc, ChunkCtx& kc);            // R3DLevel.cpp
    void BuildFarMountains(LevelCtx& lc, r3d::MB& fm);
    void FreeLevel();
    void ApplyShader(Shader s);
    void SetupFrame(const Game& g);
    void DrawSky(const Game& g);
    void DrawWorld(const Game& g);
    void DrawPlayer(const Game& g);
    void DrawWolf(const Game& g, const Enemy& e);
    void DrawBird(const Game& g, const Enemy& e);
    void DrawFx(const Game& g);
    void DrawHudWorld(Game& g, float hudScale, float offX, float offY);
    void Part(Model& m, const Matrix& t, Color c, float emissive = 0);
    Vector3 W(float px, float py, float z = 0) const;

    Shader lit{}, depthSh{}, postFull{}, postLow{};
    int locSunDir = -1, locSunCol = -1, locSkyAmb = -1, locGndAmb = -1, locView = -1, locFog = -1, locFogNear = -1,
        locFogFar = -1, locLightVP = -1, locShadowMap = -1, locShadowTexel = -1, locNumLights = -1, locLightPos = -1,
        locLightCol = -1, locEmissive = -1, locTime = -1, locDepthTime = -1;
    void LoadScene(int w, int h);
    void UnloadScene();

    Model cube{}, sphere{}, ring{}, guardianStone{};
    Model golemRock[10]{},golemFault[10]{},golemQuartz{};
    Texture2D golemTextures[2][2]{};
    int locMineralGlow=-1;
    Model wizardModels[8]{};
    void BuildWizard();
    void DrawWizard(const Game&,const Enemy&);
    void BuildGolemModels();
    void UnloadGolemModels();
    Model ruinsEnemyMesh[9]{}; // armour, torso, muscle, face, timber, tusk, helm, goblin face
    Texture2D ruinsEnemyTextures[6][2]{};
    void BuildRuinsEnemyModels();
    void UnloadRuinsEnemyModels();
    int locEnemyFill = -1;
    std::vector<Vector3> guardianVeins[2]; // pairs of points projected onto the weathered rock surface
    std::vector<Model> chunks, waterChunks, fgChunks, barkChunks, leafChunks, groundChunks, caveLedgeChunks;
    Texture2D caveLedgeTexture{}, caveLedgeDetail{};
    std::vector<Model> roadChunks, roadWetChunks;
    Texture2D roadTextures[4][2]{};
    void BuildRoadTextures();
    int locRoadWater = -1;
    void BuildCaveLedgeTextures();
    struct MovingBridge {Model model{};rope_bridge::Motion motion{};};
    struct BridgeUniforms {int enabled=-1,span=-1,loads=-1,clock=-1,sway=-1;};
    std::vector<MovingBridge> bridgeModels;
    BridgeUniforms bridgeUniforms[2];
    Texture2D bridgeTexture{},bridgeNormal{};
    Vector3 bridgeActorOffset{},playerBridgeOffset{};
    std::unordered_map<int,Vector3> enemyBridgeOffsets;
    void BuildBridgeTextures();
    void UpdateBridges(const Game& g);
    void DrawBridges();
    Vector3 BridgeOffsetAt(float x,float feet,bool grounded,bool flying=false) const;
    float BridgeSurfaceAt(float x,float referenceY) const;
    Texture2D leafTex{}, barkTex{}, groundTex{};
    Texture2D cypressTex{};
    std::vector<Model> cypressChunks;
    std::vector<Vector4> cypressTrees;
    Shader foliageSh{}, foliageDepth{}, groundSh{};
    struct Mush { Vector3 p; float s; Color cap; bool glow; };
    struct Pit  { float x0, x1, y; };
    struct Leaf { Vector3 p; float ph; Color c; };
    std::vector<Mush> mushrooms;
    std::vector<Pit> pits;
    std::vector<Vector3> platformGlows;
    std::vector<Leaf> leaves;
    struct RemPiece { Model m{}; Vector3 c{}; float h = 0; };   // the fallen adventurer, split into pieces that crumble (R3DSoul.cpp)
    std::vector<RemPiece> remPieces;
    Vector3 remGround{};
    float remTopH = 0;
    void BuildRemainsPieces(r3d::MB& src, Vector3 ground);
    void DrawRemains(const Game& g);
    void DrawSoulFx(const Game& g);
    void DrawSoulText(const Game& g, float s, float offX, float offY);
    std::vector<Model> crumbleModels;            // rotten climbing-tree branches (drawn per frame: shake, fall, regrow)
    std::vector<Vector3> crumbleCenter;
    // particle types: 0 flame, 1 smoke, 2 spark, 3 ember (bounces), 4 debris (lit chunk, bounces), 5 dust puff, 6 droplet/fur, 7 rising mote
    struct FireP { Vector3 p, v; float age, life, size; int type; Color c{}; float rot = 0, spin = 0; };
    std::vector<FireP> fire;
    int lastFxId = 0;
    uint32_t fireSeed = 12345;
    float FR(float a, float b) { fireSeed = fireSeed * 1664525u + 1013904223u; return a + (b - a) * ((fireSeed >> 8) & 0xFFFF) / 65535.0f; }
    void SpawnFlame(Vector3 p, Vector3 v, float life, float size, int type, Color c = { 0, 0, 0, 0 }) {
        fire.push_back({ p, v, 0, life, size, type, c, FR(0, 6.28f), FR(-8, 8) });
    }
    struct LeafP { Vector3 p, v, ang, spin; Color c; float settle = 0, phase = 0, size = 0.12f; bool down = false; };
    std::vector<LeafP> fall;                     // falling leaves
    struct Scorch { Vector3 p; float r, age; };
    std::vector<Scorch> scorches, heat;
    std::vector<Vector4> hazes;                  // heat haze for the post pass: screen uv, radius, strength
    struct Amb { Vector3 p, v; float ph; };
    std::vector<Amb> pollen, mist;
    int lastEventId = 0;
    float lastStepPhase = 0;
    Texture2D leafOneTex{};
    struct Crystal { Vector3 p; float h, w, tx, tz, ry, age, life; };
    std::vector<Crystal> crystals;               // Frost Nova ice spikes
    std::vector<Scorch> frosts;                  // frost patches on the ground
    std::vector<Scorch> novas;                   // recent novas: blizzard + rune circle (p, radius, age)
    Model crystalM{};
    Texture2D runeTex{};
    float frostFlash = 0;
    float Wind(float t) const { float g = std::max(0.0f, std::sin(t * 0.23f) * std::sin(t * 0.71f + 1.0f)); return 0.25f + 1.6f * g * g; }
    float GroundAt(const Game& g, float x, float z) const;
    Texture2D fireTex{};
    Vector2 sunScreen{};
    std::vector<float> chunkX0;
    Model far{};
    Model entranceCliff{};
    Shader cliffShader{};
    Model setPiece{};                                        // Ruins Deep: the exit / entry structures (temple, shaft, gate)
    bool built = false;
    uint32_t builtSeed = 0;
    int builtDepth = -1, levelRows = 0;

    RenderTexture2D scene{}, shadow{}, fxRT{};               // fxRT: screen-size image for the FXAA pass
    Shader fxaa{}; int fxW = 0, fxH = 0;
    RenderTexture2D outRT{}; int outW = 0, outH = 0;                 // Fullscreen / Borderless at a lower game resolution: the whole frame (3D + HUD)
    int curW = 1, curH = 1;                                          // size of the frame being drawn (screen or outRT)
    int sceneW = 0, sceneH = 0;
    Camera3D cam{}, lightCam{};
    bool shadowPass = false;
    int region = 0;
    bool under = false;                                      // underground: crystal caves, catacombs
    void RuinLights(const Game& g);
    void DrawRuinSky(const Game& g);
    void DrawRuinAtmos(const Game& g);
    struct Torch { Vector3 p; float ph; };
    std::vector<Torch> torches;                               // Ruins Deep: wall torches / braziers (flame, glow, light)
    std::vector<Vector3> doorGlows;                           // Ruins Deep: daylight openings (passage behind, shaft top)
    void BuildTempleDoorway(r3d::MB& mb, const world::Level& L);  // Ruins3D.cpp set pieces
    void BuildStairShaft(r3d::MB& mb, const world::Level& L);
    void BuildPassageTop(r3d::MB& mb, const world::Level& L);
    void BuildStartBarrier(r3d::MB& stone, r3d::MB& props, const world::Level& L);   // the obstacle that closes the road at the left end of every map
    void BuildStairwellTop(r3d::MB& mb, const world::Level& L);
    void BuildCitadelGate(r3d::MB& mb, const world::Level& L);
public:
    struct CaveCrystal { Vector3 p; float h, w, ry, tx, tz; Color c; bool light; };
private:
    std::vector<CaveCrystal> caveCrystals;
    std::vector<float> caveCeil;                             // cave ceiling height per column
    void DrawCaveCrystals(const Game& g);
    struct LavaSpan { float x0, x1, y; };
    std::vector<LavaSpan> lavaSpans;
    struct Shaft { Vector3 p; float top, ph; };               // caves: pale light shafts from ceiling cracks (p = where they land)
    struct MossGlow { Vector3 p; float r, ph; Color c; };     // caves: bioluminescent moss patches
    std::vector<Shaft> caveShafts;
    std::vector<MossGlow> caveMoss;
    std::vector<float> riverY;                                 // caves: underground river surface height per column
    void DrawCaveAtmos(const Game& g);                          // lava flows crossing the path (surface height y)
    Texture2D lavaTex{};
    void DrawLava(const Game& g);
    void CaveLights(const Game& g);                                          // 0 forest, 1 crystal caves, 2 ruins deep (world::Region)
    float ssUsed = 1;                 // supersampling factor in use (graphics quality: Low 1x, High up to 2x within 4K, Ultra 2x)
    float curEmissive = -1, playerYaw = -20, runPhase = 0, frameDt = 0;

    // per-frame palette
    Color skyTop{}, skyHor{}, sunGlow{};
    float night = 0;
    Vector3 sunDir{}, fogCol{};

    std::vector<Glow> glows;
    std::vector<Light> lights;
    std::vector<Mote> motes;
    std::vector<Tri3> trails;
    // detailed 3D hero
    std::vector<Model> pm;
    Model capeModel{};
    Texture2D glowTex{};
    std::vector<Vector3> capeP, capePrev;
    void BuildPlayerModel();
    void UpdateCape(const Game& g);
    void DrawPlayerHD(const Game& g);
    void DrawArrows(const Game& g);
public:
    struct CreatureAnim { int cur = -1, prev = -1; float t = 0, prevT = 0, blend = 1, rate = 1; bool loop = true, prevLoop = true, hurt = false; Enemy last{}; };
private:
    struct RigClip { std::string name; int frames = 0; float fps = 30; std::vector<Transform> pose; };
    struct Rig { Model m{}; std::vector<RigClip> clips; std::vector<int> map; ModelAnimation scratch{}; std::vector<Transform> pose; Transform* ptr = nullptr;
                 float fit = 1, base = 0; Vector3 center{}; bool ok = false; };
    struct Corpse { Enemy e{}; CreatureAnim s; float age = 0; };
    Rig wolfRig, hawkRig;
    Model hawkModels[5]{};
    Texture2D hawkTextures[2][2]{};
    struct HawkFlightPose {float yaw=0,pitch=0,bank=0,fold=0;bool ready=false;};
    std::unordered_map<int,HawkFlightPose> hawkFlight;
    void BuildHawkModels();
    void UnloadHawkModels();
    void UpdateHawkMotion(const Enemy& e,float dt,float time);
    struct WolfCoatAnchor {int mesh,a,b,c;float u,v,length;Color colour;};
    std::vector<WolfCoatAnchor> wolfCoatAnchors;
    Model ruinsWolfCoat{};
    Mesh ruinsGoblinBody{}, ruinsLizardBody{}, ruinsGoblinHands{};
    std::vector<Mesh> ruinsWolfMeshes;
    Model trollLimbs[4]{};
    void BuildRuinsAnatomy();
    void FixRuinsNormals(Mesh& mesh);
    void SkinRuinsMesh(Mesh& mesh);
    void UnloadRuinsAnatomy();
    void DrawRuinsBody(bool reptile,const Matrix& root,Color tint,int form);
    void DrawTrollLimb(int slot,Vector3 a,Vector3 b,Vector3 c,float ra,float rb,float rc,const Matrix& root,Color colour);
    void BuildRuinsWolfCoat();
    void DrawRuinsWolfCoat(const Matrix& root, Color tint);
    Model spiderAbdomen[3]{}, spiderCarapace[3]{}, spiderOrb{}, spiderLeg{}, spiderFuzz{}, spiderLegFuzz{};
    Texture2D spiderSkin[3][2]{}, spiderDetail[3][2]{}, spiderLegSkin{};
    int locSurfaceGloss = -1, locSurfaceDetail = -1, locSurfaceFur = -1;
    void BuildSpiderModels();
    Model lizardHide[3]{}, lizardBelly[3]{}, lizardHead[3]{}, lizardJaw[3]{}, lizardTail{}, lizardTooth{};
    Texture2D lizardSkin[3][2]{}, lizardDetail[3][2]{};
    void BuildLizardModels();
    struct Humanoid { std::vector<Model> m; std::vector<std::vector<int>> map; std::vector<std::vector<Transform>> pose;
                      std::vector<Transform*> ptr; std::vector<ModelAnimation> scratch; std::vector<Transform> world; bool ok = false; };
    Humanoid goblinH;                                         // goblins: the hero's base body re-coloured, driven by hero_anims.bin
    void LoadGoblinHuman();
    void HumanPose(Humanoid& h, const CreatureAnim& s, float hunch,int anatomyMode=0);
    std::unordered_map<int, CreatureAnim> canim;
    std::vector<Corpse> corpses;
    bool LoadRig(Rig& r, const char* file);
    int RigAnim(const Rig& r, const char* name) const;
    void RigPose(Rig& r, const CreatureAnim& s,bool skin=true);
    void LoadCreatures();
    void UpdateCreatures(const Game& g);
    void UpdateGuardianTurns(const Game& g);
    std::unordered_map<int,sentinel_pose::TurnState> guardianTurns;
    void DrawWolfRig(const Game& g, const Enemy& e, CreatureAnim& s, float sink = 0);
    void DrawHawkRig(const Game& g, const Enemy& e, CreatureAnim& s);
    void DrawCorpses(const Game& g);
    void DrawGoblinRig(const Game& g, const Enemy& e, CreatureAnim& s, float sink = 0);
    void DrawSpider(const Game& g, const Enemy& e, CreatureAnim& s, float sink = 0, float deadT = -1);
    void DrawLizardRig(const Game& g, const Enemy& e, CreatureAnim& s, float sink = 0);
    void DrawSpear(Vector3 base, Vector3 dir, float len, Color shaft);
    void DrawGolem(const Game& g, const Enemy& e);
    void DrawSentinel(const Game& g, const Enemy& e);   // Heavy3D.cpp
    void DrawTroll(const Game& g, const Enemy& e);
    void DrawShocks(const Game& g);
    void DrawRocks(const Game& g);
    // ---- skinned hero (Quaternius CC0 character + retargeted animation library)
    struct HeroAnim { std::string name; int frames = 0; float fps = 30; std::vector<Transform> pose; };
    bool heroOk = false, useHero = true;
    struct WornSurface {
        int mesh=-1;
        bool active=false;
        std::vector<float> uv;
    };
    WornSurface chestSurface, bootSurface;
    int rangerShoulder=-1, shoulderBone[2]={-1,-1};
    Matrix shoulderBind[2]{};
    Texture2D wearableTextures[3]{};
    void BuildWearableTextures();
    int heroOutfitPart=-1, heroHoodMesh=-1;
    int heroHairPart=-1, heroHeadBone=-1, heroSpineBone=-1;
    Matrix helmetBind{}, bowBackBind{};
    std::vector<Model> heroM;
    std::vector<HeroAnim> heroAnims;
    std::vector<int> heroParent;
    std::vector<std::string> heroBones;
    std::vector<Transform> hPose, hPrevPose;
    std::vector<float> heroLoopT;
    int hCur = -1; float hBlend = 1;
    std::vector<std::vector<int>> heroMap;                       // per model: model bone -> animation bone
    std::vector<std::vector<Transform>> heroModelPose;
    std::vector<ModelAnimation> heroScratch;
    std::vector<Transform*> heroFramePtr;
    std::string heroAnimName; float heroAnimT = 0, heroFadeT = 0.12f;
    std::vector<std::pair<Vector3, Vector3>> heroTrail;
    Vector3 heroHangOff{};                                  // visual offset while hanging (in front of the platform, arms reaching)
    float PlatformFrontZ(const Game& g, int col, int row, float px) const;
    Vector3 heroAimM{ 0, 0, 1 }, heroGripM{}, heroNockM{}; float heroPull = 0;
    void LoadHero();
    void UpdateHero(const Game& g);
    void DrawHero(const Game& g);
    int HeroBone(const char* n) const { for (size_t i = 0; i < heroBones.size(); ++i) if (heroBones[i] == n) return (int)i; return -1; }
    int HeroAnimId(const char* n) const { for (size_t i = 0; i < heroAnims.size(); ++i) if (heroAnims[i].name == n) return (int)i; return -1; }
    Matrix HeroRoot(const Game& g) const;
    std::vector<Model> wm;
    void BuildWolfModel();
    void DrawWolfHD(const Game& g, const Enemy& e);
};
