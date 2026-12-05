// Hollowroot - gear rolls, names, tooltips, icons (see Items.h)
#include "Items.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace items {

namespace {
constexpr uint8_t SW = 1, BW = 2, HE = 4, AR = 8, GL = 16, BO = 32, RI = 64, AM = 128, ALL = 255;
struct AffDef { const char* fmt; float lo, hi, per; uint8_t slots; const char* prefix; const char* suffix; bool whole; };
const AffDef AFF[NAFFIX] = {
    { "+%.0f Strength",          1, 3, 0.4f, ALL,           "Mighty",   "of the Bear",   true },
    { "+%.0f Dexterity",         1, 3, 0.4f, ALL,           "Deft",     "of the Fox",    true },
    { "+%.0f Intellect",         1, 3, 0.4f, ALL,           "Wise",     "of the Owl",    true },
    { "+%.0f Vitality",          1, 3, 0.4f, ALL,           "Hale",     "of the Oak",    true },
    { "+%.0f Agility",           1, 3, 0.4f, ALL,           "Swift",    "of the Hare",   true },
    { "+%.0f%% sword damage",    5, 9, 1.2f, SW | GL | RI | AM, "Sharp", "of Cleaving",  true },
    { "+%.0f%% bow damage",      5, 9, 1.2f, BW | GL | RI | AM, "Fletched", "of the Hawk", true },
    { "+%.0f%% spell damage",    5, 9, 1.2f, HE | RI | AM,  "Runed",    "of Sorcery",    true },
    { "+%.1f%% crit chance",   1.5f, 3, 0.3f, SW | BW | GL | RI | AM, "Keen", "of Precision", false },
    { "+%.0f%% crit damage",    10, 18, 2.0f, SW | BW | GL | AM, "Cruel", "of Ruin",     true },
    { "+%.0f max health",        6, 10, 1.5f, HE | AR | BO | RI | AM, "Sturdy", "of Life", true },
    { "+%.0f armor",             3, 6, 1.5f, HE | AR | GL | BO, "Plated", "of the Wall", true },
    { "+%.1f health / s",     0.3f, 0.7f, 0.1f, HE | AR | RI | AM, "Living", "of Mending", false },
    { "+%.0f max mana",          6, 12, 2.0f, HE | RI | AM, "Arcane",   "of the Well",   true },
    { "+%.0f%% mana regen",      8, 15, 1.5f, HE | AR | RI | AM, "Flowing", "of Tides",  true },
    { "+%.0f%% run speed",       3, 6, 0.3f, BO,            "Fleet",    "of Haste",      true },
    { "+%.0f stamina",           4, 8, 1.0f, AR | GL | BO,  "Tireless", "of Endurance",  true },
    { "+%.1f%% sword life steal", 1, 2, 0.2f, SW | GL | RI, "Vampiric", "of Leeching",   false },
    { "-%.0f%% spell cooldowns", 3, 6, 0.5f, HE | RI | AM,  "Hasted",   "of Quickening", true },
};
const char* BASES[NGEAR][3] = {
    { "Shortsword", "Longsword", "Runeblade" }, { "Shortbow", "Hunting Bow", "Warbow" },
    { "Leather Cap", "Iron Helm", "Great Helm" }, { "Padded Vest", "Chain Shirt", "Scale Mail" },
    { "Leather Gloves", "Bracers", "Gauntlets" }, { "Soft Boots", "Ranger Boots", "Greaves" },
    { "Copper Ring", "Silver Band", "Gold Signet" }, { "Bone Charm", "Amulet", "Talisman" },
};
const char* LEGEND_NAME[NLEGEND] = { "Bloodfang", "Moonstring", "Crown of Embers", "Stoneheart Mail", "Ember Grips", "Windrunners", "The Hollow Band", "Heart of the Old Tree" };
const char* LEGEND_POWER[NLEGEND] = {
    "Sword hits heal 5% of the damage and make enemies bleed",
    "Arrows pierce through every enemy",
    "Spells cost 25% less mana",
    "+50% base armor. You can't be knocked back",
    "Sword hits and arrows set enemies alight",
    "Rolls cost no stamina",
    "Kills restore 4% health and 4 mana",
    "Once per depth, a killing blow leaves you at 30% health",
};
const char* RARE_A[12] = { "Grim", "Hollow", "Ashen", "Storm", "Dusk", "Iron", "Wild", "Bitter", "Pale", "Ember", "Thorn", "Raven" };
const char* RARE_B[12] = { "Fang", "Song", "Ward", "Bane", "Veil", "Mark", "Call", "Brand", "Shroud", "Spur", "Coil", "Eye" };
float RMult(int r) { static const float m[NRARITY] = { 1.0f, 1.08f, 1.16f, 1.25f }; return m[std::clamp(r, 0, NRARITY - 1)]; }
float ImplicitBase(int slot, int ilvl) {
    switch (slot) {
    case SL_SWORD: case SL_BOW: return 5.0f + 3.0f * ilvl;     // damage % (balance 2026-12-02: was 6 + 4 per ilvl)
    case SL_HELM: return 2.0f + 1.0f * ilvl;                     // armor
    case SL_ARMOR: return 4.0f + 2.0f * ilvl;
    case SL_GLOVES: case SL_BOOTS: return 1.0f + 0.8f * ilvl;
    default: return 0;
    }
}
} // namespace

const char* SlotName(int s) { static const char* n[NGEAR] = { "Sword", "Bow", "Helm", "Armor", "Gloves", "Boots", "Ring", "Amulet" }; return s >= 0 && s < NGEAR ? n[s] : "?"; }
const char* RarityName(int r) { static const char* n[NRARITY] = { "Common", "Magic", "Rare", "Legendary" }; return n[std::clamp(r, 0, NRARITY - 1)]; }
Color RarityColor(int r) {
    static const Color c[NRARITY] = { { 214, 210, 200, 255 }, { 110, 160, 255, 255 }, { 255, 214, 80, 255 }, { 255, 130, 40, 255 } };
    return c[std::clamp(r, 0, NRARITY - 1)];
}
const char* LegendPower(int l) { return l >= 0 && l < NLEGEND ? LEGEND_POWER[l] : ""; }
const char* BaseName(const Item& it) { return it.Empty() ? "" : BASES[it.slot][it.ilvl <= 3 ? 0 : it.ilvl <= 6 ? 1 : 2]; }

Item Roll(rpg::Rng& rng, int ilvl, int slot, int minRarity, float legendMult) {
    Item it;
    ilvl = std::clamp(ilvl, 1, 30);
    it.slot = (int8_t)(slot >= 0 ? slot : rng.Int(0, NGEAR - 1));
    it.ilvl = (uint8_t)ilvl;
    const float pL = std::min(0.10f, (0.004f + 0.002f * ilvl) * legendMult), pR = 0.06f + 0.015f * ilvl, pM = 0.32f;
    float r = rng.Float();
    int rar = r < pL ? R_LEGEND : r < pL + pR ? R_RARE : r < pL + pR + pM ? R_MAGIC : R_COMMON;
    it.rarity = (uint8_t)std::max(rar, minRarity);
    it.seed = (uint16_t)rng.Int(0, 65535);
    it.base = std::round(ImplicitBase(it.slot, ilvl) * RMult(it.rarity));
    int n = it.rarity == R_COMMON ? (it.slot >= SL_RING ? 1 : 0) : it.rarity == R_MAGIC ? 1 : it.rarity == R_RARE ? (rng.Chance(0.4f) ? 3 : 2) : 2;
    for (int k = 0; k < n; ++k) {
        int id = 0;
        for (int tries = 0; tries < 40; ++tries) {
            id = rng.Int(0, NAFFIX - 1);
            bool ok = (AFF[id].slots >> it.slot) & 1;
            for (int j = 0; j < k && ok; ++j) ok = it.aff[j].id != id;
            if (ok) break;
            id = -1;
        }
        if (id < 0) break;
        const AffDef& d = AFF[id];
        float v = (rng.Float(d.lo, d.hi) + d.per * (ilvl - 1)) * (it.rarity >= R_RARE ? RMult(it.rarity) - 0.06f : 1.0f);
        v = d.whole ? std::max(1.0f, std::round(v)) : std::round(v * 10) / 10;
        if (id == A_MOVE) v = std::min(v, 12.0f);
        it.aff[it.nAff++] = { (uint8_t)id, v };
    }
    return it;
}

void Apply(const Item& it, rpg::Bonus& b) {
    if (it.Empty()) return;
    switch (it.slot) {
    case SL_SWORD: b.melee += it.base / 100; break;
    case SL_BOW: b.ranged += it.base / 100; break;
    case SL_HELM: case SL_ARMOR: case SL_GLOVES: case SL_BOOTS: b.armor += it.base * (it.Legendary() && it.slot == SL_ARMOR ? 1.5f : 1.0f); break;
    default: break;
    }
    for (int k = 0; k < it.nAff; ++k) {
        const float v = it.aff[k].v;
        switch (it.aff[k].id) {
        case A_STR: b.str += (int)v; break;
        case A_DEX: b.dex += (int)v; break;
        case A_INT: b.intl += (int)v; break;
        case A_VIT: b.vit += (int)v; break;
        case A_AGI: b.agi += (int)v; break;
        case A_MELEE: b.melee += v / 100; break;
        case A_RANGED: b.ranged += v / 100; break;
        case A_SPELL: b.spell += v / 100; break;
        case A_CRIT: b.crit += v / 100; break;
        case A_CRITDMG: b.critDmg += v / 100; break;
        case A_HP: b.hp += v; break;
        case A_ARMOR: b.armor += v; break;
        case A_REGEN: b.hpRegen += v; break;
        case A_MANA: b.mana += v; break;
        case A_MANAREGEN: b.manaRegen += v / 100; break;
        case A_MOVE: b.move += v / 100; break;
        case A_STAMINA: b.stamina += v; break;
        case A_LIFESTEAL: b.lifesteal += v / 100; break;
        case A_CDR: b.cdr += v / 100; break;
        default: break;
        }
    }
    if (it.Legendary()) {
        if (it.slot == SL_SWORD) b.lifesteal += 0.05f;
        if (it.slot == SL_HELM) b.manaCost += 0.25f;
    }
}

std::string Name(const Item& it) {
    if (it.Empty()) return "";
    if (it.rarity == R_LEGEND) return LEGEND_NAME[it.slot];
    if (it.rarity == R_RARE) return std::string(RARE_A[it.seed % 12]) + " " + RARE_B[(it.seed / 12) % 12];
    if (it.rarity == R_MAGIC && it.nAff > 0) {
        const AffDef& d = AFF[it.aff[0].id];
        return (it.seed & 1) ? std::string(BaseName(it)) + " " + d.suffix : std::string(d.prefix) + " " + BaseName(it);
    }
    return BaseName(it);
}

std::vector<std::string> Lines(const Item& it) {
    std::vector<std::string> out;
    if (it.Empty()) return out;
    char buf[96];
    if (it.slot == SL_SWORD || it.slot == SL_BOW) { std::snprintf(buf, sizeof buf, "+%.0f%% %s damage", it.base, it.slot == SL_SWORD ? "sword" : "bow"); out.push_back(buf); }
    else if (it.base > 0) { std::snprintf(buf, sizeof buf, "%.0f armor", it.base * (it.Legendary() && it.slot == SL_ARMOR ? 1.5f : 1.0f)); out.push_back(buf); }
    for (int k = 0; k < it.nAff; ++k) { std::snprintf(buf, sizeof buf, AFF[it.aff[k].id].fmt, it.aff[k].v); out.push_back(buf); }
    if (it.Legendary()) out.push_back(std::string("* ") + LEGEND_POWER[it.slot]);
    return out;
}

float Score(const Item& it) {
    if (it.Empty()) return 0;
    float s = it.slot <= SL_BOW ? it.base * 0.8f : it.base * 1.6f;
    for (int k = 0; k < it.nAff; ++k) { const AffDef& d = AFF[it.aff[k].id]; s += 8.0f * it.aff[k].v / ((d.lo + d.hi) * 0.5f); }
    if (it.Legendary()) s += 30;
    return s;
}

int SalvageShards(const Item& it) { return it.Empty() ? 0 : it.rarity; }   // common 0, magic 1, rare 2, legendary 3

std::string Serialize(const Item& it) {
    if (it.Empty()) return "-";
    std::string s = TextFormat("%d,%d,%d,%d,%.1f,%d", it.slot, it.rarity, it.ilvl, it.seed, it.base, it.nAff);
    for (int k = 0; k < it.nAff; ++k) s += TextFormat(",%d:%.1f", it.aff[k].id, it.aff[k].v);
    return s;
}

bool Parse(const std::string& s, Item& it) {
    it = Item{};
    if (s.empty() || s[0] == '-') return true;
    int slot, rar, ilvl, seed, n; float base; int used = 0;
    if (std::sscanf(s.c_str(), "%d,%d,%d,%d,%f,%d%n", &slot, &rar, &ilvl, &seed, &base, &n, &used) < 6) return false;
    if (slot < 0 || slot >= NGEAR || rar < 0 || rar >= NRARITY || n < 0 || n > 3) return false;
    it.slot = (int8_t)slot; it.rarity = (uint8_t)rar; it.ilvl = (uint8_t)std::clamp(ilvl, 1, 30); it.seed = (uint16_t)seed; it.base = base;
    const char* p = s.c_str() + used;
    for (int k = 0; k < n; ++k) {
        int id; float v; int u = 0;
        if (std::sscanf(p, ",%d:%f%n", &id, &v, &u) < 2 || id < 0 || id >= NAFFIX) return false;
        it.aff[it.nAff++] = { (uint8_t)id, v }; p += u;
    }
    return true;
}

void DrawIcon(int slot, float cx, float cy, float s, Color c) {
    const Color dk = { (unsigned char)(c.r / 3), (unsigned char)(c.g / 3), (unsigned char)(c.b / 3), c.a };
    const float h = s * 0.5f;
    switch (slot) {
    case SL_SWORD:
        DrawLineEx({ cx - h * 0.55f, cy + h * 0.55f }, { cx + h * 0.75f, cy - h * 0.75f }, s * 0.13f, c);
        DrawLineEx({ cx - h * 0.62f, cy + h * 0.05f }, { cx - h * 0.05f, cy + h * 0.62f }, s * 0.1f, c);
        DrawLineEx({ cx - h * 0.55f, cy + h * 0.55f }, { cx - h * 0.85f, cy + h * 0.85f }, s * 0.1f, dk);
        DrawCircleV({ cx - h * 0.88f, cy + h * 0.88f }, s * 0.07f, c);
        break;
    case SL_BOW:
        DrawRing({ cx - h * 0.35f, cy }, h * 0.78f, h * 0.9f, -70, 70, 16, c);
        DrawLineEx({ cx - h * 0.35f + h * 0.84f * 0.342f, cy - h * 0.84f * 0.94f }, { cx - h * 0.35f + h * 0.84f * 0.342f, cy + h * 0.84f * 0.94f }, 1.2f, { 230, 225, 210, 255 });
        DrawLineEx({ cx - h * 0.6f, cy }, { cx + h * 0.8f, cy }, 1.5f, dk);
        DrawTriangle({ cx + h * 0.95f, cy }, { cx + h * 0.7f, cy - h * 0.15f }, { cx + h * 0.7f, cy + h * 0.15f }, c);
        break;
    case SL_HELM:
        DrawCircleSector({ cx, cy + h * 0.2f }, h * 0.75f, 180, 360, 16, c);
        DrawRectangleV({ cx - h * 0.9f, cy + h * 0.15f }, { h * 1.8f, h * 0.22f }, c);
        DrawRectangleV({ cx - h * 0.08f, cy - h * 0.1f }, { h * 0.16f, h * 0.65f }, dk);
        break;
    case SL_ARMOR:
        DrawRectangleV({ cx - h * 0.5f, cy - h * 0.45f }, { h, h * 1.25f }, c);
        DrawTriangle({ cx - h * 0.5f, cy - h * 0.45f }, { cx - h * 0.9f, cy - h * 0.1f }, { cx - h * 0.5f, cy + h * 0.05f }, c);
        DrawTriangle({ cx + h * 0.5f, cy - h * 0.45f }, { cx + h * 0.5f, cy + h * 0.05f }, { cx + h * 0.9f, cy - h * 0.1f }, c);
        DrawTriangle({ cx - h * 0.2f, cy - h * 0.45f }, { cx, cy - h * 0.15f }, { cx + h * 0.2f, cy - h * 0.45f }, dk);
        DrawLineEx({ cx - h * 0.5f, cy + h * 0.35f }, { cx + h * 0.5f, cy + h * 0.35f }, 1.5f, dk);
        break;
    case SL_GLOVES:
        DrawRectangleV({ cx - h * 0.45f, cy - h * 0.1f }, { h * 0.8f, h * 0.7f }, c);
        for (int i = 0; i < 4; ++i) DrawRectangleV({ cx - h * 0.45f + i * h * 0.2f, cy - h * 0.7f + (i == 0 || i == 3 ? h * 0.12f : 0) }, { h * 0.16f, h * 0.65f }, c);
        DrawRectangleV({ cx + h * 0.35f, cy - h * 0.05f }, { h * 0.4f, h * 0.18f }, c);
        DrawRectangleV({ cx - h * 0.5f, cy + h * 0.6f }, { h * 0.9f, h * 0.25f }, dk);
        break;
    case SL_BOOTS:
        DrawRectangleV({ cx - h * 0.45f, cy - h * 0.75f }, { h * 0.5f, h * 1.25f }, c);
        DrawRectangleV({ cx - h * 0.45f, cy + h * 0.2f }, { h * 1.25f, h * 0.45f }, c);
        DrawRectangleV({ cx - h * 0.5f, cy + h * 0.6f }, { h * 1.35f, h * 0.16f }, dk);
        DrawRectangleV({ cx - h * 0.5f, cy - h * 0.8f }, { h * 0.6f, h * 0.16f }, dk);
        break;
    case SL_RING:
        DrawRing({ cx, cy + h * 0.15f }, h * 0.45f, h * 0.65f, 0, 360, 24, c);
        DrawPoly({ cx, cy - h * 0.55f }, 4, h * 0.3f, 0, { 255, 255, 255, c.a });
        DrawPoly({ cx, cy - h * 0.55f }, 4, h * 0.2f, 0, c);
        break;
    default:   // amulet
        DrawLineEx({ cx - h * 0.6f, cy - h * 0.85f }, { cx, cy + h * 0.1f }, 1.3f, dk);
        DrawLineEx({ cx + h * 0.6f, cy - h * 0.85f }, { cx, cy + h * 0.1f }, 1.3f, dk);
        DrawPoly({ cx, cy + h * 0.4f }, 6, h * 0.45f, 0, c);
        DrawPoly({ cx, cy + h * 0.4f }, 6, h * 0.22f, 0, { 255, 255, 255, c.a });
        break;
    }
}

} // namespace items
