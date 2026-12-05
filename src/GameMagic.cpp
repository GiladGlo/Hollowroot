// Hollowroot - projectiles, pickups, spells, climbing trees
#include "GameInternal.h"

// ---------------------------------------------------------------- projectiles & pickups

void Game::UpdateProjectiles(float dt) {
    UpdateRocks(dt);
    UpdateShocks(dt);
    if (lvl.lair.on && !lairStir && GolemWaiting()) {           // nearing the golem's bridge: a deep rumble from below and a hint
        const float pc = Center(pl.box).x / TILE;
        if (pc > lvl.lair.x0 - 9 && pc < lvl.lair.x1 + 2 && pl.box.y + pl.box.h <= lvl.lair.bankRow * (float)TILE + 4) {
            lairStir = true;
            const Vec den = { (lvl.lair.x0 + lvl.lair.x1 + 1) * 0.5f * TILE, (lvl.lair.floorRow - 1.0f) * TILE };
            Sfx("explode_big", den, 0.8f, 0.45f); Sfx("rock_smash", den, 0.7f, 0.5f); Sfx("crumble", den, 0.6f, 0.6f);
            shake = std::max(shake, 0.35f);
            Notice("Something stirs beneath the bridge...", { 150, 220, 255, 255 }); msgT = 3.5f;
        }
    }
    if (lvl.lair.on && !lairHint && lairStir && msgT <= 0.5f) {                               // first time on the sinkhole bridge: tell the player how to get down
        const int pc = (int)(Center(pl.box).x / TILE);
        if (lvl.InLair(pc) && pl.box.y + pl.box.h <= lvl.lair.bankRow * (float)TILE + 4) {
            lairHint = true;
            Notice("A sinkhole! DOWN to hang, DOWN again to drop", { 150, 220, 255, 255 });
        }
    }
    for (auto& a : arrows) {
        a.life -= dt;
        if (a.stuck) { if (a.life <= 0) a.alive = false; continue; }     // stuck in the ground / a cliff
        a.vel.y += ARROW_G * dt;
        a.pos.x += a.vel.x * dt; a.pos.y += a.vel.y * dt;
        if (a.life <= 0) { a.alive = false; continue; }
        if (lvl.IsSolid((int)(a.pos.x / TILE), (int)(a.pos.y / TILE)) || lvl.At((int)(a.pos.x / TILE), (int)(a.pos.y / TILE)) == world::Platform) {
            a.stuck = true; a.life = 6.0f;
            Sfx("arrow_wood", a.pos, 0.6f);
            a.pos.x -= a.vel.x * dt * 0.6f; a.pos.y -= a.vel.y * dt * 0.6f;   // leave the shaft poking out
            Burst(a.pos, { 160, 130, 95, 255 }, 5, 70);
            continue;
        }
        for (auto& e : enemies) {
            if (!e.alive) continue;
            if (a.hitUid[0] == e.uid || a.hitUid[1] == e.uid || a.hitUid[2] == e.uid || a.hitUid[3] == e.uid) continue;   // piercing: already hit
            const Box& b = e.box;
            if (a.pos.x >= b.x && a.pos.x <= b.x + b.w && a.pos.y >= b.y && a.pos.y <= b.y + b.h) {
                const float fall = RangeFalloff(Dist(a.pos, a.origin), a.range);   // long shots lose their bite
                const float adm = a.dmg * fall;
                weakHit = fall < 0.6f;
                DamageEnemy(e, adm, a.crit && fall > 0.6f, a.vel.x < 0 ? -0.5f * fall : 0.5f * fall);
                weakHit = false;
                Burst(a.pos, { 230, 220, 200, 255 }, 4, 90);
                if (a.fire) {                                           // fire arrow: burns; a full draw bursts into a small blaze
                    Ignite(e, 3.0f, adm * 0.3f);
                    Burst(a.pos, { 255, 140, 40, 255 }, 8, 120);
                    if (a.charge >= 0.98f) {
                        for (auto& o : enemies)
                            if (o.alive && &o != &e && Dist(Center(o.box), a.pos) < 56 + o.box.w / 2) { DamageEnemy(o, adm * 0.4f, false, a.vel.x < 0 ? -0.4f : 0.4f); Ignite(o, 2.0f, adm * 0.2f); }
                        SpellFx f; f.id = ++fxIds; f.kind = FX_EXPLODE; f.a = a.pos; f.life = 0.3f; f.rank = 1; fx.push_back(f);
                        Sfx("explode", a.pos, 0.45f, 1.2f);
                        shake = std::max(shake, 0.04f);
                    }
                }
                if (Rank(skills::AR_SPELLBLADE)) pl.mana = std::min(pl.st.MaxMana(), pl.mana + 1.0f);
                if (a.pierce > 0) { a.pierce--; a.hitUid[a.nHit++ % 4] = e.uid; continue; }
                a.alive = false; break;
            }
        }
    }
    arrows.erase(std::remove_if(arrows.begin(), arrows.end(), [](const Arrow& a) { return !a.alive; }), arrows.end());

    Vec pc = Center(pl.box);
    for (auto& o : orbs) {
        o.age += dt;
        float dx = pc.x - o.pos.x, dy = pc.y - o.pos.y, d = std::sqrt(dx * dx + dy * dy);
        if (o.age > 0.4f && d < 130) {
            float s = 900 * dt / std::max(d, 1.0f);
            o.vel.x += dx * s * 2; o.vel.y += dy * s * 2;
            o.vel.x *= 0.92f; o.vel.y *= 0.92f;
        } else {
            o.vel.y += 600 * dt;
            int tx = (int)(o.pos.x / TILE), ty = (int)((o.pos.y + o.vel.y * dt + 3) / TILE);
            if (lvl.At(tx, ty) != world::Empty && o.vel.y > 0) { o.vel.y *= -0.4f; o.vel.x *= 0.7f; }
        }
        o.pos.x += o.vel.x * dt; o.pos.y += o.vel.y * dt;
        if (d < 14 && o.age > 0.3f) {
            o.alive = false;
            if (o.heal) Sfx("heal", o.pos, 0.5f); else Sfx("orb", o.pos, 0.35f, 0.9f + 0.3f * rng.Float());
            if (o.heal) {
                float h = pl.st.MaxHp() * o.healFraction;
                pl.hp = std::min(pl.st.MaxHp(), pl.hp + h);
                Text(pc, "+" + std::to_string((int)h) + " HP", { 90, 255, 120, 255 });
            } else GainXp(o.xp);
        }
        if (o.pos.y > lvl.PixelH() + 32 || (o.age > 0.8f && d >= 130 && lvl.IsLava((int)(o.pos.x / TILE)))) { o.pos = SafeDrop(o.pos); o.vel = {}; }   // fell into a pit / lava: back to the nearest ground
    }
    orbs.erase(std::remove_if(orbs.begin(), orbs.end(), [](const Orb& o) { return !o.alive; }), orbs.end());
}

void Game::Burst(Vec p, Color c, int n, float speed) {
    for (int i = 0; i < n; ++i) {
        Particle q; q.pos = p;
        float a = rng.Float(0, 6.2832f), s = rng.Float(0.3f, 1.0f) * speed;
        q.vel = { std::cos(a) * s, std::sin(a) * s - speed * 0.3f };
        q.maxLife = q.life = rng.Float(0.25f, 0.6f);
        q.size = rng.Float(1.5f, 3.0f);
        q.col = c;
        parts.push_back(q);
    }
}

void Game::Text(Vec p, const std::string& s, Color c) {
    if (!s.empty()) texts.push_back({ p, s, c, 0 });
}

// ---------------------------------------------------------------- magic

void Game::CastSpell(int sp) {
    Player& p = pl;
    const int rank = p.spellRank[sp];
    const SpellDef& d = SPELLS[sp];
    if (rank <= 0) { if (noManaT <= 0) { Notice(TextFormat("%s not learned yet - find its scroll", d.name), { 200, 200, 200, 255 }); noManaT = 0.6f; } return; }
    if (p.spellCd[sp] > 0 || p.rollT > 0 || p.attackT > 0 || p.drawT > 0) return;
    const bool overload = Rank(skills::AR_OVERLOAD) && p.castCount % 5 == 4;   // every 5th spell: free and +50%
    if (!overload && p.mana < ManaCost(sp)) {
        if (noManaT <= 0) { Text({ Center(p.box).x, p.box.y - 12 }, "No mana", { 110, 170, 255, 255 }); noManaT = 0.6f; }
        return;
    }
    const float spell0 = p.st.b.spell;
    if (overload) { p.st.b.spell = (1.0f + spell0) * 1.5f - 1.0f; Text({ Center(p.box).x, p.box.y - 14 }, "OVERLOAD", { 200, 160, 255, 255 }); }
    const float mult = p.st.SpellMult() * (1.0f + 0.25f * (rank - 1));
    const Vec pc = Center(p.box), hand = { pc.x + p.facing * 16.0f, p.box.y + 14 };
    const float feetY = p.box.y + p.box.h;

    Enemy* tgt = FindTarget(560);
    if (tgt && sp != SP_FROST && std::fabs(Center(tgt->box).x - pc.x) > 4) p.facing = Center(tgt->box).x < pc.x ? -1 : 1;
    const Vec hand2 = { pc.x + p.facing * 16.0f, p.box.y + 14 };
    const float rp = 1.12f - 0.06f * rank, rv = 0.6f + 0.1f * rank;   // higher ranks sound heavier and louder
    if (sp == SP_FIRE) {
        Sfx("fire_cast", pc, rv, rp);
        const float spd = 420.0f + 20.0f * rank;              // higher ranks fly faster
        Bolt b; b.pos = hand2; b.vel = { p.facing * spd, 0 }; b.rank = rank; b.origin = hand2; b.range = BOW_RANGE;
        b.dmg = 16.8f * p.st.SpellMult() * (1.0f + FIRE_RANK_STEP * (rank - 1));   // balance: Firebolt ranks add less than other spells (its embers/burn/fire field scale too)
        if (tgt) {                                           // straight at the (predicted) target
            Vec tc = Center(tgt->box);
            float lead = std::sqrt((tc.x - hand2.x) * (tc.x - hand2.x) + (tc.y - hand2.y) * (tc.y - hand2.y)) / spd;
            tc.x += tgt->vel.x * lead * 0.8f; if (tgt->flying) tc.y += tgt->vel.y * lead * 0.8f;
            float dx = tc.x - hand2.x, dy = tc.y - hand2.y, d = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
            b.vel = { dx / d * spd, dy / d * spd };
        }
        bolts.push_back(b);
        Burst(hand, d.col, 5, 80);
    } else if (sp == SP_FROST) {
        Sfx("frost_cast", pc, rv * 0.8f, rp);
        p.novaT = 0.22f;                                      // gather frost overhead, then slam: ReleaseNova()
    } else if (sp == SP_LIGHTNING) {
        const Enemy* first = nullptr; float best = 1e9f;
        if (tgt && Dist(Center(tgt->box), pc) < 320 && LineClear(hand2, Center(tgt->box))) first = tgt;
        if (!first) for (const auto& e : enemies) {
            Vec c = Center(e.box); float dx = (c.x - pc.x) * p.facing;
            if (!e.alive || dx < -10 || dx > 290 || std::fabs(c.y - pc.y) > 130 || !LineClear(hand2, c)) continue;   // no lightning through branches or ledges
            float dd = Dist(c, pc); if (dd < best) { best = dd; first = &e; }
        }
        if (!first) { if (noManaT <= 0) { Text({ pc.x, p.box.y - 12 }, tgt ? "No clear line" : "No target", d.col); noManaT = 0.6f; } return; }
        // rank: more jumps over longer gaps; rank 3+ forks a second chain at another enemy; rank 5 stuns everything it hits
        std::vector<const Enemy*> used;
        auto Chain = [&](const Enemy* start, int jumps, float dmg) {
            SpellFx f; f.id = ++fxIds; f.kind = SP_LIGHTNING; f.life = 0.22f + 0.04f * rank; f.rank = rank; f.pts.push_back(hand);
            std::vector<const Enemy*> chain{ start };
            used.push_back(start);
            const float reach = 105.0f + 15.0f * rank;
            while ((int)chain.size() <= jumps) {
                const Enemy* nxt = nullptr; float bd = 1e9f;
                for (const auto& e : enemies) {
                    if (!e.alive || std::find(used.begin(), used.end(), &e) != used.end()) continue;
                    if (!LineClear(Center(chain.back()->box), Center(e.box))) continue;   // the arc can't jump through cover
                    float dd = Dist(Center(e.box), Center(chain.back()->box));
                    if (dd < reach && dd < bd) { bd = dd; nxt = &e; }
                }
                if (!nxt) break;
                chain.push_back(nxt); used.push_back(nxt);
            }
            for (const Enemy* ce : chain) {
                Enemy& e = const_cast<Enemy&>(*ce);
                f.pts.push_back(Center(e.box));
                DamageEnemy(e, dmg, false, (float)p.facing * 0.4f, false, true);
                if (rank >= 5 && e.alive) { e.stunT = std::max(e.stunT, e.elite ? 0.35f : 0.7f); e.vel.x = 0; }
                Burst(Center(e.box), d.col, 3 + rank / 2, 120 + 15 * rank);
                dmg *= 0.75f + 0.03f * rank;
            }
            fx.push_back(f);
        };
        Chain(first, rank, 13.0f * mult);
        Sfx("zap_small", pc, rv * 0.7f, rp);
        if (rank >= 2) Sfx("zap", Center(first->box), 0.3f + 0.14f * rank, rp);
        if (rank >= 3) {                                      // fork: a second bolt at the nearest enemy the first chain missed
            const Enemy* second = nullptr; float bd = 1e9f;
            for (const auto& e : enemies) {
                if (!e.alive || std::find(used.begin(), used.end(), &e) != used.end()) continue;
                float dd = Dist(Center(e.box), pc);
                if (dd < 300 && dd < bd && LineClear(hand2, Center(e.box))) { bd = dd; second = &e; }
            }
            if (second) Chain(second, rank / 2, 10.0f * mult);
        }
        hitStop = std::max(hitStop, 0.02f + 0.008f * rank);
        if (rank >= 4) shake = std::max(shake, 0.04f * rank);
    } else if (sp == SP_ROOT) {
        Sfx("roots", pc, rv, rp);
        const float len = 120.0f + 30.0f * rank;
        float x0 = p.facing > 0 ? p.box.x + p.box.w : p.box.x - len, x1 = x0 + len;
        float feetY = p.box.y + p.box.h;
        if (tgt && !tgt->flying && std::fabs(Center(tgt->box).x - pc.x) < 360 && LineClear(pc, Center(tgt->box))) {   // erupt under the target (if in view)
            x0 = Center(tgt->box).x - len * 0.5f; x1 = x0 + len; feetY = tgt->box.y + tgt->box.h;
        }
        const float hold = 1.5f + 0.4f * rank;
        std::vector<Enemy*> caught;
        auto Snare = [&](Enemy& e) {
            e.rootT = hold; e.vel = { 0, 0 };
            if (rank >= 5) { e.bleedT = hold; e.bleedDps = 5.0f * mult; }   // thorns
            DamageEnemy(e, 7.0f * mult, false, 0, true, true);
            caught.push_back(&e);
        };
        for (auto& e : enemies) {
            if (!e.alive || e.flying || e.box.x + e.box.w < x0 || e.box.x > x1 || std::fabs(e.box.y + e.box.h - feetY) > 70) continue;
            if (!LineClear(pc, Center(e.box))) continue;              // behind a ledge or on a branch overhead
            Snare(e);
        }
        SpellFx f; f.id = ++fxIds; f.kind = SP_ROOT; f.a = { x0, feetY }; f.b = { x1, feetY }; f.life = 0.55f + 0.08f * rank; f.rank = rank;
        fx.push_back(f);
        if (rank >= 3) {                                      // the roots spread to enemies standing near the ones caught
            const size_t n0 = caught.size();
            for (size_t i = 0; i < n0; ++i) {
                Vec c0 = Center(caught[i]->box);
                for (auto& e : enemies) {
                    if (!e.alive || e.flying || e.rootT > 0 || Dist(Center(e.box), c0) > 110 || !LineClear(c0, Center(e.box))) continue;
                    Snare(e);
                    Vec ce = Center(e.box);
                    SpellFx g2; g2.id = ++fxIds; g2.kind = SP_ROOT; g2.a = { ce.x - 40, e.box.y + e.box.h }; g2.b = { ce.x + 40, e.box.y + e.box.h };
                    g2.life = f.life; g2.rank = std::max(1, rank - 2); fx.push_back(g2);
                }
            }
        }
        Burst({ (x0 + x1) / 2, feetY }, { 110, 85, 50, 255 }, 8 + 5 * rank, 110 + 20 * rank);
    }
    p.st.b.spell = spell0;
    if (!overload) p.mana -= ManaCost(sp);
    p.castCount++;
    if (Rank(skills::AR_WARD) && p.wardCd <= 0) { p.shield = p.st.MaxHp() * 0.12f; p.shieldT = 4.0f; p.wardCd = 8.0f; }
    p.manaDelay = MANA_PAUSE;                                // mana pauses after a cast: spamming drains you
    p.spellCd[sp] = d.cooldown * (1.0f - p.st.Cdr());
    p.castT = sp == SP_FROST ? 0.5f : 0.3f; p.castSpell = sp;
    statCasts[sp]++;
}

void Game::ReleaseNova() {
    Player& p = pl;
    const int rank = std::max(1, p.spellRank[SP_FROST]);
    const float mult = p.st.SpellMult() * (1.0f + 0.25f * (rank - 1));
    const Vec pc = Center(p.box);
    const float r = 80.0f + 16.0f * rank;                   // 96 .. 160 px
    for (auto& e : enemies) {
        if (!e.alive || Dist(Center(e.box), pc) > r + e.box.w / 2 || !LineClear(pc, Center(e.box))) continue;   // the frost wave stops at platforms and ground
        DamageEnemy(e, 8.0f * mult, false, Center(e.box).x < pc.x ? -0.3f : 0.3f, false, true);
        if (!e.alive) continue;
        float fr = (1.1f + 0.25f * rank) * (e.elite || e.form == 2 ? 0.6f : 1.0f);
        e.freezeT = fr; e.slowT = fr + 2.5f; e.vel = { 0, 0 };
    }
    const Vec feet = { pc.x, p.box.y + p.box.h };
    SpellFx f; f.id = ++fxIds; f.kind = SP_FROST; f.a = feet; f.b = { r, 0 }; f.life = 0.4f + 0.04f * rank; f.rank = rank;
    Sfx(rank >= 4 ? "nova_big" : "nova", feet, 0.6f + 0.1f * rank, 1.1f - 0.05f * rank);
    Sfx("shatter", feet, 0.3f + 0.08f * rank);
    fx.push_back(f);
    if (rank >= 3) {                                          // evolution: the ground stays frozen and slows anything crossing it
        SpellFx ice; ice.id = ++fxIds; ice.kind = FX_ICEFIELD; ice.a = feet; ice.b = { r * 0.9f, 0 }; ice.life = 3.0f + 0.6f * (rank - 3); ice.rank = rank;
        fx.push_back(ice);
    }
    if (rank >= 5) {                                          // evolution: a second, wider frost wave rolls out a moment later
        SpellFx w; w.id = ++fxIds; w.kind = FX_NOVA2; w.a = feet; w.b = { r * 1.45f, 8.0f * mult * 0.6f }; w.life = 0.42f; w.rank = rank;
        fx.push_back(w);
    }
    shake = std::max(shake, 0.06f + 0.035f * rank);
    hitStop = std::max(hitStop, 0.02f + 0.01f * rank);
}

// ---- weapon upgrades: Flame Blade (golem), fire arrows (fallen adventurer, nests), ember shards (nests)
void Game::Ignite(Enemy& e, float secs, float dps) {
    if (!e.alive) return;
    if (e.burnT <= 0) e.burnTick = 0.5f;
    e.burnT = std::max(e.burnT, secs); e.burnDps = std::max(e.burnDps, dps);
}
void Game::GiveFireArrows(int n, int cap) {
    pl.fireArrowCap = std::max(pl.fireArrowCap, cap);
    pl.fireArrows = std::min(pl.fireArrows + n, pl.fireArrowCap);
    if (!unlockFire) { unlockFire = true; SaveSettings(); }
}
bool Game::GiveEmberShard() {
    if (pl.weaponRank >= 3) return false;
    if (++pl.emberShards < 3) return false;
    pl.emberShards = 0; ++pl.weaponRank;
    return true;
}
void Game::GiveFlameBlade() {
    if (pl.swordTier == 0) { pl.swordTier = 1; if (!unlockBlade) { unlockBlade = true; SaveSettings(); } return; }
    for (int i = 0; i < 3; ++i) GiveEmberShard();                  // already carrying it: its heart forges the weapons instead
}

void Game::DropScroll(Vec at, int force, bool allowUpgrade) {
    int pick = -1; bool upgrade = false;
    if (force >= 0 && pl.spellRank[force] == 0) pick = force;
    if (pick < 0) {
        std::vector<int> unknown, upgradable;
        for (int i = 0; i < NSPELL; ++i) (pl.spellRank[i] == 0 ? unknown : upgradable).push_back(i);
        for (const auto& s2 : scrolls)                     // don't drop a second copy of one already lying around
            unknown.erase(std::remove(unknown.begin(), unknown.end(), s2.spell), unknown.end());
        upgradable.erase(std::remove_if(upgradable.begin(), upgradable.end(), [&](int i) {
            return !allowUpgrade || pl.spellRank[i] >= SPELL_MAX_RANK || pl.level < SpellRankLevel(pl.spellRank[i] + 1); }), upgradable.end());
        if (!unknown.empty()) pick = unknown[rng.Int(0, (int)unknown.size() - 1)];
        else if (!upgradable.empty()) { pick = upgradable[rng.Int(0, (int)upgradable.size() - 1)]; upgrade = true; }
    }
    if (pick < 0) return;
    Scroll sc; sc.pos = at; sc.vel = { rng.Float(-60, 60), -260 }; sc.spell = pick; sc.upgrade = upgrade;
    scrolls.push_back(sc);
}

void Game::UpdateSpells(float dt) {
    std::vector<Bolt> spawned;
    auto Explode = [&](Bolt& b, Enemy* direct) {
        b.alive = false;
        const float radius = (b.shard ? 28.0f : 36.0f + 12.0f * b.rank) * (0.5f + 0.5f * b.fade), burn = b.shard ? 1.0f : FIRE_BURN_BASE + FIRE_BURN_RANK * b.rank;
        b.dmg *= b.fade; weakHit = b.fade < 0.6f;   // a far-flown bolt hits softer
        for (auto& e : enemies) {
            if (!e.alive || (b.shard && e.uid == b.skipUid)) continue;
            bool isDirect = &e == direct;
            if (!isDirect && (Dist(Center(e.box), b.pos) > radius + e.box.w / 2 || !LineClear(b.pos, Center(e.box), 10))) continue;
            DamageEnemy(e, b.dmg * (isDirect ? 1.0f : FIRE_SPLASH), false, b.vel.x < 0 ? -0.6f : 0.6f, false, true);
            if (!e.alive) continue;
            e.burnT = isDirect ? burn : burn * 0.5f; e.burnDps = b.dmg * FIRE_BURN_DPS; e.burnTick = 0.5f;
        }
        weakHit = false;
        SpellFx f; f.id = ++fxIds; f.kind = FX_EXPLODE; f.a = b.pos; f.life = 0.3f + 0.03f * b.rank; f.rank = b.shard ? 0 : (b.fade < 0.5f ? 1 : b.rank); fx.push_back(f);
        if (b.shard) Sfx("explode", b.pos, 0.3f, 1.4f);
        else { Sfx(b.rank >= 4 ? "explode_big" : "explode", b.pos, 0.55f + 0.09f * b.rank, 1.15f - 0.06f * b.rank); }
        Burst(b.pos, SPELLS[SP_FIRE].col, b.shard ? 5 : 6 + 4 * b.rank, 140 + 25 * b.rank);
        Burst(b.pos, { 255, 230, 120, 255 }, b.shard ? 2 : 3 + 2 * b.rank, 120);
        shake = std::max(shake, b.shard ? 0.02f : 0.02f + 0.025f * b.rank);
        if (!b.shard && b.rank >= 3) {                       // evolution: the bolt bursts into burning embers that arc out
            const int n = b.rank >= 5 ? 4 : 3;
            for (int i = 0; i < n; ++i) {
                float a = -PI / 2 + (i - (n - 1) / 2.0f) * 0.55f;
                Bolt s; s.shard = true; s.rank = b.rank; s.dmg = b.dmg * FIRE_EMBER; s.life = 0.9f; s.skipUid = direct ? direct->uid : -1;   // embers fly out to the others
                s.pos = { b.pos.x - b.vel.x * 0.01f, b.pos.y - 6 }; s.vel = { std::cos(a) * 230.0f, std::sin(a) * 260.0f };
                spawned.push_back(s);
            }
        }
        if (!b.shard && b.rank >= 5) {                       // evolution: the ground where it lands keeps burning
            int col = (int)(b.pos.x / TILE);
            float gy = lvl.GroundYNear(col);
            if (gy - b.pos.y < 3 * TILE) {
                SpellFx fl; fl.id = ++fxIds; fl.kind = FX_FIREFIELD; fl.a = { b.pos.x, gy }; fl.b = { 60.0f, b.dmg * FIRE_FIELD_DPS }; fl.life = 3.5f; fl.rank = b.rank;
                fx.push_back(fl);
            }
        }
    };
    for (auto& b : bolts) {
        b.life -= dt;
        if (b.shard) b.vel.y += 700.0f * dt;                 // split embers arc down
        b.pos.x += b.vel.x * dt; b.pos.y += b.vel.y * dt;
        if (rng.Chance(b.shard ? 0.3f : 0.3f + 0.1f * b.rank)) {   // ember trail
            Particle q; q.pos = { b.pos.x + rng.Float(-4, 4), b.pos.y + rng.Float(-4, 4) };
            q.vel = { -b.vel.x * 0.1f + rng.Float(-30, 30), rng.Float(-70, -20) }; q.maxLife = q.life = rng.Float(0.15f, 0.35f); q.size = 1.5f;
            q.col = rng.Chance(0.5f) ? Color{ 255, 120, 30, 255 } : Color{ 255, 210, 80, 255 }; parts.push_back(q);
        }
        if (b.life <= 0) { Explode(b, nullptr); continue; }
        if (b.range > 0) {                                     // dims and weakens past half range, gone at full range
            const float d = Dist(b.pos, b.origin);
            b.fade = RangeFalloff(d, b.range);
            if (d >= b.range) { b.alive = false; Burst(b.pos, { 255, 150, 60, 255 }, 4, 50); Sfx("fire_cast", b.pos, 0.15f, 1.8f); continue; }
        }
        int tx = (int)(b.pos.x / TILE), ty = (int)(b.pos.y / TILE);
        if (lvl.At(tx, ty) != world::Empty) { b.pos.x -= b.vel.x * dt * 0.5f; b.pos.y -= b.vel.y * dt * 0.5f; Explode(b, nullptr); continue; }   // ground, branches and platforms stop it
        for (auto& e : enemies)
            if (e.alive && !(b.shard && e.uid == b.skipUid) && b.pos.x >= e.box.x - 4 && b.pos.x <= e.box.x + e.box.w + 4 && b.pos.y >= e.box.y - 6 && b.pos.y <= e.box.y + e.box.h + 4) { Explode(b, &e); break; }
    }
    bolts.erase(std::remove_if(bolts.begin(), bolts.end(), [](const Bolt& b) { return !b.alive; }), bolts.end());
    for (const auto& s : spawned) bolts.push_back(s);

    const Vec pc = Center(pl.box);
    for (auto& sc : scrolls) {
        sc.age += dt;
        float dd = Dist(sc.pos, pc);
        if (sc.age > 0.7f && dd < 170) {                        // drifts to the player, so it can't be missed
            float k = std::min(1.0f, 7 * dt);
            sc.vel.x += ((pc.x - sc.pos.x) / std::max(dd, 1.0f) * 420 - sc.vel.x) * k;
            sc.vel.y += ((pc.y - sc.pos.y) / std::max(dd, 1.0f) * 420 - sc.vel.y) * k;
        } else {
            int tx = (int)(sc.pos.x / TILE), ty = (int)((sc.pos.y + 10 + sc.vel.y * dt) / TILE);
            if (lvl.At(tx, ty) != world::Empty && sc.vel.y > 0) sc.vel = {};
            else sc.vel.y = std::min(sc.vel.y + 700 * dt, 500.0f);
            if (sc.vel.y == 0) sc.vel.x = 0;
        }
        sc.pos.x += sc.vel.x * dt; sc.pos.y += sc.vel.y * dt;
        if (sc.pos.y > lvl.PixelH() + 32 || (sc.vel.y == 0 && lvl.IsLava((int)(sc.pos.x / TILE)))) { sc.pos = SafeDrop(sc.pos); sc.vel = {}; }   // fell into a pit / lava: back to the nearest ground
        if (sc.age > 0.4f && Dist(sc.pos, pc) < 26) {
            sc.alive = false;
            const SpellDef& d = SPELLS[sc.spell];
            int& r = pl.spellRank[sc.spell];
            SfxUi("learn", 0.8f);
            if (r == 0) { r = 1; { int k = 0; for (int i = 0; i < NSPELL; ++i) if (pl.slot[i] == sc.spell) k = i; Notice(TextFormat("Learned %s  -  press %s", d.name, KName(ctl::A_SPELL1 + k).c_str()), d.col); } }
            else { r = std::min(SPELL_MAX_RANK, r + 1); Notice(TextFormat("%s rank %d", d.name, r), d.col); }
            pl.mana = pl.st.MaxMana();
            Burst(pc, d.col, 30, 220);
        }
    }
    scrolls.erase(std::remove_if(scrolls.begin(), scrolls.end(), [](const Scroll& s2) { return !s2.alive; }), scrolls.end());

    std::vector<SpellFx> addFx;                               // spawned while iterating
    for (auto& f : fx) {
        f.t += dt;
        if (f.kind == FX_FIREFIELD) {                         // burning ground: sets anything standing in it alight
            for (auto& e : enemies)
                if (e.alive && !e.flying && std::fabs(Center(e.box).x - f.a.x) < f.b.x && std::fabs(e.box.y + e.box.h - f.a.y) < 24 && e.burnT < 0.6f) {
                    e.burnT = 1.2f; e.burnDps = std::max(e.burnDps, f.b.y); e.burnTick = std::min(e.burnTick, 0.25f);
                }
        } else if (f.kind == FX_ICEFIELD) {                   // frozen ground: slows
            for (auto& e : enemies)
                if (e.alive && !e.flying && std::fabs(Center(e.box).x - f.a.x) < f.b.x && std::fabs(e.box.y + e.box.h - f.a.y) < 30) e.slowT = std::max(e.slowT, 0.5f);
        } else if (f.kind == FX_NOVA2 && !f.done && f.t >= 0.35f) {   // the second frost wave
            f.done = true;
            for (auto& e : enemies) {
                if (!e.alive || Dist(Center(e.box), f.a) > f.b.x + e.box.w / 2) continue;
                DamageEnemy(e, f.b.y, false, Center(e.box).x < f.a.x ? -0.3f : 0.3f, false, true);
                if (!e.alive) continue;
                e.freezeT = std::max(e.freezeT, 0.8f); e.slowT = std::max(e.slowT, 2.5f); e.vel = { 0, 0 };
            }
            SpellFx w; w.id = ++fxIds; w.kind = SP_FROST; w.a = f.a; w.b = { f.b.x, 0 }; w.life = 0.55f; w.rank = 6;   // rank 6 = the wide second wave (visuals)
            addFx.push_back(w);
            Sfx("nova_big", f.a, 0.9f, 0.85f);
            shake = std::max(shake, 0.2f);
        }
    }
    for (auto& w : addFx) fx.push_back(w);
    fx.erase(std::remove_if(fx.begin(), fx.end(), [](const SpellFx& f) { return f.t >= f.life; }), fx.end());
}

// ---------------------------------------------------------------- climbing trees

void Game::UpdateClimbs(float dt) {
    const int footRow = (int)((pl.box.y + pl.box.h + 1) / TILE);
    for (size_t i = 0; i < lvl.crumbles.size(); ++i) {
        const world::Crumble& c = lvl.crumbles[i];
        auto Set = [&](uint8_t t) { for (int x = c.x0; x <= c.x1; ++x) lvl.tiles[(size_t)c.row * lvl.w + x] = t; };
        if (crumbleGone[i] > 0) {
            if (c.lair && std::any_of(enemies.begin(), enemies.end(), [](const Enemy& e) { return e.alive && e.kind == 4; })) { crumbleGone[i] = std::max(1.0f, crumbleGone[i] - dt); continue; }   // the golem's ledge stays down while the golem lives
            crumbleGone[i] -= dt;
            if (crumbleGone[i] <= 0) {                           // grows back, but never inside the player
                Box zone{ c.x0 * (float)TILE, c.row * (float)TILE, (c.x1 - c.x0 + 1) * (float)TILE, (float)TILE };
                if (Overlap(zone, pl.box)) crumbleGone[i] = 0.2f; else Set(world::Platform);
            }
            continue;
        }
        bool on = pl.onGround && footRow == c.row && pl.box.x + pl.box.w > c.x0 * TILE && pl.box.x < (c.x1 + 1) * TILE;
        if (on) {
            if (crumbleT[i] == 0) Burst({ (c.x0 + c.x1 + 1) * 0.5f * TILE, c.row * (float)TILE }, { 120, 92, 60, 255 }, 5, 50);
            crumbleT[i] += dt;
        } else crumbleT[i] = std::max(0.0f, crumbleT[i] - dt * 0.4f);
        if (crumbleT[i] > c.hold) {                             // snap!
            Set(world::Empty);
            crumbleT[i] = 0; crumbleGone[i] = 4.0f;
            if (c.lair) Notice("The ledge crumbles under you!", { 220, 190, 140, 255 });
            Sfx("crumble", { (c.x0 + c.x1 + 1) * 0.5f * TILE, c.row * (float)TILE }, 1.0f);
            for (int x = c.x0; x <= c.x1; ++x) Event(EV_BREAK, { (x + 0.5f) * TILE, c.row * (float)TILE + 4 });
            Text({ (c.x0 + c.x1 + 1) * 0.5f * TILE, c.row * (float)TILE - 10 }, "crack!", { 220, 190, 140, 255 });
            shake = std::max(shake, 0.08f);
        }
    }
    const Vec pc = Center(pl.box);
    for (size_t i = 0; i < lvl.climbs.size(); ++i) {           // treetop treasure
        if (cacheOpen[i]) continue;
        Vec cp = lvl.climbs[i].cache;
        if (std::fabs(pc.x - cp.x) > 30 || std::fabs(pl.box.y + pl.box.h - cp.y) > 24) continue;
        cacheOpen[i] = true;
        SfxUi("coins", 0.9f); SfxUi("learn", 0.5f, 1.2f);
        int xp = 60 + 45 * depth;
        for (int k = 0; k < 5; ++k) { Orb o; o.pos = { cp.x, cp.y - 16 }; o.vel = { rng.Float(-140, 140), rng.Float(-320, -160) }; o.xp = xp / 5; orbs.push_back(o); }
        Orb h; h.pos = { cp.x, cp.y - 16 }; h.vel = { 0, -260 }; h.heal = true; orbs.push_back(h);
        if (rng.Chance(0.5f)) DropItem({ cp.x, cp.y - 20 }, items::R_MAGIC, 1.5f);
        DropScroll({ cp.x, cp.y - 20 }, -1, true);
        pl.attrPoints += 1;
        pl.mana = pl.st.MaxMana();
        const float roll = rng.Float();
        if (roll < (unlockFire ? 0.25f : 0.15f)) { GiveFireArrows(10, 10); Notice("Treetop treasure!  Golden acorn (+1 attribute) and a bundle of FIRE ARROWS", Color{ 255, 140, 50, 255 }); }
        else if (roll < 0.55f && pl.weaponRank < 3) {
            if (GiveEmberShard()) Notice(TextFormat("Treetop treasure!  A third ember shard: your weapons are forged to +%d", pl.weaponRank), Color{ 255, 140, 50, 255 });
            else Notice(TextFormat("Treetop treasure!  Golden acorn (+1 attribute) and an ember shard (%d/3)", pl.emberShards), { 255, 190, 110, 255 });
        }
        else Notice("Treetop treasure!  Golden acorn: +1 attribute point", { 255, 215, 90, 255 });
        Burst({ cp.x, cp.y - 10 }, { 255, 215, 90, 255 }, 40, 260);
    }
}

// self-test: lightning, frost nova, firebolt and arrows don't pass through a platform between the hero and an enemy;
// with the platform gone the same lightning bolt does hit
bool Game::TestLineOfSight() {
    StartRun(); enemies.clear(); bolts.clear(); arrows.clear();
    for (int i = 0; i < NSPELL; ++i) pl.spellRank[i] = 3;
    pl.st.intl = 200; pl.facing = 1;
    const int cx = (int)(Center(pl.box).x / TILE), feet = (int)std::lround((pl.box.y + pl.box.h) / TILE);
    const int prow = feet - 3;                                    // a platform 3 rows over the hero's feet, a few columns wide
    std::vector<std::pair<size_t, uint8_t>> saved;
    for (int x = cx - 1; x <= cx + 5; ++x)
        for (int y = prow - 3; y <= prow; ++y) { size_t k = (size_t)y * lvl.w + x; saved.push_back({ k, lvl.tiles[k] }); lvl.tiles[k] = y == prow ? world::Platform : world::Empty; }
    SpawnWolf(pl.box.x + 60, threat);
    if (enemies.empty()) return false;
    auto Reset = [&]() {
        Enemy& w = enemies.back();
        w.alive = true; w.hp = w.maxHp = 5000; w.box.x = pl.box.x + 60; w.box.y = prow * (float)TILE - w.box.h; w.vel = {};
        w.rootT = w.stunT = 99; w.freezeT = 0; w.burnT = 0; w.bleedT = 0;
        bolts.clear(); arrows.clear(); fx.clear();
    };
    auto Hurt = [&]() { return enemies.back().hp < 5000; };
    Input none{}; forcedInput = &none;
    Reset(); lockUid = enemies.back().uid; DebugCast(SP_LIGHTNING); const bool zap = Hurt();
    Reset(); DebugCast(SP_FROST); for (int i = 0; i < 30; ++i) { UpdatePlayer(1.0f / 60); UpdateSpells(1.0f / 60); } const bool nova = Hurt();
    Reset();
    const Vec from = { Center(pl.box).x, pl.box.y + 10 }, to = Center(enemies.back().box);
    const float dx = to.x - from.x, dy = to.y - from.y, d = std::sqrt(dx * dx + dy * dy);
    Bolt b; b.pos = from; b.vel = { dx / d * 450, dy / d * 450 }; b.dmg = 50; bolts.push_back(b);
    Arrow a; a.pos = from; a.vel = { dx / d * 900, dy / d * 900 }; a.dmg = 50; arrows.push_back(a);
    for (int i = 0; i < 60; ++i) { UpdateProjectiles(1.0f / 60); UpdateSpells(1.0f / 60); }
    const bool shot = Hurt();
    for (const auto& s : saved) if (s.second == world::Platform || lvl.tiles[s.first] == world::Platform) lvl.tiles[s.first] = world::Empty;
    Reset(); pl.spellCd[SP_LIGHTNING] = 0; DebugCast(SP_LIGHTNING); const bool open = Hurt();
    forcedInput = nullptr; lockUid = -1;
    for (const auto& s : saved) lvl.tiles[s.first] = s.second;
    std::printf("line of sight: blocked zap=%d nova=%d shots=%d   open zap=%d\n", !zap, !nova, !shot, open);
    return !zap && !nova && !shot && open;
}
