// Hollowroot - game state, entities, combat, rendering (M0 prototype)
#pragma once
#include "Rpg.h"
#include "World.h"
#include "raylib.h"
#include <string>
#include <algorithm>
#include <vector>

constexpr int VW = 640, VH = 360;   // virtual resolution
constexpr float BOW_DRAW = 0.16f, BOW_ANIM = 0.5f;   // bow draw time before release, whole bow animation

constexpr int NSPELL = 4, SPELL_MAX_RANK = 5;
enum Spell { SP_FIRE, SP_FROST, SP_LIGHTNING, SP_ROOT };
struct SpellDef { const char* name; float cost, cooldown; Color col; };
// mana cost of a spell at a rank: Firebolt costs more as it ranks up (12 + 2 per rank), the others a flat cost
extern const SpellDef SPELLS[NSPELL];
inline float SpellCost(int sp, int rank) { return sp == 0 ? 12.0f + 2.0f * (std::max(1, rank) - 1) : SPELLS[sp].cost; }
// balance: the hero level needed to hold each spell rank (rank 1 = just learn the spell)
inline int SpellRankLevel(int rank) { static const int L[SPELL_MAX_RANK + 1] = { 0, 1, 3, 6, 10, 15 }; return L[std::clamp(rank, 0, SPELL_MAX_RANK)]; }

enum class State { Title, Playing, Paused, CharPanel, Dead, Slots };   // Slots: save / load menu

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
    float hp = 100, stamina = 30, staminaDelay = 0, manaDelay = 0;   // manaDelay: mana stops regenerating for a moment after a cast
    rpg::Stats st;
    int level = 1, xp = 0, attrPoints = 0, skillPoints = 0;
    world::Vec lastSafe;
    float mana = 50, spellCd[NSPELL] = {}, castT = 0;
    int spellRank[NSPELL] = {}, castSpell = -1;
    int slot[NSPELL] = { 0, 1, 2, 3 };                     // key 1-4 -> spell (re-arranged on the character screen)
    float stepDist = 0;                                    // distance since the last footstep sound
    bool hangUnder = false;                                // hanging below a branch (Down on a branch) rather than at a ledge's side
    float peakY = 0, rollBuf = 0, novaT = 0;
    float burnT = 0, burnTick = 0;                         // set alight by lava
    float exhaustT = 0;                                    // out of stamina: slow, no attacks / rolls / sprint / grabs
    bool sprinting = false, hanging = false;               // sprint (hold Shift), hanging from a ledge
    int hangCol = 0; float hangTop = 0, hangCd = 0, pullT = 0;              // novaT: Frost Nova wind-up before it goes off
    int swordTier = 0, weaponRank = 0, emberShards = 0;     // weapons (this run): sword 1 = Flame Blade; rank +10% sword & bow (3 ember shards each, max 3)
    int fireArrows = 0, fireArrowCap = 0; bool fireOn = true;   // fire arrows: count, quiver size (refilled at the campfire); X toggles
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
    float stunT = 0, bleedT = 0, bleedDps = 0;              // rank 5: lightning stun, thorned roots bleed
    bool flying = false;                                      // the nest guardian bird
    int kind = 0;                                             // 0 wolf, 1 goblin rock-thrower, 2 cave spider, 3 lizard man, 4 Crystal Golem (lair boss), 5 Ruin Sentinel, 6 Barrow Troll
    float throwCd = 0, voiceT = 0;                            // voiceT: time until this enemy may growl / grunt again                                        // goblin: time until the next throw
    int home = -1, bstate = 0;                                // home = climbing tree index; bstate 0 circle, 1 wind-up, 2 dive, 3 return
    float orbitA = 0, bt = 0, bcd = 0;
};

struct Arrow    { world::Vec pos, vel; float life = 2.0f, dmg = 0, charge = 0; bool crit = false; bool alive = true, stuck = false, fire = false; };
struct Shock    { world::Vec pos; float dir = 1, speed = 260, life = 2.0f, dmg = 0; bool hit = false, alive = true; };   // golem shockwave running along the floor
struct Rock     { world::Vec pos, vel; float life = 3.0f, dmg = 0, spin = 0; bool alive = true; int type = 0; };   // goblin's thrown rock (type 1: lizard man's spear)
struct Bolt     { world::Vec pos, vel; float life = 1.6f, dmg = 0; bool alive = true; int rank = 1; bool shard = false; int skipUid = -1; };   // skipUid: embers spare the enemy their bolt hit   // firebolt (shard: rank 3+ split ember)
struct Scroll   { world::Vec pos, vel; int spell = 0; bool upgrade = false; float age = 0; bool alive = true; };
struct SpellFx  { int id = 0, kind = 0; world::Vec a, b; float t = 0, life = 0.3f; std::vector<world::Vec> pts; int rank = 1; bool done = false; };
enum FxKind { FX_EXPLODE = 4, FX_FIREFIELD = 5, FX_ICEFIELD = 6, FX_NOVA2 = 7 };   // kinds 0-3 are the spells themselves   // kind: Spell, or 4 = fire explosion
struct GEvent   { int id = 0, type = 0; world::Vec pos; float dir = 0; Color col{}; };   // for the renderer's particle effects
enum GEv { EV_HIT, EV_CRIT, EV_DEATH, EV_LAND, EV_ROLL, EV_BREAK, EV_JUMP };
struct Orb      { world::Vec pos, vel; int xp = 0; bool heal = false; float age = 0; bool alive = true; };
struct FloatTxt { world::Vec pos; std::string text; Color col; float t = 0; };
struct Particle { world::Vec pos, vel; float life = 0, maxLife = 1, size = 2; Color col; };

class Game {
    friend class Renderer;
    friend class Audio;
public:
    void Init();
    void Update(float dt);
    void DrawOverlay();   // HUD + menus into the active VW x VH target (world is drawn by Renderer)
    bool wantQuit = false;
    // ---- sound requests for the audio module (consumed each frame)
    struct SfxReq { std::string name; float x = 0, y = 0, vol = 1, pitch = 1; bool positional = true; };
    std::vector<SfxReq> sfxQueue;
    // volumes (0..1), set in the pause / title options and kept in settings.cfg: master, music, effects, ambience
    float vol[4] = { 0.8f, 0.6f, 1.0f, 0.8f };
    bool muted = false;
    bool unlockBlade = false, unlockFire = false;          // found at least once (settings.cfg): fire arrows turn up more often
    float WeaponMult() const { return 1.0f + 0.1f * pl.weaponRank; }
    void GiveFireArrows(int n, int cap);
    bool GiveEmberShard();                               // true when 3 shards forged a weapon rank
    void GiveFlameBlade();
    void Ignite(Enemy& e, float secs, float dps);
    bool TestFireWeapons();
    void DebugWeapons() { pl.swordTier = 1; pl.fireArrowCap = pl.fireArrows = 30; }
    int volSel = 0;                                          // selected volume row in the pause menu
    float MasterVol() const { return muted ? 0.0f : vol[0]; }
    bool combatMusic = false, titleOpts = false;
    int gfxQuality = 1;                                      // 0 Low, 1 High, 2 Ultra (F5 cycles; also in the pause menu)                                // enemies engaging the hero (music fades in the battle track)
    void LoadSettings();
    void SaveSettings();
    void UpdateVolumeMenu();
    void DrawVolumeMenu(float y);
    void Sfx(const char* n, world::Vec at, float vol = 1, float pitch = 1) { if (sfxQueue.size() < 48) sfxQueue.push_back({ n, at.x, at.y, vol, pitch, true }); }
    void SfxUi(const char* n, float vol = 1, float pitch = 1) { if (sfxQueue.size() < 48) sfxQueue.push_back({ n, 0, 0, vol, pitch, false }); }
    void DebugStartAtWave(int depth = 1);
    bool DebugWarpToPlatform(int k);
    bool DebugWarpToClimb(int stage);   // 0 = foot of the first climbing tree, 1 = halfway, 2 = just below the top branch   // stand on the k-th platform (screenshot tests)
    bool bot = false;          // --bot: auto-player
    bool BowFullyDrawn() const { return pl.drawing && pl.drawHold >= BOW_DRAW - 0.02f; }
    float EarlyEase() const { return depth <= 2 ? 1.0f : depth == 3 ? 0.5f : 0.0f; }   // balance: wolves hit softer / lunge less often at depths 1-3
    int restDepth = 0;                                    // depth of the last campfire rest (0 = none yet): where a run resumes after death
    int wakeDepth = 0;                                    // death screen choice: wake at the campfire depth or any easier one (0 = default)
    // low health: 0 above 35% HP, 0.35-0.7 in the warning band (35%..15%), 0.7-1 when critical (<15%)
    float LowHp() const {
        if (state != State::Playing && state != State::CharPanel) return 0;
        const float k = std::max(0.0f, pl.hp) / pl.st.MaxHp();
        if (k >= 0.35f || pl.hp <= 0) return 0;
        return k > 0.15f ? 0.35f + 0.35f * (0.35f - k) / 0.2f : 0.7f + 0.3f * (0.15f - k) / 0.15f;
    }
    float heartT = 0, heartPeriod = 0;
    void DebugHp(float pct) { pl.hp = pl.st.MaxHp() * pct / 100.0f; pl.st.vit = std::max(pl.st.vit, 5); }   // test: --hp N (percent)                   // heartbeat clock (drives the sound and the red pulse)
    bool HeroDead() const { return state == State::Dead; }   // runner watchdog
    bool ArrowJustFlying() const { for (const auto& a : arrows) if (!a.stuck && a.life < 1.88f && a.life > 1.8f) return true; return false; }
    float camLift = 0;                                          // extra upward camera offset (treetops, hawk fights)
    int statFalls = 0, statClimbs = 0, statClimbFails = 0, statStuck = 0;         // enemies that walked into pits on their own (should stay 0)
    void DebugAtFire(int menu) {                                // test: stand by the campfire; 1 = save menu open, 2 = load menu
        pl.box.x = campfire.x - 40; pl.box.y = campfire.y - pl.box.h - 1; pl.vel = {}; pl.facing = 1; cam = { pl.box.x, pl.box.y };
        if (menu) OpenSlots(menu == 1);
    }
    void DebugRanks(int r) { for (int i = 0; i < NSPELL; ++i) pl.spellRank[i] = std::clamp(r, 1, SPELL_MAX_RANK); }
    void DebugHangUnder() {                                     // test: hang below the branch the hero stands on
        int fr = (int)((pl.box.y + pl.box.h + 1) / 32), cx = (int)((pl.box.x + pl.box.w / 2) / 32);
        pl.hanging = true; pl.hangUnder = true; pl.hangCol = cx; pl.hangTop = fr * 32.0f; pl.box.y = pl.hangTop - 4; pl.vel = {};
    }
    void DebugGoblins(int n) { for (int i = 0; i < n; ++i) SpawnGoblin(pl.box.x + 140 + 70 * i, threat); for (auto& e : enemies) if (e.kind == 1 || e.kind == 3) e.throwCd = 0.3f + 0.5f * (e.uid % 3); }
    void DebugAtRemains(int search) { if (!remainsOk) return; pl.box.x = remains.x - 60 * remainsFacing - pl.box.w / 2; pl.box.y = remains.y - pl.box.h - 1; pl.vel = {}; pl.facing = remainsFacing > 0 ? 1 : -1; cam = { pl.box.x, pl.box.y }; enemies.erase(std::remove_if(enemies.begin(), enemies.end(), [](const Enemy& e) { return !e.flying; }), enemies.end()); if (search) SearchRemains(); }
    void DebugPause(int title) { if (title) { state = State::Title; titleOpts = true; } else state = State::Paused; }
    void DebugSwapKeys() { std::swap(pl.slot[0], pl.slot[2]); }
    void DebugNotice(const char* t) { Notice(t, { 255, 220, 120, 255 }); }
    void DebugStep(int k) {                                     // test: stand next to the k-th drop of 2+ rows (not a pit)
        for (int x = 4; x + 2 < lvl.w; ++x) {
            int a = lvl.surf[x], b = lvl.surf[x + 1];
            if (a >= 0 && b >= 0 && b - a >= 2 && k-- == 0) { pl.box.x = (x - 1) * 32.0f + 7; pl.box.y = a * 32.0f - pl.box.h - 1; pl.vel = { 0, 0 }; return; }
        }
    }
    void DebugJumpRegion();
    void DebugAtLair(int mode) {                                // test: 0 on the sinkhole bridge, 1 on the lair floor (wakes the golem), 2 golem core exposed
        if (!lvl.lair.on) return;
        const auto& L = lvl.lair;
        enemies.erase(std::remove_if(enemies.begin(), enemies.end(), [](const Enemy& e) { return e.kind != 4; }), enemies.end());
        waveDone.assign(waveDone.size(), true);
        if (mode == 0) { pl.box.x = (L.x0 + 2) * 32.0f; pl.box.y = L.bankRow * 32.0f - pl.box.h - 1; }
        else { pl.box.x = (L.x0 + 4) * 32.0f; pl.box.y = L.floorRow * 32.0f - pl.box.h - 1; }
        pl.vel = {}; pl.facing = 1; cam = { pl.box.x, pl.box.y }; pl.lastSafe = { pl.box.x, pl.box.y };
        if (mode == 2) for (auto& e : enemies) if (e.kind == 4) { e.home = 1; e.bt = 5.0f; e.bcd = 9; }
    }
    void DebugCalm() { enemies.clear(); waveDone.assign(waveDone.size(), true); }   // test: no waves
    void DebugHeavy(int k) { SpawnHeavy(pl.box.x + 230, threat, k == 6 ? 6 : 5); }   // test: a Ruin Sentinel (5) or Barrow Troll (6) ahead
    void DebugAtExit(int back) {                                // test: stand `back` columns before the exit feature
        int c = std::clamp((lvl.exitKind ? lvl.featX : (int)(lvl.exit.x / 32)) - back, 2, lvl.w - 3);
        while (c > 2 && lvl.surf[c] < 0) --c;
        pl.box.x = c * 32.0f + 7; pl.box.y = lvl.surf[c] * 32.0f - pl.box.h; pl.vel = {}; cam = { pl.box.x, pl.box.y };
        enemies.clear(); waveDone.assign(waveDone.size(), true);
    }
    void DebugWolves(int n) { for (int i = 0; i < n; ++i) SpawnWolf(pl.box.x + 150 + 60 * i, threat); }   // test: wolves (spiders in the caves) ahead
    void DebugAtSpan(bool bridge, int k) {                      // test: stand just before the k-th lava flow / bridge
        const auto& v = bridge ? lvl.bridges : lvl.lava;
        if (v.empty()) return;
        const auto& sp = v[std::clamp(k, 0, (int)v.size() - 1)];
        pl.box.x = (sp.x0 - 3) * 32.0f + 7; pl.box.y = sp.row * 32.0f - pl.box.h - 1; pl.vel = { 0, 0 }; cam = { pl.box.x, pl.box.y };
        for (int x = sp.x0 - 3; x > 0 && lvl.surf[x] < 0; --x) pl.box.x -= 32;
        if (lvl.surf[sp.x0 - 3] >= 0) pl.box.y = lvl.surf[sp.x0 - 3] * 32.0f - pl.box.h - 1;
    }
    void DebugPit(int k) {                                      // test: stand at the lip of the k-th pit
        for (int x = 4; x + 2 < lvl.w; ++x)
            if (lvl.surf[x] >= 0 && lvl.surf[x + 1] < 0 && k-- == 0) {
                pl.box.x = (x - 1) * 32.0f + 7; pl.box.y = lvl.surf[x] * 32.0f - pl.box.h - 1; pl.vel = { 0, 0 }; cam = { pl.box.x, pl.box.y }; return;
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
    bool allSpells = false, debugHoldBow = false, debugWalk = false;
    bool debugBoosted = false;                             // F9 debug: the +40 attribute points were given this run
    bool TestLedgeGrab();
    int TestExit(int d);
    bool TestBowTurn();
    void BenchWeapons();
    void TestHeavy(int d);
    int TestHeavyLedge(int d, int k);
    bool TestSaveLoad();
    bool TestRestart();
    bool TestLava();
    bool TestLairClimb();
    bool TestGolem();
    bool TestBranchDrop();                                 // self-test: fall past a ledge while holding toward it -> hang -> jump pulls up
    uint32_t fixedSeed = 0;   // debugHoldBow: tests hold the bow button    // --spells: start with every spell learned (testing)
    int statCasts[NSPELL] = {};
    void Sim(float seconds, int startDepth = 1);   // --sim: headless bot run, prints stats   // --shot: start a run next to the first wave (screenshot tests)
private:
    struct Input { bool left, right, down, jumpP, jumpH, attack, bow, roll; int spell = -1; bool bowHeld = false, sprint = false, downP = false; };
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
    void SpawnGoblin(float x, float threat);
    void UpdateGoblin(Enemy& e, float dt);
    void UpdateRocks(float dt);
    void SpawnGolem();
    void UpdateGolem(Enemy& e, float dt);
    void UpdateShocks(float dt);
    void SpawnHeavy(float x, float threat, int kind);      // Ruins Deep: 5 Ruin Sentinel (above ground), 6 Barrow Troll (catacombs)
    void UpdateSentinel(Enemy& e, float dt);
    void UpdateTroll(Enemy& e, float dt);
    bool HeavyMove(Enemy& e, float dt);                    // heavies: step hops, leap slams, thrown blocks (wind-up + flight)
    void HeavyChase(Enemy& e, float dt, int toward, bool walk, float adx, float spd);   // walk / hop steps / plan a leap or a throw
    bool heavyHint[2] = { false, false };                  // first sighting notices this depth
    float flashT = 0, thunderT = 6;                        // depth 9 storm: lightning flash (renderer reads flashT), time to the next strike
    bool ShaftBot(Input& in);                              // bot: climb the landings of the depth-8 shaft
    std::vector<Shock> shocks;
    const Enemy* Boss() const { for (const auto& e : enemies) if (e.alive && e.kind == 4 && e.home == 1) return &e; return nullptr; }
    bool lairHint = false;
    Enemy* FindTarget(float range);                       // smart auto-aim: locked target, else the nearest enemy in front
    void CycleTarget();
    world::Vec ArrowVel(world::Vec from, float speed, const Enemy* t) const;
    void UpdateBird(Enemy& e, float dt);
    void DamageEnemy(Enemy& e, float dmg, bool crit, float knockDir, bool dot = false);
    void CastSpell(int s);
    void ReleaseNova();
    void UpdateSpells(float dt);
    void DropScroll(world::Vec at, int forceSpell = -1, bool allowUpgrade = false);
    void UpdateClimbs(float dt);
    void SpendStamina(float c);
    void Notice(const std::string& s, Color c) { msg = s; msgCol = c; msgT = 3.0f; }
    void DamagePlayer(float dmg, float knockDir);
    void GainXp(int xp);
    void Burst(world::Vec p, Color c, int n, float speed);
    void Text(world::Vec p, const std::string& s, Color c);

    void DrawHud();
    // ---- campfire saves (SaveGame.cpp)
    static constexpr int NSLOT = 3;
    struct SlotInfo { bool used = false; int level = 0, depth = 0, kills = 0; std::string when; };
    SlotInfo slots[NSLOT];
    int slotSel = 0, slotConfirm = -1; bool slotSaving = false; float slotFlash = 0; State slotReturn = State::Title;
    world::Vec campfire;
    // ---- a fallen adventurer's remains, once per depth, in the lowest spot; F searches them for treasure
    world::Vec remains; bool remainsOk = false, remainsFound = false; float remainsFacing = 1;
    void PlaceRemains();
    bool NearRemains() const;
    void SearchRemains();
    void PlaceCampfire();
    bool NearCampfire() const;
    void RefreshSlots();
    bool SaveSlot(int s);
    bool LoadSlot(int s);
    void OpenSlots(bool saving);
    void UpdateSlots(float dt);
    void DrawSlots();
    float msgY = 132, msgTargetY = -1;                                       // on-screen notice line, moved away from the action
    void DrawCharPanel();

    State state = State::Title;
    world::Level lvl;
    Player pl;
    std::vector<Enemy> enemies;
    std::vector<Arrow> arrows;
    std::vector<Rock> rocks;
    std::vector<Orb> orbs;
    std::vector<Bolt> bolts;
    std::vector<Scroll> scrolls;
    std::vector<SpellFx> fx;
    std::string msg; Color msgCol{}; float msgT = 0, noManaT = 0;
    std::vector<float> crumbleT, crumbleGone;   // per lvl.crumbles: how long the player has stood on it / seconds until it grows back
    std::vector<bool> cacheOpen;                 // per lvl.climbs: treetop treasure taken
    int depthKills = 0, fxIds = 0, evIds = 0, uidNext = 0, lockUid = -1, curTarget = -1;
    std::vector<world::Vec> aimArc;
    int panelDrag = -1; Vector2 panelDragFrom{};                 // character screen: spell card being dragged (slot index)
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
