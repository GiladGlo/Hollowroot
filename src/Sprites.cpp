// Hollowroot - HD-2D sprites: painted sprite sheets drawn as lit, shadow-casting billboards in the 3D world.
// Sheets live in assets/sprites/<name>.png + <name>.anim. Missing sheets fall back to the 3D characters (F3 toggles).
#include "Render3D.h"
#include "Game.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace {

const char* SPRITE_VS = R"(#version 330
in vec3 vertexPosition; in vec2 vertexTexCoord;
uniform mat4 mvp; uniform mat4 matModel; uniform vec4 uvRect;
out vec3 fragPos; out vec2 fragTexCoord; out vec3 fragNormal;
void main() {
    fragPos = (matModel * vec4(vertexPosition, 1.0)).xyz;
    fragTexCoord = uvRect.xy + vertexTexCoord * uvRect.zw;
    fragNormal = normalize(mat3(matModel) * vec3(0.0, 0.0, 1.0));
    gl_Position = mvp * vec4(vertexPosition, 1.0);
})";

const char* SPRITE_FS = R"(#version 330
in vec3 fragPos; in vec2 fragTexCoord; in vec3 fragNormal;
uniform sampler2D texture0; uniform vec4 colDiffuse;
uniform vec3 sunDir; uniform vec3 sunColor; uniform vec3 skyAmb; uniform vec3 groundAmb;
uniform vec3 fogColor; uniform float fogNear; uniform float fogFar; uniform vec3 viewPos;
uniform mat4 lightVP; uniform sampler2D shadowMap; uniform float shadowTexel;
uniform int numLights; uniform vec4 lightPos[16]; uniform vec4 lightCol[16];
uniform float flash;
out vec4 finalColor;
float Shadow() {
    vec4 lp = lightVP * vec4(fragPos, 1.0);
    lp.xyz /= lp.w; lp.xyz = lp.xyz * 0.5 + 0.5;
    if (lp.x < 0.0 || lp.x > 1.0 || lp.y < 0.0 || lp.y > 1.0 || lp.z > 1.0) return 1.0;
    float s = 0.0;
    for (int x = -2; x <= 2; x++)
        for (int y = -2; y <= 2; y++)
            s += (lp.z - 0.004 > texture(shadowMap, lp.xy + vec2(x, y) * shadowTexel).r) ? 0.0 : 1.0;
    return s / 25.0;
}
void main() {
    vec4 tex = texture(texture0, fragTexCoord);
    if (tex.a < 0.5) discard;
    vec3 base = tex.rgb * colDiffuse.rgb;
    float ndl = max(dot(normalize(fragNormal), -sunDir), 0.0);
    vec3 light = mix(groundAmb, skyAmb, 0.65) + sunColor * (0.55 + 0.45 * ndl) * Shadow();
    for (int i = 0; i < numLights; i++) {
        float l = length(lightPos[i].xyz - fragPos);
        float att = clamp(1.0 - l / lightPos[i].w, 0.0, 1.0);
        light += lightCol[i].rgb * lightCol[i].a * att * att * 0.8;
    }
    vec3 col = 1.0 - exp(-base * light * 1.4);
    col = mix(col, vec3(1.0), flash);
    float low = clamp((1.5 - fragPos.y) / 8.0, 0.0, 1.0);
    col *= 1.0 - low * 0.7;
    float fog = clamp((length(viewPos - fragPos) - fogNear) / (fogFar - fogNear), 0.0, 1.0);
    finalColor = vec4(mix(col, fogColor, fog), 1.0);
})";

const char* SPRITE_DEPTH_FS = R"(#version 330
in vec2 fragTexCoord;
uniform sampler2D texture0;
out vec4 finalColor;
void main() {
    if (texture(texture0, fragTexCoord).a < 0.5) discard;
    finalColor = vec4(1.0);
})";

Mesh QuadMesh() {
    // unit quad: x 0..1 to the right, y 0..-1 downward (image space), facing +z
    const float pos[] = { 0, 0, 0,  0, -1, 0,  1, -1, 0,   0, 0, 0,  1, -1, 0,  1, 0, 0 };
    const float uv[]  = { 0, 0,     0, 1,      1, 1,       0, 0,     1, 1,      1, 0 };
    Mesh m{};
    m.vertexCount = 6;
    m.triangleCount = 2;
    m.vertices = (float*)MemAlloc(sizeof pos);
    m.texcoords = (float*)MemAlloc(sizeof uv);
    m.normals = (float*)MemAlloc(sizeof pos);
    std::memcpy(m.vertices, pos, sizeof pos);
    std::memcpy(m.texcoords, uv, sizeof uv);
    for (int i = 0; i < 6; ++i) { m.normals[i * 3] = 0; m.normals[i * 3 + 1] = 0; m.normals[i * 3 + 2] = 1; }
    UploadMesh(&m, false);
    return m;
}

struct AnimDef { const char* name; int frames; float fps; };
const AnimDef PLAYER_ANIMS[] = { { "idle", 6, 6 }, { "run", 8, 12 }, { "jump", 2, 4 }, { "attack1", 5, 18 }, { "attack2", 5, 18 },
                                 { "attack3", 6, 17 }, { "bow", 4, 9 }, { "roll", 6, 20 }, { "hurt", 2, 10 } };
const AnimDef WOLF_ANIMS[] = { { "idle", 4, 4 }, { "run", 6, 13 }, { "windup", 3, 9 }, { "lunge", 3, 10 }, { "hurt", 2, 10 } };

} // namespace

const Renderer::Anim* Renderer::Sheet::Find(const char* n) const {
    for (const auto& a : anims) if (a.first == n) return &a.second;
    return nullptr;
}

bool Renderer::LoadSheet(Sheet& s, const std::string& base) {
    std::string animPath = base + ".anim", pngPath = base + ".png";
    if (!FileExists(animPath.c_str()) || !FileExists(pngPath.c_str())) return false;
    char* txt = LoadFileText(animPath.c_str());
    if (!txt) return false;
    std::istringstream in(txt);
    UnloadFileText(txt);
    std::string line;
    s.anims.clear();
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        ls >> key;
        if (key == "cell") ls >> s.cw >> s.ch;
        else if (key == "pivot") ls >> s.pivX >> s.pivY;
        else if (key == "upp") ls >> s.upp;
        else if (key == "anim") { std::string n; Anim a{}; ls >> n >> a.row >> a.frames >> a.fps; if (a.frames > 0) s.anims.push_back({ n, a }); }
    }
    s.tex = LoadTexture(pngPath.c_str());
    if (s.tex.id == 0) return false;
    GenTextureMipmaps(&s.tex);
    SetTextureFilter(s.tex, TEXTURE_FILTER_TRILINEAR);
    SetTextureWrap(s.tex, TEXTURE_WRAP_CLAMP);
    s.ok = !s.anims.empty();
    return s.ok;
}

void Renderer::InitSprites() {
    spriteSh = LoadShaderFromMemory(SPRITE_VS, SPRITE_FS);
    spriteDepth = LoadShaderFromMemory(SPRITE_VS, SPRITE_DEPTH_FS);
    quad = LoadModelFromMesh(QuadMesh());
    quad.materials[0].shader = spriteSh;
    const std::string bases[2] = { std::string(GetApplicationDirectory()) + "assets/sprites/", "assets/sprites/" };
    for (const auto& b : bases) {
        if (!sPlayer.ok) LoadSheet(sPlayer, b + "player");
        for (int f = 0; f < 3; ++f) if (!sWolf[f].ok) LoadSheet(sWolf[f], b + "wolf" + std::to_string(f));
    }
    TraceLog(LOG_INFO, "SPRITES: player %s, wolf %d/%d/%d", sPlayer.ok ? "loaded" : "3D fallback", sWolf[0].ok, sWolf[1].ok, sWolf[2].ok);
}

void Renderer::UnloadSprites() {
    if (sPlayer.ok) UnloadTexture(sPlayer.tex);
    for (auto& s : sWolf) if (s.ok) UnloadTexture(s.tex);
    UnloadModel(quad);
    UnloadShader(spriteSh);
    UnloadShader(spriteDepth);
}

void Renderer::SetFrameUniforms(Shader s, const float* sun, const float* sunCol, const float* sky, const float* gnd, const float* fog,
                                      float fogNear, float fogFar, float texel, int nl, const Vector4* lp, const Vector4* lc) {
    auto U = [&](const char* n, const void* v, int type) { SetShaderValue(s, GetShaderLocation(s, n), v, type); };
    U("sunDir", sun, SHADER_UNIFORM_VEC3);
    U("sunColor", sunCol, SHADER_UNIFORM_VEC3);
    U("skyAmb", sky, SHADER_UNIFORM_VEC3);
    U("groundAmb", gnd, SHADER_UNIFORM_VEC3);
    U("fogColor", fog, SHADER_UNIFORM_VEC3);
    U("viewPos", &cam.position, SHADER_UNIFORM_VEC3);
    U("fogNear", &fogNear, SHADER_UNIFORM_FLOAT);
    U("fogFar", &fogFar, SHADER_UNIFORM_FLOAT);
    U("shadowTexel", &texel, SHADER_UNIFORM_FLOAT);
    U("numLights", &nl, SHADER_UNIFORM_INT);
    if (nl) {
        SetShaderValueV(s, GetShaderLocation(s, "lightPos"), lp, SHADER_UNIFORM_VEC4, nl);
        SetShaderValueV(s, GetShaderLocation(s, "lightCol"), lc, SHADER_UNIFORM_VEC4, nl);
    }
}

void Renderer::DrawSprite(const Sheet& s, const char* anim, float t01, bool loopByFps, float time, Vector3 feet, int facing, float flash, float scale) {
    const Anim* a = s.Find(anim);
    if (!a) a = s.Find("idle");
    if (!a) return;
    int fr = loopByFps ? (int)(std::max(0.0f, time) * a->fps) % a->frames : std::clamp((int)(t01 * a->frames), 0, a->frames - 1);
    float tw = (float)s.tex.width, th = (float)s.tex.height;
    float uvr[4] = { fr * s.cw / tw, a->row * s.ch / th, s.cw / tw, s.ch / th };
    if (facing < 0) { uvr[0] += uvr[2]; uvr[2] = -uvr[2]; }
    Shader sh = shadowPass ? spriteDepth : spriteSh;
    SetShaderValue(sh, GetShaderLocation(sh, "uvRect"), uvr, SHADER_UNIFORM_VEC4);
    if (!shadowPass) SetShaderValue(spriteSh, GetShaderLocation(spriteSh, "flash"), &flash, SHADER_UNIFORM_FLOAT);
    float u = s.upp * scale;
    float yaw = std::atan2(cam.position.x - feet.x, cam.position.z - feet.z);
    Matrix m = MatrixMultiply(MatrixScale(s.cw * u, s.ch * u, 1), MatrixTranslate(-s.pivX * u, s.pivY * u, 0));
    m = MatrixMultiply(MatrixMultiply(m, MatrixRotateY(yaw)), MatrixTranslate(feet.x, feet.y, feet.z + 0.05f));
    quad.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = s.tex;
    quad.transform = m;
    DrawModel(quad, { 0, 0, 0 }, 1.0f, WHITE);
}

// ------------------------------------------------------------------ pose-reference baking

void Renderer::BakePoseRefs(const Game& g, const char* outDir) {
    const int CELL = 256, SS = 512;              // render at 2x, downscale for clean edges
    const float ORTHO = 2.2f, FEET_Y = 1.0f;     // world units visible per cell; camera centre height
    const float pivY = CELL * 0.5f + FEET_Y / ORTHO * CELL, upp = ORTHO / CELL;
    std::string dir(outDir);
    MakeDirectory((dir + "/strips").c_str());

    RenderTexture2D rt = LoadRenderTexture(SS, SS);
    Camera3D oc{};
    oc.position = { 0, FEET_Y, 10 };
    oc.target = { 0, FEET_Y, 0 };
    oc.up = { 0, 1, 0 };
    oc.fovy = ORTHO;
    oc.projection = CAMERA_ORTHOGRAPHIC;
    cam = oc;

    // neutral studio light, no fog, empty shadow map
    Vector3 sd = Vector3Normalize({ 0.35f, -0.7f, -0.6f }), sc = { 1.0f, 0.97f, 0.92f }, sky = { 0.5f, 0.52f, 0.58f }, gnd = { 0.3f, 0.27f, 0.24f };
    float fn = 1000, ff = 2000; int nl = 0;
    SetShaderValue(lit, locSunDir, &sd, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSunCol, &sc, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locSkyAmb, &sky, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locGndAmb, &gnd, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locView, &oc.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(lit, locFogNear, &fn, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, locFogFar, &ff, SHADER_UNIFORM_FLOAT);
    SetShaderValue(lit, locNumLights, &nl, SHADER_UNIFORM_INT);
    SetShaderValueMatrix(lit, locLightVP, MatrixIdentity());
    BeginTextureMode(shadow); ClearBackground(WHITE); EndTextureMode();
    ApplyShader(lit);
    shadowPass = false;
    const bool keepSprites = useSprites;
    useSprites = false;
    const int keepRows = levelRows;
    levelRows = 0;
    frameDt = 0;
    playerYaw = -20;

    Game fake = g;
    fake.state = State::Playing;

    auto RenderCell = [&](auto&& drawFn) {
        BeginTextureMode(rt);
        ClearBackground(BLANK);
        BeginMode3D(oc);
        rlEnableShader(lit.id);
        int slot = 10;
        rlActiveTextureSlot(slot);
        rlEnableTexture(shadow.depth.id);
        rlSetUniform(locShadowMap, &slot, SHADER_UNIFORM_INT, 1);
        rlActiveTextureSlot(0);
        curEmissive = -1;
        drawFn();
        EndMode3D();
        EndTextureMode();
        Image im = LoadImageFromTexture(rt.texture);
        ImageFlipVertical(&im);
        ImageResize(&im, CELL, CELL);
        return im;
    };
    auto WriteSheet = [&](const std::string& nameS, const AnimDef* defs, int n, auto&& poseFn) {
        const char* name = nameS.c_str();
        int maxF = 0;
        for (int i = 0; i < n; ++i) maxF = std::max(maxF, defs[i].frames);
        Image sheet = GenImageColor(CELL * maxF, CELL * n, BLANK);
        std::string anim = TextFormat("# Hollowroot sprite sheet: %s\ncell %d %d\npivot %d %d\nupp %.7f\n", name, CELL, CELL, CELL / 2, (int)pivY, upp);
        for (int r = 0; r < n; ++r) {
            Image strip = GenImageColor(CELL * defs[r].frames, CELL, BLANK);
            for (int f = 0; f < defs[r].frames; ++f) {
                Image im = RenderCell([&] { poseFn(defs[r].name, f, defs[r].frames); });
                ImageDraw(&sheet, im, { 0, 0, (float)CELL, (float)CELL }, { (float)(f * CELL), (float)(r * CELL), (float)CELL, (float)CELL }, WHITE);
                ImageDraw(&strip, im, { 0, 0, (float)CELL, (float)CELL }, { (float)(f * CELL), 0, (float)CELL, (float)CELL }, WHITE);
                UnloadImage(im);
            }
            ExportImage(strip, TextFormat("%s/strips/%s_%s.png", outDir, name, defs[r].name));
            UnloadImage(strip);
            anim += TextFormat("anim %s %d %d %.1f\n", defs[r].name, r, defs[r].frames, defs[r].fps);
        }
        ExportImage(sheet, TextFormat("%s/%s.png", outDir, name));
        SaveFileText(TextFormat("%s/%s.anim", outDir, name), const_cast<char*>(anim.c_str()));
        UnloadImage(sheet);
    };

    // ---- player
    WriteSheet("player", PLAYER_ANIMS, (int)(sizeof PLAYER_ANIMS / sizeof *PLAYER_ANIMS), [&](const char* an, int f, int n) {
        Player p;
        p.box.x = -p.box.w / 2; p.box.y = -p.box.h;
        p.facing = 1; p.onGround = true; p.invuln = 0;
        float t = (f + 0.5f) / n;
        std::string a(an);
        runPhase = 0;
        if (a == "run") { p.vel.x = 220; runPhase = 2 * PI * f / n; }
        else if (a == "jump") { p.onGround = false; p.vel.y = f == 0 ? -300.0f : 300.0f; }
        else if (a.rfind("attack", 0) == 0) { p.combo = a.back() - '0'; p.attackT = (p.combo == 3 ? 0.36f : 0.28f) * (1 - t); }
        else if (a == "bow") { p.bowAnim = BOW_ANIM * (1 - t * 0.6f); }
        else if (a == "roll") { p.rollT = 0.30f * (1 - t); }
        else if (a == "hurt") { p.onGround = false; p.vel.y = -200; p.vel.x = -100; }
        fake.pl = p;
        fake.time = f * 0.17f;
        playerYaw = -20;
        UpdateCape(fake);
        DrawPlayer(fake);
    });
    // ---- wolves (one sheet per form, baked at scale 1; the game scales evolved forms)
    for (int form = 0; form < 3; ++form) {
        WriteSheet("wolf" + std::to_string(form), WOLF_ANIMS, (int)(sizeof WOLF_ANIMS / sizeof *WOLF_ANIMS), [&](const char* an, int f, int n) {
            Enemy e;
            e.form = form; e.scale = 1; e.facing = 1;
            e.box = { -15, -20, 30, 20 };
            e.ai = Enemy::Recover;
            std::string a(an);
            float t = (f + 0.5f) / n;
            fake.time = 0;
            if (a == "run") { e.vel.x = 150; fake.time = (2 * PI * f / n + 0.75f) / 14.0f; }
            else if (a == "idle") fake.time = f * (2 * PI / 6) / n;
            else if (a == "windup") { e.ai = Enemy::Windup; e.aiT = 0.35f * (1 - t); fake.time = 0.075f; }
            else if (a == "lunge") { e.ai = Enemy::Lunge; e.aiT = 0.3f * (1 - t); e.vel.x = 300; }
            DrawWolf(fake, e);
        });
    }
    glows.clear();
    trails.clear();
    UnloadRenderTexture(rt);
    useSprites = keepSprites;
    levelRows = keepRows;
    TraceLog(LOG_INFO, "BAKE: pose references written to %s", outDir);
}
