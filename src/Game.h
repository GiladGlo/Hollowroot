// Hollowroot - game state, entities, combat, rendering (M0 prototype)
#pragma once
#include "Rpg.h"
#include "World.h"
#include "raylib.h"
#include <string>
#include <vector>

constexpr int VW = 640, VH = 360;   // virtual resolution
constexpr float BOW_DRAW = 0.16f, BOW_ANIM = 0.5f;   // bow draw time before release, whole bow animation

constexpr int NSPELL = 4, SPELL_MAX_RANK = 5;
enum Spell { SP_FIRE, SP_FROST, SP_LIGHTNING, SP_ROOT };
struct SpellDef { const char* name; float cost, cooldown; Color col; };
extern const SpellDef SPELLS[NSPELL];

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
    float mana = 50, spellCd[NSPELL] = {}, castT = 0;
    int spellRank[NSPELL] = {}, castSpell = -1;
    float peakY = 0, rollBuf = 0, novaT = 0;
    float exhaustT = 0;                                    // out of stamina: slow, no attacks / rolls / sprint / grabs
    bool sprinting = false, hanging = false;               // sprint (hold Shift), hanging from a ledge
    int hangCol = 0; float hangTop = 0, hangCd = 0, pullT = 0;              // novaT: Frost Nova wind-up before it goes off
    bool drawing = false; float drawHold = 0, charge = 0, aimAng = 0;   // bow: held draw time, 0..1 charge, aim angle (rad, up = +)                            // falling damage: highest point of the current fall; recent roll press            // rank 0 = not learned yet (scrolls teach spells)
};

struct Enemy {
    world::Box box;
    world::Vec vel;
    bool onGround = false, alive = true, elite = false;
    int uid = 0;
    int facing = -1, form = 0, lastSwingHit = -1;
    enum AI { Patrol, Chase, Windup, Lunge, Recover } ai = Patrol;
    float aiT = 0, hurtT = 0, hp = 1, maxHp = 1, dmg = 1, speed = 100, scale = 1;
    int xp = 1;
    float homeX = 0, lastHitT = 99, jumpT = 99, climbFromY = 0, stuckT = 0, stuckX = 0;
    bool climbing = false, airPush = false;
    bool dealtHit = false;
    float slowT = 0, freezeT = 0, rootT = 0, burnT = 0, burnDps = 0, burnTick = 0;   // spell status effects
    bool flying = false;                                      // the nest guardian bird
    int home = -1, bstate = 0;                                // home = climbing tree index; bstate 0 circle, 1 wind-up, 2 dive, 3 return
    float orbitA = 0, bt = 0, bcd = 0;
};

struct Arrow    { world::Vec pos, vel; float life = 2.0f, dmg = 0, charge = 0; bool crit = false; bool alive = true, stuck = false; };
struct Bolt     { world::Vec pos, vel; float life = 1.6f, dmg = 0; bool alive = true; };   // firebolt
struct Scroll   { world::Vec pos, vel; int spell = 0; bool upgrade = false; float age = 0; bool alive = true; };
struct SpellFx  { int id = 0, kind = 0; world::Vec a, b; float t = 0, life = 0.3f; std::vector<world::Vec> pts; };   // kind: Spell, or 4 = fire explosion
struct GEvent   { int id = 0, type = 0; world::Vec pos; float dir = 0; Color col{}; };   // for the renderer's particle effects
enum GEv { EV_HIT, EV_CRIT, EV_DEATH, EV_LAND, EV_ROLL, EV_BREAK, EV_JUMP };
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
    bool DebugWarpToPlatform(int k);
    bool DebugWarpToClimb(int stage);   // 0 = foot of the first climbing tree, 1 = halfway, 2 = just below the top branch   // stand on the k-th platform (screenshot tests)
    bool bot = false;          // --bot: auto-player
    bool BowFullyDrawn() const { return pl.drawing && pl.drawHold >= BOW_DRAW - 0.02f; }
    bool ArrowJustFlying() const { for (const auto& a : arrows) if (!a.stuck && a.life < 1.88f && a.life > 1.8f) return true; return false; }
    float camLift = 0;                                          // extra upward camera offset (treetops, hawk fights)
    int statFalls = 0, statClimbs = 0, statClimbFails = 0, statStuck = 0;         // enemies that walked into pits on their own (should stay 0)
    void DebugStep(int k) {                                     // test: stand next to the k-th drop of 2+ rows (not a pit)
        for (int x = 4; x + 2 < lvl.w; ++x) {
            int a = lvl.surf[x], b = lvl.surf[x + 1];
            if (a >= 0 && b >= 0 && b - a >= 2 && k-- == 0) { pl.box.x = (x - 1) * 32.0f + 7; pl.box.y = a * 32.0f - pl.box.h - 1; pl.vel = { 0, 0 }; return; }
        }
    }
    bool DebugHang() {                                          // test: hang from the left end of the first platform
        for (int x = 2; x < lvl.w; ++x) for (int y = 2; y < lvl.h; ++y)
            if (lvl.At(x, y) == world::Platform && lvl.At(x - 1, y) == world::Empty && lvl.At(x - 1, y + 1) == world::Empty) {
                pl.hanging = true; pl.hangCol = x; pl.hangTop = y * 32.0f; pl.facing = 1;
                pl.box.x = x * 32.0f - pl.box.w - 0.5f; pl.box.y = y * 32.0f - 4; pl.vel = {}; cam = { pl.box.x, pl.box.y };
                return true;
            }
        return false;
    }
    void DebugPanel() { state = State::CharPanel; pl.attrPoints = 3; }
    void DebugBoom() {                                           // test: firebolt explosion on the ground 3 tiles ahead
        Bolt b; b.pos = { pl.box.x + pl.box.w / 2 + pl.facing * 96.0f, pl.box.y + pl.box.h - 2 }; b.vel = { (float)pl.facing, 0 }; b.dmg = 0; b.life = 0.0001f;
        bolts.push_back(b);
    }
    void DebugCast(int sp) { pl.spellCd[sp] = 0; pl.mana = pl.st.MaxMana(); CastSpell(sp); }
    bool allSpells = false, debugHoldBow = false;
    bool TestLedgeGrab();                                 // self-test: fall past a ledge while holding toward it -> hang -> jump pulls up
    uint32_t fixedSeed = 0;   // debugHoldBow: tests hold the bow button    // --spells: start with every spell learned (testing)
    int statCasts[NSPELL] = {};
    void Sim(float seconds, int startDepth = 1);   // --sim: headless bot run, prints stats   // --shot: start a run next to the first wave (screenshot tests)
private:
    struct Input { bool left, right, down, jumpP, jumpH, attack, bow, roll; int spell = -1; bool bowHeld = false, sprint = false; };
    const Input* forcedInput = nullptr;                  // tests drive UpdatePlayer with fixed input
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
    void SpawnBird(int tree);
    Enemy* FindTarget(float range);                       // smart auto-aim: locked target, else the nearest enemy in front
    void CycleTarget();
    world::Vec ArrowVel(world::Vec from, float speed, const Enemy* t) const;
    void UpdateBird(Enemy& e, float dt);
    void DamageEnemy(Enemy& e, float dmg, bool crit, float knockDir, bool dot = false);
    void CastSpell(int s);
    void ReleaseNova();
    void UpdateSpells(float dt);
    void DropScroll(world::Vec at, int forceSpell = -1);
    void UpdateClimbs(float dt);
    void SpendStamina(float c);
    void Notice(const std::string& s, Color c) { msg = s; msgCol = c; msgT = 3.0f; }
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
    std::vector<Bolt> bolts;
    std::vector<Scroll> scrolls;
    std::vector<SpellFx> fx;
    std::string msg; Color msgCol{}; float msgT = 0, noManaT = 0;
    std::vector<float> crumbleT, crumbleGone;   // per lvl.crumbles: how long the player has stood on it / seconds until it grows back
    std::vector<bool> cacheOpen;                 // per lvl.climbs: treetop treasure taken
    int depthKills = 0, fxIds = 0, evIds = 0, uidNext = 0, lockUid = -1, curTarget = -1;
    std::vector<world::Vec> aimArc;
    int panelHover = -1; float panelFlash[9] = {};          // character screen: hovered card (0-4 attributes, 5-8 spells), click flash                       // predicted arrow path while drawing the bow
    std::vector<GEvent> events;
    void Event(int type, world::Vec p, float dir = 0, Color c = { 0, 0, 0, 0 }) {
        events.push_back({ ++evIds, type, p, dir, c });
        if (events.size() > 96) events.erase(events.begin(), events.begin() + 32);
    }
    bool levelScrollDropped = false;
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
