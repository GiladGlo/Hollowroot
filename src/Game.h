// Hollowroot - game state, entities, combat, rendering (M0 prototype)
#pragma once
#include "Rpg.h"
#include "Items.h"
#include "Skills.h"
#include "World.h"
#include "raylib.h"
#include "UiFont.h"
#include "HollowKingAnimation.h"
#include <string>
#include <algorithm>
#include <vector>
#include <map>

constexpr int VW = 640, VH = 360;   // virtual resolution
// Where the game picture sits on the screen (logical screen px). Width 0 = the whole window. Set by the renderer each frame:
// Borderless at a lower resolution = a centred 1:1 picture; Fullscreen at a lower resolution = drawn small, stretched to fill.
extern Rectangle gViewRect;
constexpr float BOW_DRAW = 0.16f, BOW_ANIM = 0.5f;   // bow draw time before release, whole bow animation

constexpr int NSPELL = 4, SPELL_MAX_RANK = 5;
enum Spell { SP_FIRE, SP_FROST, SP_LIGHTNING, SP_ROOT };
struct SpellDef { const char* name; float cost, cooldown; Color col; };
// mana cost of a spell at a rank: Firebolt costs more as it ranks up (12 + 2 per rank), the others a flat cost
extern const SpellDef SPELLS[NSPELL];
inline float SpellCost(int sp, int rank) { return sp == 0 ? 12.0f + 2.0f * (std::max(1, rank) - 1) : SPELLS[sp].cost; }
// balance: the hero level needed to hold each spell rank (rank 1 = just learn the spell)
inline int SpellRankLevel(int rank) { static const int L[SPELL_MAX_RANK + 1] = { 0, 1, 3, 6, 10, 15 }; return L[std::clamp(rank, 0, SPELL_MAX_RANK)]; }

enum class State { Title, Playing, Paused, CharPanel, Dead, Slots, Victory };   // Slots: save / load menu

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
    float hpRegenDelay = 0;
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
    items::Item gear[items::NGEAR], bag[items::NBAG];      // M1: equipped gear (this run) and spare finds
    uint8_t tree[skills::NSKILL] = {};                     // skill tree ranks (kept like spell ranks)
    float shield = 0, shieldT = 0, wardCd = 0, riposteT = 0; // Arcane Ward shield, Riposte window
    int castCount = 0; bool heartUsed = false;             // Overload counter; Heart of the Old Tree used this depth
    bool drawing = false; float drawHold = 0, charge = 0, aimAng = 0;   // bow: held draw time, 0..1 charge, aim angle (rad, up = +)                            // falling damage: highest point of the current fall; recent roll press            // rank 0 = not learned yet (scrolls teach spells)
};

inline constexpr float GolemAimLead = 0.25f, GolemEchoDelay = 0.70f;

inline constexpr int HollowKing = 8;
struct Enemy {
    world::Box box;
    world::Vec vel;
    bool onGround = false, alive = true, elite = false;
    int uid = 0;
    int facing = -1, form = 0, lastSwingHit = -1;
    enum AI { Patrol, Chase, Windup, Lunge, Recover, Strike } ai = Patrol;
    kinganim::Motion kingMotion;
    float aiT = 0, hurtT = 0, hp = 1, maxHp = 1, dmg = 1, speed = 100, scale = 1;
    float unseenBehind=0;
    bool pursuitArrival=false;
    int xp = 1;
    float homeX = 0, lastHitT = 99, jumpT = 99, climbFromY = 0, stuckT = 0, stuckX = 0;
    bool climbing = false, airPush = false, heldRecently = false;
    float hopT = 0; int hopDir = 0;   // goblins: keep pushing toward the step for the whole hop (the wall zeroes vel.x on contact)
    int detour = 0; float dropT = 0, leapVx = 260; int jumpKind = 0;   // jumpKind (sim stats): 1 gap leap, 2 leap up, 3 step climb, 4 drop down                         // wolves / spiders: walking to a way down to a hero below; dropping through a plank
    bool dealtHit = false;
    float slowT = 0, freezeT = 0, rootT = 0, burnT = 0, burnDps = 0, burnTick = 0;   // spell status effects
    float stunT = 0, bleedT = 0, bleedDps = 0;              // rank 5: lightning stun, thorned roots bleed
    bool flying = false;                                      // the nest guardian bird
    bool levit = false; float levitT = 0, levitCd = 0, wardFx = 0;        // skeleton wizard: levitating to re-engage (magic ward up while aloft)
    int kind = 0;                                             // 0 wolf, 1 goblin rock-thrower, 2 cave spider, 3 lizard man, 4 Crystal Golem (lair boss), 5 Ruin Sentinel, 6 Barrow Troll
    float throwCd = 0, voiceT = 0;                            // voiceT: time until this enemy may growl / grunt again                                        // goblin: time until the next throw
    int home = -1, bstate = 0;                                // home = climbing tree index; bstate 0 circle, 1 wind-up, 2 dive, 3 return
    float shardWindup = 0;  // zero until this golem makes its first throw
    bool shardAimLocked = false;
    world::Vec shardTarget;
    float shardTargetVx = 0;
    float orbitA = 0, bt = 0, bcd = 0;
};

struct Arrow    { world::Vec pos, vel; float life = 2.0f, dmg = 0, charge = 0; bool crit = false; bool alive = true, stuck = false, fire = false; int pierce = 0, nHit = 0; int hitUid[4] = { -1, -1, -1, -1 }; world::Vec origin; float range = 0; };   // range > 0: damage falls off with distance from origin
struct Loot     { world::Vec pos, vel; items::Item it; float age = 0, nagT = 0; bool alive = true; };   // gear lying on the ground
struct Shock    { world::Vec pos; float dir = 1, speed = 260, life = 2.0f, dmg = 0; bool hit = false, alive = true; };   // golem shockwave running along the floor
inline constexpr int SkeletonWizard=7, WizardFireball=4;
inline constexpr float WizardWindup=.85f;
struct Rock     { world::Vec pos, vel; float life = 3.0f, dmg = 0, spin = 0; bool alive = true; int type = 0; world::Vec origin; float range = 0, fade = 1; };   // goblin's thrown rock (type 1: lizard man's spear)
struct Bolt     { world::Vec pos, vel; float life = 1.6f, dmg = 0; bool alive = true; int rank = 1; bool shard = false; int skipUid = -1; world::Vec origin; float range = 0, fade = 1; };   // fade: dims past half range   // skipUid: embers spare the enemy their bolt hit   // firebolt (shard: rank 3+ split ember)
struct Scroll   { world::Vec pos, vel; int spell = 0; bool upgrade = false; float age = 0; bool alive = true; };
struct SpellFx  { int id = 0, kind = 0; world::Vec a, b; float t = 0, life = 0.3f; std::vector<world::Vec> pts; int rank = 1; bool done = false; };
enum FxKind { FX_EXPLODE = 4, FX_FIREFIELD = 5, FX_ICEFIELD = 6, FX_NOVA2 = 7 };   // kinds 0-3 are the spells themselves   // kind: Spell, or 4 = fire explosion
struct GEvent   { int id = 0, type = 0; world::Vec pos; float dir = 0; Color col{}; };   // for the renderer's particle effects
enum GEv { EV_HIT, EV_CRIT, EV_DEATH, EV_LAND, EV_ROLL, EV_BREAK, EV_JUMP };
struct Orb      { world::Vec pos, vel; int xp = 0; bool heal = false; float age = 0; bool alive = true; float healFraction = .15f; };
struct FloatTxt { world::Vec pos; std::string text; Color col; float t = 0; };
struct Particle { world::Vec pos, vel; float life = 0, maxLife = 1, size = 2; Color col; };

enum class DisplayMode { Windowed, Fullscreen, Borderless };

class Game {
    friend class Renderer;
    friend class Audio;
public:
    struct ThroneEncounter {
        bool active=false, ward=false, summoned=false, checkpoint=false, won=false;
        int phase=1, attack=0, combo=0, edge=0;
        float clock=0, lightning=3, death=0, crumble=0;
        struct Mark { float x=0, remaining=1.1f, flash=0; bool struck=false; };
        std::vector<Mark> marks;
    } throne;
    void EnterThroneTerrace();
    void UpdateThrone(float dt);
    void UpdateHollowKing(Enemy& e,float dt);
    bool DamageHollowKing(Enemy& e,float& damage);
    void DrawKingHud(Texture2D bar);
    void DebugKing(int phase);
    bool TestHollowKing();
    void BeginKingDemo();
    bool TestKingDemo();
    void Init();
    void Update(float dt);
    void DrawCredits();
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
    // ---- M1 RPG core: gear, skill tree
    std::vector<Loot> loot;
    int panelTab = 0, gearSel = -1, treeSel = -1;          // character screen tab: 0 character, 1 gear, 2 skills
    float newGearT = 0;                                      // HUD: "new gear [I]" flash
    int statDrops = 0, statTaken = 0, statMaxGear = 0;       // sim: gear dropped / picked up, most pieces worn at once
    uint8_t codex = 0;                                       // legendaries ever found (settings.cfg)
    void RecalcBonus();
    bool Has(int legend) const { return pl.gear[legend].Legendary(); }
    int Rank(int s) const { return pl.tree[s]; }
    int SpellRanksAbove1() const { int n = 0; for (int i = 0; i < NSPELL; ++i) n += std::max(0, pl.spellRank[i] - 1); return n; }
    float ManaCost(int sp) const { return SpellCost(sp, pl.spellRank[sp]) * std::max(0.4f, 1.0f - pl.st.b.manaCost); }
    void DropItem(world::Vec at, int minRarity = 0, float legendMult = 1.0f, int slot = -1);
    void MaybeDropGear(const Enemy& e);
    void UpdateLoot(float dt);
    bool TakeItem(const items::Item& it, bool quiet = false);   // auto-equips into an empty slot, else into the bag
    void EquipFromBag(int i);
    void Unequip(int s);
    void Salvage(int i);
    void UpdateGearTab();
    void UpdateSkillTab();
    void DrawGearTab();
    void DrawSkillTab();
    int gearDetailPage=0, gearDetailPages=1;
    bool RankSkill(int id);
    void BotSpendSkills();
    bool TestItems();
    void DebugGear(int n);
    void DebugAtStart() { EnterDepth(depth); cam = { pl.box.x + pl.box.w / 2, pl.box.y + pl.box.h / 2 }; banner = 0; enemies.clear(); }   // test: stand where the depth begins
    void NewGame();                                        // title screen ENTER: a fresh level-1 hero (death "try again" keeps progress)
    bool TestNewGame();
    bool TestPitDrops();
    bool TestStartBarrier();
    bool TestLavaCross();
    bool TestLairLedge();
    bool TestLairQuiet();
    bool TestRangeFalloff();
    bool TestWizardLevit();
    void DebugPanel(int t) { state = State::CharPanel; panelTab = std::clamp(t, 0, 2); gearSel = items::NGEAR; treeSel = skills::BL_SWEEP; pl.skillPoints = std::max(pl.skillPoints, 3); }   // test: open a tab
    void DebugLoot(int n) { for (int i = 0; i < n; ++i) DropItem({ pl.box.x + 90 + 44.0f * i, pl.box.y - 10 }, i % 4, 1.0f); }   // test: gear on the ground ahead                                   // test: n random items in the bag (+ fill the gear)
    void GiveFireArrows(int n, int cap);
    bool GiveEmberShard();                               // true when 3 shards forged a weapon rank
    void GiveFlameBlade();
    void Ignite(Enemy& e, float secs, float dps);
    bool TestFireWeapons();
    void DebugWeapons() { pl.swordTier = 1; pl.fireArrowCap = pl.fireArrows = 30; }
    int volSel = 0;                                          // selected volume row in the pause menu
    float MasterVol() const { return muted ? 0.0f : vol[0]; }
    bool combatMusic = false, titleOpts = false, titleCredits = false, quitAsk = false; int quitSel = 1;   // quitSel: 0 quit, 1 stay (the default); quitAsk: "Quit Hollowroot?" dialog on the title screen
    void DrawQuitAsk();
    bool ctlOpen = false; int ctlSel = 0, ctlCapture = -1; float ctlWait = 0; std::string ctlMsg;   // CONTROLS screen (title / pause: C)
    void OpenControls();
    void UpdateControls(float dt);
    void DrawControls();
    int gfxQuality = 1;                                      // 0 Low, 1 High, 2 Ultra (F5 cycles; also in the pause menu)                                // enemies engaging the hero (music fades in the battle track)
    DisplayMode displayMode=DisplayMode::Windowed;
    int windowWidth=1280, windowHeight=720, fullWidth=0, fullHeight=0;
    // debug / test runs (any command-line arguments): windowed 1280x720 whatever the settings; the player's own display settings are kept on save
    bool debugDisplay=false, forceDisplay=false; DisplayMode userDisplayMode=DisplayMode::Windowed; int userWinW=1280, userWinH=720, userFullW=0, userFullH=0;   // forceDisplay: --display test run
    void ApplyDisplay(DisplayMode target);
    void ChangeDisplayMode(DisplayMode mode);
    void StepResolution(int delta);
    bool GameResolution(int& w, int& h) const;              // Fullscreen / Borderless: the chosen game resolution when it's below the screen's
    void LoadSettings();
    void SaveSettings();
    void UpdateVolumeMenu();
    void DrawVolumeMenu(float y);
    void Sfx(const char* n, world::Vec at, float volume = 1, float pitch = 1) { if (sfxQueue.size() < 48) sfxQueue.push_back({ n, at.x, at.y, volume, pitch, true }); }
    void SfxUi(const char* n, float volume = 1, float pitch = 1) { if (sfxQueue.size() < 48) sfxQueue.push_back({ n, 0, 0, volume, pitch, false }); }
    void DebugStartAtWave(int depth = 1);
    bool DebugWarpToPlatform(int k);
    bool DebugWarpToClimb(int stage);   // 0 = foot of the first climbing tree, 1 = halfway, 2 = just below the top branch   // stand on the k-th platform (screenshot tests)
    bool bot = false;          // --bot: auto-player
    bool BowFullyDrawn() const { return pl.drawing && pl.drawHold >= BOW_DRAW - 0.02f; }
    float RegularHit() const { return depth >= 4 ? 1.2f : 1.0f; }   // balance: regular enemies hit 20% harder from the Crystal Caves on
    float EarlyEase() const { return depth <= 2 ? 1.0f : depth == 3 ? 0.5f : 0.0f; }   // balance: wolves hit softer / lunge less often at depths 1-3
    int restDepth = 0;                                    // depth of the last campfire rest (0 = none yet): where a run resumes after death
    int wakeDepth = 0;                                    // death screen choice: wake at the campfire depth or any easier one (0 = default)
    // low health: 0 above 35% HP, 0.35-0.7 in the warning band (35%..15%), 0.7-1 when critical (<15%)
    bool weakHit = false;                                    // the next DamageEnemy number is a long-range (weakened) hit: drawn small and grey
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
    int statLava = 0;                                       // sim: enemies that walked / jumped into lava on their own (should stay 0)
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
    void DebugPause(int title) { if (title == 7) { state = State::Title; quitAsk = true; return; } if (title == 6) { DebugAtFire(1); return; } if (title == 5) { state = State::Title; return; } if (title == 3 || title == 4) { state = title == 3 ? State::Title : State::Paused; ctlOpen = true; } else if (title) { state = State::Title; (title == 2 ? titleCredits : titleOpts) = true; } else state = State::Paused; }   // 1 sound options, 2 credits, 3 title controls, 4 pause controls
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
    // ---- debug console (~): typed commands replace the old F-key debug shortcuts (GameConsole.cpp)
    bool consoleOpen = false, showFps = false;
    std::string conInput;
    std::vector<std::pair<std::string, Color>> conLog;
    std::vector<std::string> conHist;
    int conHistIdx = -1;
    float conBlink = 0;
    mutable int reqToggle = 0;                            // console -> renderer: 1 painted sprites, 2 3D hero, 4 heat haze
    bool reqShot = false;                                 // console -> main loop: full-resolution screenshot
    void ConLog(const std::string& s, Color c = { 220, 220, 220, 255 });
    void UpdateConsole();
    void DrawConsole();
    void RunCommand(const std::string& line);
    bool debugBoosted = false;                             // F9 debug: the +40 attribute points were given this run
    bool TestLedgeGrab();
    bool TestGoblinStep(int step);
    int TestExit(int d);
    bool TestBowTurn();
    bool TestLineOfSight();
    void BalanceReport();                                  // --balance: hits to kill / to die per depth (balance.txt)
    void SimGear(int d);
    std::map<std::string, int> stuckSpots; std::map<std::string, std::string> stuckWhere;                 // --sim: where chasing enemies stood still (depth / column / kind)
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
    Input KingBotInput(float dt);
    int LedgeAhead(const Enemy& e, int dir) const;
    float botT = 0;
    void StartRun();
    void EnterDepth(int depth);
    void UpdatePlayer(float dt);
    void UpdateEnemies(float dt);
    void UpdateProjectiles(float dt);
    void UpdatePursuit(float dt);
    Camera3D pursuitCamera{};
    int pursuitWidth=0,pursuitHeight=0;
    float pursuitLeft=0,pursuitRight=0,pursuitCooldown=0;
    bool wizardIntroComplete=false;
    void UpdateWaves();
    void SpawnWolf(float x, float threat);
    void SpawnBird(int tree);
    void PlaceWizardEncounter();
    void SpawnWizard(world::Vec feet,float threat);
    void UpdateWizard(Enemy& e,float dt);
    void SpawnGoblin(float x, float threat,bool surfaceGoblin=false);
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
    void ShowHeavyHint(const Enemy& e);
    bool heavyNotice = false;
    bool heavyHint[2] = { false, false };                  // first sighting notices this depth
    float flashT = 0, thunderT = 6;                        // depth 9 storm: lightning flash (renderer reads flashT), time to the next strike
    bool ShaftBot(Input& in);                              // bot: climb the landings of the depth-8 shaft
    std::vector<Shock> shocks;
    const Enemy* Boss() const { for (const auto& e : enemies) if (e.alive && e.kind == 4 && e.home == 1) return &e; return nullptr; }
    bool lairHint = false, lairStir = false;              // lairStir: the golem's rumble as the hero nears its bridge
    bool GolemWaiting() const { if (!lvl.lair.on) return false; for (const auto& e : enemies) if (e.alive && e.kind == 4) return true; return false; }   // the lair's guardian still lives
    Enemy* FindTarget(float range);
    world::Vec SafeDrop(world::Vec p) const;               // nearest solid ground (not a pit, not lava) to x, for drops that fell out of reach
    void PitDeath(Enemy& e, bool credit);                  // an enemy fell into a pit: if the hero sent it there, it dies at the pit's lip so its drops can be collected
    bool LineClear(world::Vec a, world::Vec b, float skip = 0) const;
    bool HeroInLair() const {                               // down in the golem's pit (below the bridge): no waves; the fight is the golem's alone
        if (!lvl.lair.on) return false;
        const int c = (int)((pl.box.x + pl.box.w / 2) / 32), feet = (int)((pl.box.y + pl.box.h - 2) / 32);
        return lvl.InLair(c) && feet > lvl.lair.bankRow;
    }   // no solid ground, branch or platform between a and b (skip: ignore the first px)                       // smart auto-aim: locked target, else the nearest enemy in front
    void CycleTarget();
    world::Vec ArrowVel(world::Vec from, float speed, const Enemy* t) const;
    void UpdateBird(Enemy& e, float dt);
    void DamageEnemy(Enemy& e, float dmg, bool crit, float knockDir, bool dot = false, bool magic = false);   // magic: spell damage (the levitating wizard's ward soaks most of it)
    void CastSpell(int s);
    void ReleaseNova();
    void UpdateSpells(float dt);
    void DropScroll(world::Vec at, int forceSpell = -1, bool allowUpgrade = false);
    void UpdateClimbs(float dt);
    void SpendStamina(float c);
    void Notice(const std::string& s, Color c) { heavyNotice = false; msg = s; msgCol = c; msgT = 3.0f; }
    void DamagePlayer(float dmg, float knockDir);
    void GainXp(int xp);
    void Burst(world::Vec p, Color c, int n, float speed);
    void Text(world::Vec p, const std::string& s, Color c);

    void DrawHud();
    // ---- campfire saves (SaveGame.cpp)
    static constexpr int NSLOT = 3;
    struct SlotInfo { bool used = false; int level = 0, depth = 0, kills = 0; std::string when; };
    SlotInfo slots[NSLOT];
    int slotSel = 0, slotConfirm = -1, slotDelete = -1; bool slotSaving = false; float slotFlash = 0; State slotReturn = State::Title;
    world::Vec campfire;
    // ---- a fallen adventurer's remains, once per depth, in the lowest spot; F searches them for treasure
    world::Vec remains; bool remainsOk = false, remainsFound = false; float remainsFacing = 1;
    // searching them releases the adventurer's soul: a ~8 s scene (glow, whisper, crumble, soul rising into a beam of light)
    // that plays in the background - it never pauses or blocks play. releaseT = seconds since the release, -1 none, -2 done.
    float releaseT = -1;
    int blessDepth = -1;                    // Soul's Blessing: +10% XP for the rest of this depth
    static constexpr float RELEASE_LEN = 8.0f;
    bool Blessed() const { return blessDepth == depth; }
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
    double menuPanSeconds = 0;
    void UpdateMenuCamera(float dt);
    float shake = 0, banner = 0, time = 0, hitStop = 0;
};
