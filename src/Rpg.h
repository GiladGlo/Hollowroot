// Hollowroot - RPG formulas (single source of truth, mirrors the game brief)
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

namespace rpg {

constexpr int kMaxLevel = 50;

// XP to go from `level` to `level + 1`: 100 * level^1.6
inline int XpToNext(int level) { return (int)std::lround(100.0 * std::pow((double)level, 1.6)); }

// Threat grows with depth and with player power beyond the depth's expected level (3 per depth)
inline float Threat(int depth, int playerLevel) {
    return depth + 0.5f * (float)std::max(0, playerLevel - 3 * depth);
}
inline int   WaveSize(float threat)      { return 3 + (int)(1.5f * threat); }
inline float EnemyMult(float threat)     { return 1.0f + 0.28f * threat; }   // enemy health (balance 2026-12-02: was 0.22, shared with damage)
inline float EnemyHitMult(float threat)  { return 1.0f + 0.25f * threat; }   // enemy damage
inline float EvolvedChance(float threat) { return std::min(0.70f, 0.08f * threat); }
inline float EliteChance(float threat)   { return std::min(0.25f, 0.02f * threat); }

inline int EnemyXp(int baseXp, int depth, int playerLevel) {
    float xp = baseXp * (1.0f + 0.15f * depth);
    if (playerLevel - 3 * depth >= 5) xp *= 0.25f;   // anti-farming
    return std::max(1, (int)std::lround(xp));
}

// Bonuses from gear and the skill tree (recomputed by Game::RecalcBonus; never saved)
struct Bonus {
    int str = 0, dex = 0, intl = 0, vit = 0, agi = 0;
    float melee = 0, ranged = 0, spell = 0;        // +fraction damage (0.10 = +10%)
    float crit = 0, critDmg = 0;                   // + crit chance, + crit multiplier
    float hp = 0, hpPct = 0, hpRegen = 0, mana = 0, manaRegen = 0, stamina = 0, move = 0;
    float armor = 0, lifesteal = 0, cdr = 0, manaCost = 0;
    float levelDmg = 0;                            // balance: +2.5% sword / bow / spell damage per hero level above 1
};

struct Stats {
    int str = 5, dex = 5, intl = 5, vit = 5, agi = 5;   // base attributes (points spent); effective = base + gear
    Bonus b;
    int S() const { return str + b.str; }
    int D() const { return dex + b.dex; }
    int I() const { return intl + b.intl; }
    int V() const { return vit + b.vit; }
    int A() const { return agi + b.agi; }
    float MaxHp() const        { return (50.0f + 10.0f * V() + b.hp) * (1.0f + b.hpPct); }   // 100 at VIT 5
    float HpRegen() const      { return 0.2f * V() + b.hpRegen; }
    float MaxMana() const      { return 35.0f + 3.0f * I() + b.mana; }          // 50 at INT 5
    float ManaRegen() const    { return (1.5f + 0.25f * I()) * (1.0f + b.manaRegen); }   // 2.75/s at INT 5
    float SpellMult() const    { return (1.0f + 0.03f * I()) * (1.0f + b.spell) * (1.0f + b.levelDmg); }
    float MeleeMult() const    { return (1.0f + 0.02f * S()) * (1.0f + b.melee) * (1.0f + b.levelDmg); }
    float RangedMult() const   { return (1.0f + 0.02f * D()) * (1.0f + b.ranged) * (1.0f + b.levelDmg); }
    float CritChance() const   { return std::min(0.75f, 0.05f + 0.005f * D() + b.crit); }
    float CritMult() const     { return 1.75f + b.critDmg; }
    float MoveSpeed() const    { return 220.0f * (1.0f + 0.01f * (A() - 5)) * (1.0f + b.move); }
    float MaxStamina() const   { return 20.0f + 2.0f * A() + b.stamina; }           // 30 at AGI 5
    float StaminaRegen() const { return 12.0f + 0.6f * A(); }           // 15/s at AGI 5
    float RollCooldown() const { return 0.45f * std::max(0.5f, 1.0f - 0.01f * (A() - 5)); }
    float Cdr() const          { return std::min(0.4f, b.cdr); }
    // armor -> damage reduction; softened by depth so deeper enemies punch through (max 65%)
    float Reduction(int depth) const { return b.armor <= 0 ? 0.0f : std::min(0.65f, b.armor / (b.armor + 40.0f + 15.0f * depth)); }
};

struct Rng {
    std::mt19937 g;
    explicit Rng(uint32_t seed) : g(seed) {}
    int   Int(int a, int b)              { return std::uniform_int_distribution<int>(a, b)(g); }
    float Float(float a = 0, float b = 1) { return std::uniform_real_distribution<float>(a, b)(g); }
    bool  Chance(float p)                { return Float() < p; }
};

} // namespace rpg
