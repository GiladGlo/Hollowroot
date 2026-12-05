#pragma once
// Hollowroot - helpers shared by the Game*.cpp files: enemy forms, input keys, HUD layout, physics constants
#include "Game.h"
#include "Controls.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>


using world::Box;
using world::Vec;
using world::TILE;

namespace gm {

struct FormDef { const char* name; float hp, dmg, speed, scale; int xp; Color body, eye; };
// Wolf family: Base -> Evolved (+60%) -> Corrupted (+150%)
inline const FormDef WOLF[3] = {
    { "Wolf",        30, 8,  140, 1.00f, 12, { 128, 116, 104, 255 }, { 250, 220, 120, 255 } },
    { "Dire Wolf",   48, 13, 165, 1.25f, 22, {  86,  76,  98, 255 }, { 255, 150,  60, 255 } },
    { "Shadow Wolf", 75, 20, 190, 1.40f, 40, {  44,  34,  66, 255 }, { 255,  40,  60, 255 } },
};

// Goblin family: slow rock-throwers that keep their distance -> tougher Brute -> Warlord
inline const FormDef GOBLIN[3] = {
    { "Goblin",         22, 10, 55, 1.00f, 14, {  96, 140,  70, 255 }, { 255, 230, 120, 255 } },
    { "Goblin Brute",   38, 15, 60, 1.15f, 24, {  78, 112,  58, 255 }, { 255, 160,  60, 255 } },
    { "Goblin Warlord", 60, 22, 65, 1.28f, 42, { 130,  72,  58, 255 }, { 255,  60,  60, 255 } },
};
// Crystal Caves (depths 4-6) replace them: cave spiders (fast biters) and lizard men (spear throwers / stabbers)
inline const FormDef SPIDER[3] = {
    { "Cave Spider",     26, 8,  165, 1.00f, 13, {  70,  74,  92, 255 }, { 120, 255, 220, 255 } },
    { "Crystal Spider",  44, 13, 185, 1.20f, 24, {  90, 120, 160, 255 }, { 150, 220, 255, 255 } },
    { "Widow Queen",     72, 21, 205, 1.38f, 42, {  40,  24,  40, 255 }, { 255,  50,  80, 255 } },
};
inline const FormDef LIZARD[3] = {
    { "Lizard Man",      36, 12, 70, 1.00f, 18, {  70, 120,  80, 255 }, { 255, 210,  60, 255 } },
    { "Lizard Warrior",  58, 18, 76, 1.10f, 30, {  60,  96, 110, 255 }, { 255, 150,  40, 255 } },
    { "Lizard Chieftain",90, 26, 82, 1.20f, 50, { 120,  60,  50, 255 }, { 255,  60,  40, 255 } },
};
// Ruins Deep heavies: few, big and formidable. Sentinels guard the open ruins (depths 7, 9), trolls the catacombs (8).
inline const FormDef SENTINEL[3] = {
    { "Ruin Sentinel",   210, 21, 46, 1.00f, 95,  { 150, 142, 126, 255 }, { 255, 170,  70, 255 } },
    { "Bronze Sentinel", 290, 26, 50, 1.08f, 130, { 150, 112,  70, 255 }, { 255, 120,  50, 255 } },
    { "Storm Sentinel",  370, 31, 54, 1.15f, 170, {  96, 104, 124, 255 }, { 140, 200, 255, 255 } },
};
inline const FormDef TROLL[3] = {
    { "Barrow Troll",    240, 19, 72, 1.00f, 105, { 118, 128, 104, 255 }, { 255, 200,  80, 255 } },
    { "Troll Brute",     320, 24, 76, 1.08f, 140, {  96, 108,  96, 255 }, { 255, 150,  60, 255 } },
    { "Elder Troll",     410, 29, 80, 1.16f, 180, { 110,  96,  92, 255 }, { 255,  80,  60, 255 } },
};
inline const FormDef& Form(const Enemy& e) {
    static const FormDef wizard={"Skeleton Wizard",64,12,32,1.f,32,{204,191,155,255},{255,157,66,255}};
    static const FormDef king={"The Hollow King",2400,27,55,1,1000,{175,172,157,255},{255,137,49,255}};
    if(e.kind==HollowKing)return king;
    if(e.kind==SkeletonWizard)return wizard;
    const FormDef* t = e.kind == 1 ? GOBLIN : e.kind == 2 ? SPIDER : e.kind == 3 ? LIZARD : e.kind == 5 ? SENTINEL : e.kind == 6 ? TROLL : WOLF;
    return t[std::clamp(e.form, 0, 2)];
}
constexpr float ROCK_G = 760.0f;

inline bool Overlap(const Box& a, const Box& b) {
    return a.x < b.x + b.w && a.x + a.w > b.x && a.y < b.y + b.h && a.y + a.h > b.y;
}
inline float Approach(float v, float target, float step) {
    return v < target ? std::min(v + step, target) : std::max(v - step, target);
}
inline Vec Center(const Box& b) { return { b.x + b.w / 2, b.y + b.h / 2 }; }
inline const char* BiomeName(int d) {
    static const char* N[3] = { "Whispering Forest", "Crystal Caves", "Ruins Deep" };
    return N[world::Region(d)];
}

// gameplay input goes through the remappable bindings (Controls.h; CONTROLS screen)
inline bool KLeft()    { return ctl::Down(ctl::A_LEFT); }
inline bool KRight()   { return ctl::Down(ctl::A_RIGHT); }
inline bool KDown()    { return ctl::Down(ctl::A_DOWN); }
inline bool KJumpP()   { return ctl::Pressed(ctl::A_JUMP); }
inline bool KDownP()   { return ctl::Pressed(ctl::A_DOWN); }
inline bool KJumpH()   { return ctl::Down(ctl::A_JUMP); }
inline bool KAttack()  { return ctl::Pressed(ctl::A_ATTACK); }
inline bool KBow()     { return ctl::Pressed(ctl::A_BOW); }
inline bool KBowHeld() { return ctl::Down(ctl::A_BOW); }
inline bool KRoll()    { return ctl::Pressed(ctl::A_ROLL); }
inline bool KSprint()  { return ctl::Down(ctl::A_SPRINT); }
inline int  KSpell()   { for (int i = 0; i < NSPELL; ++i) if (ctl::Pressed(ctl::A_SPELL1 + i)) return i; return -1; }
inline std::string KName(int a) { return ctl::Key(a); }
inline float Dist(world::Vec a, world::Vec b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

// ---- character screen layout (virtual 640x360), shared by drawing and mouse input
constexpr int CP_X = 34, CP_Y = 14, CP_W = 572, CP_H = 330, CP_AX = CP_X + 192, CP_AW = CP_W - 204;
inline Rectangle AttrRect(int i) { return { (float)CP_AX, (float)(CP_Y + 40 + i * 42), (float)CP_AW, 38 }; }
inline Rectangle QuitBtn(int i) { return { VW / 2.0f - 92 + i * 100, 196, 84, 20 }; }   // title quit dialog: 0 quit, 1 stay
inline Rectangle TabRect(int i) { static const float x[3] = { 0, 104, 172 }, w[3] = { 98, 62, 74 }; return { CP_X + 12 + x[i], (float)CP_Y + 9, w[i], 18 }; }   // character screen tabs
// gear tab: equipped rows (0-7) on the left, bag cells (0-5) top right
inline Rectangle GearRow(int s) { return { (float)CP_X + 12, (float)(CP_Y + 46 + s * 31), 252, 28 }; }
inline Rectangle GearBtn(int k) { return { (float)(CP_X + 278 + k * 112), (float)(CP_Y + CP_H - 46), 106, 18 }; }   // gear tab: 0 equip / remove, 1 salvage
inline Rectangle BagCell(int i) { return { (float)(CP_X + 278 + i * 47), (float)CP_Y + 58, 42, 42 }; }
// skills tab: branch b, node id -> card
inline Rectangle SkillRect(int id) { const int b = id / 8, t = (id % 8) / 2, c = id % 2; return { (float)(CP_X + 14 + b * 186 + c * 88), (float)(CP_Y + 72 + t * 52), 84, 40 }; }
inline Rectangle SpellRect(int i) { return { (float)(CP_AX + i * 93), (float)(CP_Y + 264), 88, 38 }; }
inline Vector2 VMouse() {                                           // mouse in virtual HUD coordinates
    const bool view = gViewRect.width > 0;                         // the picture may be a centred / stretched part of the screen
    const float ox = view ? gViewRect.x : 0, oy = view ? gViewRect.y : 0;
    float sw = view ? gViewRect.width : (float)GetScreenWidth(), sh = view ? gViewRect.height : (float)GetScreenHeight(), s = std::min(sw / VW, sh / VH);
    Vector2 m = GetMousePosition(); m.x -= ox; m.y -= oy;
    return { (m.x - (sw - VW * s) / 2) / s, (m.y - (sh - VH * s) / 2) / s };
}
inline void DrawSpellIcon(int i, float cx, float cy, Color c, bool known) {
    switch (i) {
    case SP_FIRE: DrawCircle((int)cx + 2, (int)cy, 6, c); DrawTriangle({ cx - 9, cy }, { cx + 1, cy + 5 }, { cx + 1, cy - 5 }, c); DrawCircle((int)cx + 2, (int)cy, 3, known ? Color{ 255, 235, 150, 255 } : c); break;
    case SP_FROST: for (int k = 0; k < 3; ++k) { float a = k * PI / 3; DrawLineEx({ cx - std::cos(a) * 9, cy - std::sin(a) * 9 }, { cx + std::cos(a) * 9, cy + std::sin(a) * 9 }, 2, c); } break;
    case SP_LIGHTNING: DrawLineEx({ cx + 4, cy - 10 }, { cx - 3, cy + 1 }, 2.5f, c); DrawLineEx({ cx - 3, cy + 1 }, { cx + 3, cy - 1 }, 2.5f, c); DrawLineEx({ cx + 3, cy - 1 }, { cx - 4, cy + 10 }, 2.5f, c); break;
    case SP_ROOT: for (int k = -1; k <= 1; ++k) DrawLineBezier({ cx + k * 6, cy + 10 }, { cx + k * 3 - 2, cy - 9 }, 2, c); break;
    }
}
inline void DrawAttrIcon(int i, float cx, float cy, Color c) {
    switch (i) {
    case 0: DrawLineEx({ cx - 6, cy + 6 }, { cx + 6, cy - 6 }, 2.2f, c); DrawLineEx({ cx - 6, cy }, { cx, cy + 6 }, 2, c); DrawCircle((int)(cx - 6), (int)(cy + 6), 1.8f, c); break;   // sword
    case 1: DrawRing({ cx - 2, cy }, 6.5f, 8, -70, 70, 12, c); DrawLineEx({ cx + 0.7f, cy - 7.5f }, { cx + 0.7f, cy + 7.5f }, 1, c); DrawLineEx({ cx - 7, cy }, { cx + 8, cy }, 1.4f, c); break;   // bow
    case 2: DrawPoly({ cx, cy }, 4, 7.5f, 0, c); DrawPoly({ cx, cy }, 4, 3.5f, 0, { 230, 240, 255, 255 }); break;                                   // arcane gem
    case 3: DrawCircle((int)(cx - 3), (int)(cy - 2), 3.6f, c); DrawCircle((int)(cx + 3), (int)(cy - 2), 3.6f, c); DrawTriangle({ cx - 6.6f, cy - 1 }, { cx, cy + 7 }, { cx + 6.6f, cy - 1 }, c); break;   // heart
    default: for (int k = 0; k < 2; ++k) { float x = cx - 5 + k * 6; DrawLineEx({ x, cy - 6 }, { x + 5, cy }, 2, c); DrawLineEx({ x + 5, cy }, { x, cy + 6 }, 2, c); } break;   // speed chevrons
    }
}
inline void KeyCap(float x, float y, const char* k, bool lit) {
    DrawRectangleRounded({ x, y, 13, 13 }, 0.3f, 4, lit ? Color{ 70, 60, 34, 255 } : Color{ 40, 38, 46, 255 });
    DrawRectangleRoundedLinesEx({ x, y, 13, 13 }, 0.3f, 4, 1, lit ? Color{ 230, 190, 100, 255 } : Color{ 90, 88, 100, 255 });
    DrawText(k, (int)(x + 7 - MeasureText(k, 10) / 2.0f), (int)y + 2, 10, lit ? Color{ 255, 230, 150, 255 } : Color{ 160, 160, 170, 255 });
}

// Firebolt balance (tuned with --benchdmg): damage step per rank, burn (base + per rank seconds, dps as a share of the hit),
// rank 3+ embers (share of the hit each), rank 5 burning ground (dps as a share of the hit)
constexpr float FIRE_RANK_STEP = 0.10f, FIRE_BURN_BASE = 1.5f, FIRE_BURN_RANK = 0.2f, FIRE_BURN_DPS = 0.12f, FIRE_EMBER = 0.2f, FIRE_FIELD_DPS = 0.07f, FIRE_SPLASH = 0.4f;   // splash: share of the hit to others in the blast
// Long-range falloff (balance 2026-12-03): arrows, Firebolt and enemy throws / spells share the bow's range. Full damage up to half
// range, then a steep drop: 75% at 60%, 45% at 75%, 20% at full range; beyond it 10%. A full bow draw reaches 40% further.
constexpr float BOW_RANGE = 560.0f;
inline float RangeFalloff(float d, float R) {
    if (R <= 0) return 1.0f;
    const float t = d / R;
    if (t <= 0.5f) return 1.0f;
    if (t <= 0.6f) return 1.0f - 2.5f * (t - 0.5f);
    if (t <= 0.75f) return 0.75f - 2.0f * (t - 0.6f);
    if (t <= 1.0f) return 0.45f - 1.0f * (t - 0.75f);
    return 0.1f;
}
constexpr float MANA_PAUSE = 1.2f;   // seconds without mana regen after casting a spell
constexpr float GRAVITY = 1800.0f, JUMP_V = 635.0f, MAX_FALL = 900.0f, ARROW_G = 300.0f;

} // namespace gm
using namespace gm;
