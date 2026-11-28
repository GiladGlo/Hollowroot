// Hollowroot - 2.5D renderer: 3D world on a tilted camera, gameplay stays on the z = 0 plane.
// Lit shader with shadow mapping, fog, point lights, wind sway; bloom/vignette post-process.
#pragma once
#include "raylib.h"
#include <cstdint>
#include <string>
#include <vector>

class Game;
struct Enemy;

class Renderer {
public:
    void Init();
    void Unload();
    void Draw(Game& g);          // renders a full frame (Begin/EndDrawing inside)
    const char* shotPath = nullptr;   // if set, the next frame is saved to this file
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

    void Build(const Game& g);
    void FreeLevel();
    void ApplyShader(Shader s);
    void SetupFrame(const Game& g);
    void DrawSky(const Game& g);
    void DrawWorld(const Game& g);
    void DrawPlayer(const Game& g);
    void DrawWolf(const Game& g, const Enemy& e);
    void DrawFx(const Game& g);
    void DrawHudWorld(const Game& g, float hudScale, float offX, float offY);
    void Part(Model& m, const Matrix& t, Color c, float emissive = 0);
    Vector3 W(float px, float py, float z = 0) const;

    Shader lit{}, depthSh{}, post{};
    int locSunDir = -1, locSunCol = -1, locSkyAmb = -1, locGndAmb = -1, locView = -1, locFog = -1, locFogNear = -1,
        locFogFar = -1, locLightVP = -1, locShadowMap = -1, locShadowTexel = -1, locNumLights = -1, locLightPos = -1,
        locLightCol = -1, locEmissive = -1, locTime = -1, locPostTexel = -1, locDepthTime = -1;
    void LoadScene(int w, int h);
    void UnloadScene();

    Model cube{}, sphere{}, ring{};
    std::vector<Model> chunks, waterChunks, fgChunks, barkChunks, leafChunks, groundChunks;
    Texture2D leafTex{}, barkTex{}, groundTex{};
    Shader foliageSh{}, foliageDepth{}, groundSh{};
    struct Mush { Vector3 p; float s; Color cap; bool glow; };
    struct Pit  { float x0, x1, y; };
    struct Leaf { Vector3 p; float ph; Color c; };
    std::vector<Mush> mushrooms;
    std::vector<Pit> pits;
    std::vector<Vector3> platformGlows;
    std::vector<Leaf> leaves;
    Vector2 sunScreen{};
    std::vector<float> chunkX0;
    Model far{};
    bool built = false;
    uint32_t builtSeed = 0;
    int builtDepth = -1, levelRows = 0;

    RenderTexture2D scene{}, shadow{};
    int sceneW = 0, sceneH = 0;
    Camera3D cam{}, lightCam{};
    bool shadowPass = false;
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
    std::vector<Model> wm;
    void BuildWolfModel();
    void DrawWolfHD(const Game& g, const Enemy& e);
};
