// Hollowroot - game state, entities, combat, rendering (M0 prototype)
#pragma once
#include "Rpg.h"
#include "World.h"
#include "raylib.h"
#include <string>
#include <vector>

constexpr int VW = 640, VH = 360;   // virtual resolution
constexpr float BOW_DRAW = 0.16f, BOW_ANIM = 0.5f;   // bow draw time before release, whole bow animation

enum class State { Title, Playing, Paused, CharPanel, Dead };

struct Player {
    world::Box box{ 0, 0, 18, 38 };
    world::Vec vel;
    bool onGround = false;
    int facing = 1;
    float coyote = 0, jumpBuf = 0, dropT = 0;
    float rollT = 0, rollCd = 0;
    float attackT = 0, comboWindow = 0; int combo = 0, swingId = 0;
    float bowCd = 0, bowAnim = 0, drawT = 0;
    float invuln = 0, hurtFlash = 0;
    float hp = 100, stamina = 30, staminaDelay = 0;
    rpg::Stats st;
    int level = 1, xp = 0, attrPoints = 0, skillPoints = 0;
    world::Vec lastSafe;
};

struct Enemy {
    world::Box box;
    world::Vec vel;
    bool onGround = false, alive = true, elite = false;
    int facing = -1, form = 0, lastSwingHit = -1;
    enum AI { Patrol, Chase, Windup, Lunge, Recover } ai = Patrol;
    float aiT = 0, hurtT = 0, hp = 1, maxHp = 1, dmg = 1, speed = 100, scale = 1;
    int xp = 1;
    float homeX = 0, lastHitT = 99, jumpT = 99, climbFromY = 0, stuckT = 0, stuckX = 0;
    bool climbing = false, airPush = false;
    bool dealtHit = false;
};

struct Arrow    { world::Vec pos, vel; float life = 2.0f, dmg = 0; bool crit = false; bool alive = true, stuck = false; };
struct Orb      { world::Vec pos, vel; int xp = 0; bool heal = false; float age = 0; bool alive = true; };
struct FloatTxt { world::Vec pos; std::string text; Color col; float t = 0; };
struct Particle { world::Vec pos, vel; float life = 0, maxLife = 1, size = 2; Color col; };

class Game {
    friend class Renderer;
public:
    void Init();
    void Update(float dt);
    void DrawOverlay();   // HUD + menus into the active VW x VH target (world is drawn by Renderer)
    bool wantQuit = false;
    void DebugStartAtWave(int depth = 1);
    bool DebugWarpToPlatform(int k);   // stand on the k-th platform (screenshot tests)
    bool bot = false;          // --bot: auto-player
    bool BowFullyDrawn() const { return pl.drawT > 0 && pl.drawT < 0.03f; }
    bool ArrowJustFlying() const { for (const auto& a : arrows) if (!a.stuck && a.life < 1.88f && a.life > 1.8f) return true; return false; }
    int statFalls = 0, statClimbs = 0, statClimbFails = 0, statStuck = 0;         // enemies that walked into pits on their own (should stay 0)
    void Sim(float seconds, int startDepth = 1);   // --sim: headless bot run, prints stats   // --shot: start a run next to the first wave (screenshot tests)
private:
    struct Input { bool left, right, down, jumpP, jumpH, attack, bow, roll; };
    Input BotInput(float dt);
    int LedgeAhead(const Enemy& e, int dir) const;
    float botT = 0;
    void StartRun();
    void EnterDepth(int depth);
    void UpdatePlayer(float dt);
    void UpdateEnemies(float dt);
    void UpdateProjectiles(float dt);
    void UpdateWaves();
    void SpawnWolf(float x, float threat);
    void DamageEnemy(Enemy& e, float dmg, bool crit, float knockDir);
    void DamagePlayer(float dmg, float knockDir);
    void GainXp(int xp);
    void Burst(world::Vec p, Color c, int n, float speed);
    void Text(world::Vec p, const std::string& s, Color c);

    void DrawHud();
    void DrawCharPanel();

    State state = State::Title;
    world::Level lvl;
    Player pl;
    std::vector<Enemy> enemies;
    std::vector<Arrow> arrows;
    std::vector<Orb> orbs;
    std::vector<FloatTxt> texts;
    std::vector<Particle> parts;
    std::vector<bool> waveDone;
    rpg::Rng rng{ 1 };
    uint32_t runSeed = 1;
    int depth = 1, kills = 0, lostXp = 0;
    float threat = 1;
    world::Vec cam;
    float shake = 0, banner = 0, time = 0, hitStop = 0;
};
