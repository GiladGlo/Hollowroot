// Hollowroot - skill tree data and stat nodes (see Skills.h)
#include "Skills.h"

namespace skills {

const char* BRANCH_NAME[NBRANCH] = { "BLADE", "HUNTER", "ARCANE" };
const Node NODES[NSKILL] = {
    { "Keen Edge",       3, "+8% sword damage per rank" },
    { "Iron Skin",       3, "+6 armor per rank" },
    { "Sweeping Blows",  2, "+15% sword reach and +20% 3rd-hit damage per rank" },
    { "Bloodthirst",     2, "Sword hits heal 3% of the damage per rank" },
    { "Riposte",         1, "After a roll, your next sword hit within 1.2 s is a crit with +30% damage" },
    { "Bulwark",         2, "+8% max health per rank" },
    { "Berserker",       1, "Below 40% health: +30% sword damage and 10% less damage taken" },
    { "Executioner",     1, "Sword hits deal +50% to enemies below 30% health" },
    { "Steady Aim",      3, "+8% bow damage per rank" },
    { "Fleet Foot",      2, "+4% run speed per rank" },
    { "Quick Draw",      2, "The bow charges 20% faster per rank" },
    { "Eagle Eye",       3, "+2% crit chance per rank" },
    { "Volley",          1, "Full-draw shots loose 2 extra arrows at 50% damage" },
    { "Evasion",         2, "Rolls cost 30% less stamina per rank" },
    { "Piercing Shot",   1, "Full-draw arrows pierce up to 3 enemies" },
    { "Deadeye",         2, "+25% crit damage per rank" },
    { "Attunement",      3, "+8% spell damage per rank" },
    { "Deep Well",       2, "+15 max mana per rank" },
    { "Flow",            3, "+12% mana regeneration per rank" },
    { "Quickening",      2, "-10% spell cooldowns per rank" },
    { "Arcane Ward",     1, "Casting a spell shields you for 12% max health for 4 s (every 8 s)" },
    { "Spellblade",      1, "Sword hits restore 2 mana, arrow hits 1" },
    { "Overload",        1, "Every 5th spell is free and deals +50% damage" },
    { "Elementalist",   1, "Burns, bleeds, slows, freezes, stuns and roots last 40% longer" },
};

int Spent(const uint8_t* tree, int branch, int spellRanksAbove1) {
    int n = branch == B_ARCANE ? spellRanksAbove1 : 0;
    for (int i = branch * 8; i < branch * 8 + 8; ++i) n += tree[i];
    return n;
}
bool TierOpen(const uint8_t* tree, int id, int spellRanksAbove1) { return Spent(tree, BranchOf(id), spellRanksAbove1) >= TIER_REQ[TierOf(id)]; }

void Apply(const uint8_t* t, rpg::Bonus& b) {
    b.melee += 0.08f * t[BL_EDGE];
    b.armor += 6.0f * t[BL_SKIN];
    b.hpPct += 0.08f * t[BL_BULWARK];
    b.lifesteal += 0.03f * t[BL_THIRST];
    b.ranged += 0.08f * t[HU_AIM];
    b.move += 0.04f * t[HU_FLEET];
    b.crit += 0.02f * t[HU_EYE];
    b.critDmg += 0.25f * t[HU_DEADEYE];
    b.spell += 0.08f * t[AR_ATTUNE];
    b.mana += 15.0f * t[AR_WELL];
    b.manaRegen += 0.12f * t[AR_FLOW];
    b.cdr += 0.10f * t[AR_QUICK];
}

} // namespace skills
