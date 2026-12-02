// Hollowroot - skill tree: Blade / Hunter / Arcane, 8 nodes each in 4 tiers (M1 RPG core)
#pragma once
#include "Rpg.h"
#include <cstdint>

namespace skills {

enum Branch { B_BLADE, B_HUNTER, B_ARCANE, NBRANCH };
enum Id {
    BL_EDGE, BL_SKIN, BL_SWEEP, BL_THIRST, BL_RIPOSTE, BL_BULWARK, BL_BERSERK, BL_EXECUTE,
    HU_AIM, HU_FLEET, HU_DRAW, HU_EYE, HU_VOLLEY, HU_EVADE, HU_PIERCE, HU_DEADEYE,
    AR_ATTUNE, AR_WELL, AR_FLOW, AR_QUICK, AR_WARD, AR_SPELLBLADE, AR_OVERLOAD, AR_MASTERY,
    NSKILL
};
struct Node { const char* name; int maxRank; const char* desc; };   // branch = id / 8, tier = (id % 8) / 2, column = id % 2
extern const Node NODES[NSKILL];
extern const char* BRANCH_NAME[NBRANCH];
constexpr int TIER_REQ[4] = { 0, 3, 6, 10 };                          // points spent in the branch to open a tier

inline int BranchOf(int id) { return id / 8; }
inline int TierOf(int id) { return (id % 8) / 2; }
// points spent in a branch; Arcane also counts spell rank-ups (ranks above 1)
int Spent(const uint8_t* tree, int branch, int spellRanksAbove1);
bool TierOpen(const uint8_t* tree, int id, int spellRanksAbove1);
void Apply(const uint8_t* tree, rpg::Bonus& b);                      // the stat nodes; the rest are checked in combat code

} // namespace skills
