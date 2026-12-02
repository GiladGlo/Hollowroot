// Hollowroot - gear: 8 equipment slots, 4 rarities, rolled affixes, legendaries (M1 RPG core)
#pragma once
#include "Rpg.h"
#include "raylib.h"
#include <cstdint>
#include <string>
#include <vector>

namespace items {

enum Slot { SL_SWORD, SL_BOW, SL_HELM, SL_ARMOR, SL_GLOVES, SL_BOOTS, SL_RING, SL_AMULET, NGEAR };
constexpr int NBAG = 6;
enum Rarity { R_COMMON, R_MAGIC, R_RARE, R_LEGEND, NRARITY };
enum AffixId { A_STR, A_DEX, A_INT, A_VIT, A_AGI, A_MELEE, A_RANGED, A_SPELL, A_CRIT, A_CRITDMG, A_HP, A_ARMOR,
               A_REGEN, A_MANA, A_MANAREGEN, A_MOVE, A_STAMINA, A_LIFESTEAL, A_CDR, NAFFIX };
// legendaries: one per slot, index == slot
enum Legend { L_BLOODFANG, L_MOONSTRING, L_EMBERCROWN, L_STONEHEART, L_EMBERGRIPS, L_WINDRUNNERS, L_HOLLOWBAND, L_OLDHEART, NLEGEND };

struct Affix { uint8_t id = 0; float v = 0; };
struct Item {
    int8_t slot = -1;               // -1 = empty
    uint8_t rarity = R_COMMON, ilvl = 1, nAff = 0;
    float base = 0;                 // implicit: sword / bow damage %, armor points on armor pieces
    Affix aff[3];
    uint16_t seed = 0;              // name pick
    bool Empty() const { return slot < 0; }
    int ArtTier() const { return Legendary() || ilvl > 6 ? 2 : ilvl > 3 ? 1 : 0; }
    bool Legendary() const { return rarity == R_LEGEND; }
};

Item Roll(rpg::Rng& rng, int ilvl, int slot = -1, int minRarity = R_COMMON, float legendMult = 1.0f);
void Apply(const Item& it, rpg::Bonus& b);
std::string Name(const Item& it);
const char* BaseName(const Item& it);
const char* SlotName(int slot);
const char* RarityName(int r);
Color RarityColor(int r);
std::vector<std::string> Lines(const Item& it);      // tooltip body (implicit, affixes, legendary power)
const char* LegendPower(int legend);
float Score(const Item& it);                         // rough worth, for the bot and "better" arrows
int SalvageShards(const Item& it);                   // ember shards from salvaging
std::string Serialize(const Item& it);
bool Parse(const std::string& s, Item& it);
void DrawIcon(int slot, float cx, float cy, float s, Color c);   // 2D icon centred at (cx, cy), size ~ s

} // namespace items
