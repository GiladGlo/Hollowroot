// Hollowroot - headless balance report (--balance): for each depth, a hero of the expected level (3 per depth) with and
// without typical gear for that depth, against every enemy family there: hits to kill and hits to die.
#include "GameInternal.h"
#include <map>

void Game::SimGear(int d) {                                        // typical gear at depth d: a magic piece in every slot
    for (int s = 0; s < items::NGEAR; ++s) pl.gear[s] = items::Roll(rng, d, s, items::R_MAGIC, 0.0f);
    RecalcBonus();
}

void Game::BalanceReport() {
    std::string out = "BALANCE  (hero of the expected level 3*depth, balanced attributes, bot skill picks; 'gear' = magic piece in every slot, ilvl = depth)\n";
    const int build[7] = { 3, 0, 1, 3, 4, 0, 2 };
    for (int d = 1; d <= 9; ++d) {
        for (int g = 0; g < 2; ++g) {
            StartRun(); EnterDepth(d); enemies.clear();
            const int L = std::max(1, 3 * d);
            pl = Player{}; pl.level = L;
            for (int k = 0; k < 3 * (L - 1); ++k) { int* a[5] = { &pl.st.str, &pl.st.dex, &pl.st.intl, &pl.st.vit, &pl.st.agi }; (*a[build[k % 7]])++; }
            for (int i = 0; i < NSPELL; ++i) pl.spellRank[i] = 1;
            pl.skillPoints = L - 1; bot = true; BotSpendSkills(); bot = false;
            if (g) SimGear(d); else RecalcBonus();
            const rpg::Stats& st = pl.st;
            const float th = rpg::Threat(d, L);
            const float crit = 1 + st.CritChance() * (st.CritMult() - 1);
            const float wm = 1.0f;                                  // no ember-shard forging assumed
            const float sword = 12.0f * st.MeleeMult() * wm * crit * (1 + 0.5f / 3) * (1 + 0.08f * 0);   // average of the 3-hit combo
            const float arrow = 9.0f * st.RangedMult() * wm * 2.5f * st.CritMult();                      // full draw = crit
            const int fr = pl.spellRank[SP_FIRE];
            const float bolt = 16.8f * st.SpellMult() * (1.0f + FIRE_RANK_STEP * (fr - 1));
            const float red = st.Reduction(d);
            out += TextFormat("\nDEPTH %d %-16s L%d %s  HP %d  armor %d (-%d%%)  sword %.0f  arrow %.0f  firebolt %.0f (r%d)  spells %d%d%d%d\n", d, BiomeName(d), L, g ? "GEAR   " : "no gear",
                              (int)st.MaxHp(), (int)st.b.armor, (int)(100 * red), sword, arrow, bolt, fr, pl.spellRank[0], pl.spellRank[1], pl.spellRank[2], pl.spellRank[3]);
            struct Agg { double hp = 0, dmg = 0; int n = 0; };
            std::map<std::string, Agg> agg;
            const float x = pl.box.x + 200;
            for (int k = 0; k < 120; ++k) {
                enemies.clear();
                if (k % 2) SpawnWolf(x, th); else SpawnGoblin(x, th);
                if (d >= 7 && k % 6 == 0) { enemies.clear(); SpawnHeavy(x, th, world::Underground(d) ? 6 : 5); }
                for (const auto& e : enemies) {
                    static const char* kn[7] = { "wolf", "goblin", "spider", "lizard", "golem", "sentinel", "troll" };
                    std::string key = TextFormat("%s%s %s", kn[std::clamp(e.kind, 0, 6)], e.form == 1 ? "+" : e.form == 2 ? "++" : "", e.elite ? "elite" : "");
                    auto& a = agg[key]; a.hp += e.maxHp; a.dmg += e.dmg; a.n++;
                }
            }
            if (d >= 4 && d <= 6) { auto& a = agg["golem (lair boss)"]; a.hp = 650.0f * rpg::EnemyMult(th) / 0.2f; a.dmg = 19.0f * rpg::EnemyHitMult(th); /* HP shown as armoured-equivalent */ a.n = 1; }
            for (auto& [k, a] : agg) {
                const float hp = (float)(a.hp / a.n), dm = (float)(a.dmg / a.n) * (1 - red);
                out += TextFormat("   %-18s HP %5.0f  hit %4.0f | sword hits %4.1f  arrows %4.1f  bolts %4.1f | hits to kill hero %4.1f\n",
                                  k.c_str(), hp, dm, hp / sword, hp / arrow, hp / bolt, st.MaxHp() / std::max(1.0f, dm));
            }
        }
    }
    std::fputs(out.c_str(), stdout);
    if (FILE* fo = std::fopen("balance.txt", "w")) { std::fputs(out.c_str(), fo); std::fclose(fo); }
}
