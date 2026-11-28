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
inline float EnemyMult(float threat)     { return 1.0f + 0.22f * threat; }
inline float EvolvedChance(float threat) { return std::min(0.70f, 0.08f * threat); }
inline float EliteChance(float threat)   { return std::min(0.25f, 0.02f * threat); }

inline int EnemyXp(int baseXp, int depth, int playerLevel) {
    float xp = baseXp * (1.0f + 0.15f * depth);
    if (playerLevel - 3 * depth >= 5) xp *= 0.25f;   // anti-farming
    return std::max(1, (int)std::lround(xp));
}

struct Stats {
    int str = 5, dex = 5, intl = 5, vit = 5, agi = 5;
    float MaxHp() const        { return 50.0f + 10.0f * vit; }          // 100 at VIT 5
    float HpRegen() const      { return 0.2f * vit; }
    float MaxMana() const      { return 35.0f + 3.0f * intl; }          // 50 at INT 5
    float ManaRegen() const    { return 1.5f + 0.25f * intl; }          // 2.75/s at INT 5
    float SpellMult() const    { return 1.0f + 0.03f * intl; }
    float MeleeMult() const    { return 1.0f + 0.02f * str; }
    float RangedMult() const   { return 1.0f + 0.02f * dex; }
    float CritChance() const   { return 0.05f + 0.005f * dex; }
    float MoveSpeed() const    { return 220.0f * (1.0f + 0.01f * (agi - 5)); }
    float MaxStamina() const   { return 20.0f + 2.0f * agi; }           // 30 at AGI 5
    float StaminaRegen() const { return 12.0f + 0.6f * agi; }           // 15/s at AGI 5
    float RollCooldown() const { return 0.45f * std::max(0.5f, 1.0f - 0.01f * (agi - 5)); }
};

struct Rng {
    std::mt19937 g;
    explicit Rng(uint32_t seed) : g(seed) {}
    int   Int(int a, int b)              { return std::uniform_int_distribution<int>(a, b)(g); }
    float Float(float a = 0, float b = 1) { return std::uniform_real_distribution<float>(a, b)(g); }
    bool  Chance(float p)                { return Float() < p; }
};

} // namespace rpg
