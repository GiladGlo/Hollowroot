// Hollowroot - player movement, input, bot input, damage, XP
#include "GameInternal.h"

// ---------------------------------------------------------------- player

void Game::UpdatePlayer(float dt) {
    Player& p = pl;
    const rpg::Stats& st = p.st;
    p.invuln = std::max(0.0f, p.invuln - dt);
    p.hurtFlash = std::max(0.0f, p.hurtFlash - dt);
    p.rollCd = std::max(0.0f, p.rollCd - dt);
    p.bowCd = std::max(0.0f, p.bowCd - dt);
    p.bowAnim = std::max(0.0f, p.bowAnim - dt);
    p.comboWindow = std::max(0.0f, p.comboWindow - dt);
    p.jumpBuf = std::max(0.0f, p.jumpBuf - dt);
    p.dropT = std::max(0.0f, p.dropT - dt);
    p.castT = std::max(0.0f, p.castT - dt);
    if (p.novaT > 0 && (p.novaT -= dt) <= 0) { p.novaT = 0; ReleaseNova(); }
    for (float& c : p.spellCd) c = std::max(0.0f, c - dt);
    if (p.manaDelay > 0) p.manaDelay -= dt;
    else p.mana = std::min(st.MaxMana(), p.mana + st.ManaRegen() * dt);

    Input in;
    if (forcedInput) in = *forcedInput;
    else if (bot) in = BotInput(dt);
    else {
        in = { KLeft(), KRight(), KDown(), KJumpP(), KJumpH(), KAttack(), KBow(), KRoll(), KSpell(), KBowHeld(), KSprint() };
        in.downP = KDownP();
        if (in.spell >= 0) in.spell = p.slot[in.spell];          // keys follow the order set on the character screen
    }
    if (Enemy* t = FindTarget(560)) curTarget = t->uid; else curTarget = -1;
    if (debugHoldBow) { in.bow = !p.drawing; in.bowHeld = true; }
    if (debugWalk) in.right = true;
    int dir = (in.right ? 1 : 0) - (in.left ? 1 : 0);
    p.exhaustT = std::max(0.0f, p.exhaustT - dt);
    p.hangCd = std::max(0.0f, p.hangCd - dt);
    p.pullT = std::max(0.0f, p.pullT - dt);
    const bool tired = p.exhaustT > 0;

    // ---- hanging from a ledge: stamina drains; Jump pulls up, Down (or running out of stamina) lets go
    if (p.hanging) {
        p.vel = {}; p.onGround = false; p.peakY = p.box.y;
        SpendStamina(4.0f * dt);
        if (in.jumpP && p.stamina >= 6 && !tired) {
            SpendStamina(6);
            p.hanging = false; p.pullT = 0.22f;
            p.box.y = p.hangTop - p.box.h - 0.1f;
            if (!p.hangUnder) p.box.x = p.facing > 0 ? p.hangCol * (float)TILE + 1 : (p.hangCol + 1) * (float)TILE - p.box.w - 1;
            p.hangUnder = false;
            p.onGround = true; p.peakY = p.box.y; p.jumpBuf = 0; p.coyote = 0; p.lastSafe = { p.box.x, p.box.y };
            Event(EV_JUMP, { Center(p.box).x, p.box.y + p.box.h });
            return;                                           // the Space press is used up by the pull-up (no extra jump)
        } else if (in.downP || p.stamina <= 0 || p.exhaustT > 0) {   // let go (Down again): drop through the branch below the hands
            p.hanging = false; p.hangCd = 0.4f; p.vel.y = 40;
            if (p.hangUnder) { p.dropT = 0.2f; p.hangUnder = false; }
        }
        if (p.hanging) return;
    }
    if (p.staminaDelay > 0) p.staminaDelay -= dt;
    else if (!p.sprinting && !(p.drawing && p.drawHold > BOW_DRAW)) p.stamina = std::min(st.MaxStamina(), p.stamina + st.StaminaRegen() * dt);

    p.rollBuf = in.roll ? 0.25f : std::max(0.0f, p.rollBuf - dt);
    // Roll
    const float rollCost = Has(items::L_WINDRUNNERS) ? 0.0f : 10.0f * std::max(0.0f, 1.0f - 0.3f * Rank(skills::HU_EVADE));
    if (in.roll && p.rollT <= 0 && p.rollCd <= 0 && p.stamina >= rollCost && !tired) {
        p.rollT = 0.30f; p.rollCd = st.RollCooldown(); if (rollCost > 0) SpendStamina(rollCost);
        if (Rank(skills::BL_RIPOSTE)) p.riposteT = 1.5f;              // roll + 1.2 s
        Sfx("roll", Center(p.box), 0.8f);
        p.invuln = std::max(p.invuln, 0.30f); p.attackT = 0;
        if (dir) p.facing = dir;
        Event(EV_ROLL, { Center(p.box).x, p.box.y + p.box.h }, (float)p.facing);
    }
    if (p.rollT > 0) {
        p.rollT -= dt;
        p.vel.x = p.facing * 420.0f;
    } else {
        float target = dir * st.MoveSpeed();
        // sprint: keep holding Shift while moving (a tap of Shift is still the roll)
        p.sprinting = in.sprint && dir != 0 && !tired && p.stamina > 0 && p.attackT <= 0 && !p.drawing && p.castT <= 0;
        if (p.sprinting) { target *= 1.45f; SpendStamina(12.0f * dt); }
        if (tired) target *= 0.6f;
        if (p.attackT > 0 && p.onGround) target *= 0.3f;
        if (p.drawT > 0 && p.onGround) target *= 0.35f;           // slow down while drawing the bow
        if (p.castT > 0 && p.onGround) target *= 0.5f;
        float accel = p.onGround ? (dir ? 2000.0f : 2400.0f) : 1400.0f;
        p.vel.x = Approach(p.vel.x, target, accel * dt);
        if (dir && p.attackT <= 0 && p.castT <= 0) p.facing = dir;   // the bow can be swung round mid-draw
    }

    // Jump (buffer + coyote time), drop-through with Down + Jump
    if (in.jumpP) p.jumpBuf = 0.12f;
    p.coyote = p.onGround ? 0.10f : std::max(0.0f, p.coyote - dt);
    if (p.jumpBuf > 0 && p.coyote > 0) { p.vel.y = -JUMP_V; p.jumpBuf = 0; p.coyote = 0; if (p.onGround) Event(EV_JUMP, { Center(p.box).x, p.box.y + p.box.h }); Sfx("jump", Center(p.box), 0.6f); }
    float g = (p.vel.y < 0 && !in.jumpH) ? GRAVITY * 2.2f : GRAVITY;
    p.vel.y = std::min(p.vel.y + g * dt, MAX_FALL);

    p.hpRegenDelay=std::max(0.f,p.hpRegenDelay-dt);
    const bool bossCombat=lvl.throneTerrace && throne.active;
    const float regen=bossCombat?0.f:st.HpRegen();
    if(p.hpRegenDelay<=0)p.hp=std::min(st.MaxHp(),p.hp+regen*dt);
    p.riposteT = std::max(0.0f, p.riposteT - dt); p.wardCd -= dt;
    if (p.shieldT > 0) { p.shieldT -= dt; if (p.shieldT <= 0) p.shield = 0; }

    // Melee: 3-hit combo
    if (in.attack && p.attackT <= 0 && p.rollT <= 0) {
        if (tired || p.stamina < 1) { if (noManaT <= 0) { Text({ Center(p.box).x, p.box.y - 12 }, "Too tired", { 255, 140, 110, 255 }); noManaT = 0.6f; } goto noSwing; }
        p.combo = p.comboWindow > 0 ? (p.combo % 3) + 1 : 1;
        SpendStamina(p.combo == 3 ? 7.0f : 4.0f);
        p.attackT = p.combo == 3 ? 0.36f : 0.28f;
        Sfx("swing", Center(p.box), p.combo == 3 ? 1.0f : 0.8f, p.combo == 3 ? 0.85f : 1.0f + 0.06f * p.combo);
        p.comboWindow = p.attackT + 0.35f;
        p.swingId++;
        p.vel.x += p.facing * 60.0f;
    }
noSwing:
    if (p.attackT > 0) {
        float dur = p.combo == 3 ? 0.36f : 0.28f, el = dur - p.attackT;
        if (el >= 0.05f && el <= 0.17f) {
            float w = (p.combo == 3 ? 46.0f : 36.0f) * (1.0f + 0.15f * Rank(skills::BL_SWEEP)), h = p.combo == 3 ? 40.0f : 32.0f;
            Box hb{ p.facing > 0 ? p.box.x + p.box.w : p.box.x - w, p.box.y + p.box.h / 2 - h / 2 - 2, w, h };
            for (auto& e : enemies) {
                if (!e.alive || e.lastSwingHit == p.swingId || !Overlap(hb, e.box)) continue;
                e.lastSwingHit = p.swingId;
                bool crit = rng.Chance(st.CritChance());
                const bool rip = p.riposteT > 0;
                if (rip) { crit = true; p.riposteT = 0; }
                float dmg = 12.0f * st.MeleeMult() * WeaponMult() * (p.swordTier ? 1.35f : 1.0f) * (p.combo == 3 ? 1.5f + 0.2f * Rank(skills::BL_SWEEP) : 1.0f) * (crit ? st.CritMult() : 1.0f);
                if (rip) dmg *= 1.3f;
                if (Rank(skills::BL_BERSERK) && p.hp < st.MaxHp() * 0.4f) dmg *= 1.3f;
                if (Rank(skills::BL_EXECUTE) && e.hp < e.maxHp * 0.3f) dmg *= 1.5f;
                DamageEnemy(e, dmg, crit, (float)p.facing);
                if (st.b.lifesteal > 0) p.hp = std::min(st.MaxHp(), p.hp + dmg * st.b.lifesteal);
                if (Rank(skills::AR_SPELLBLADE)) p.mana = std::min(st.MaxMana(), p.mana + 2.0f);
                if (Has(items::L_BLOODFANG) && e.alive) { e.bleedT = std::max(e.bleedT, 3.0f); e.bleedDps = std::max(e.bleedDps, dmg * 0.15f); }
                if (Has(items::L_EMBERGRIPS) && !p.swordTier) Ignite(e, 2.5f, dmg * 0.25f);
                if (p.swordTier) Ignite(e, 3.0f, dmg * 0.3f);            // Flame Blade: sets them alight
                hitStop = 0.04f;
            }
        }
        p.attackT -= dt;
    }

    // Bow: press to draw; hold to charge (speed, damage, range; full draw = crit); release fires.
    // A tap still fires a quick shot once the short draw (BOW_DRAW) is done. Arrows are aimed at the current target.
    if (in.bow && !p.drawing && p.bowCd <= 0 && p.rollT <= 0 && p.attackT <= 0 && p.castT <= 0) { p.drawing = true; p.drawHold = 0; p.charge = 0; Sfx("bow_draw", Center(p.box), 0.7f); }
    if (p.drawing && (p.rollT > 0 || p.hurtFlash > 0)) { p.drawing = false; p.bowAnim = 0; aimArc.clear(); }   // interrupted
    if (p.drawing) {
        p.drawHold += dt;
        if (p.drawHold > BOW_DRAW) SpendStamina(9.0f * dt);   // holding a charged draw is tiring
        const bool shaky = p.stamina <= 0;
        if (!shaky) p.charge = std::clamp((p.drawHold - BOW_DRAW) / (0.84f / (1.0f + 0.2f * Rank(skills::HU_DRAW))), 0.0f, 1.0f);
        p.bowAnim = BOW_ANIM - std::min(p.drawHold, BOW_DRAW - 0.001f);    // hold the full-draw pose
        Enemy* t = FindTarget(560);
        if (t) {
            const float tdx = Center(t->box).x - Center(p.box).x;
            if (dir != 0) { if (tdx * p.facing < -4) t = nullptr; }   // turning away from the target: aim where the hero faces
            else if (std::fabs(tdx) > 4) p.facing = tdx < 0 ? -1 : 1;  // no direction held: auto-aim turns to the target
        }
        const Vec from = { Center(p.box).x + p.facing * 12.0f, p.box.y + 5 };   // at the bow grip: the skinned hero holds the bow at shoulder height
        const float speed = 520.0f + 380.0f * p.charge;
        const Vec v = ArrowVel(from, speed, t);
        p.aimAng = std::atan2(-v.y, std::fabs(v.x));
        aimArc.clear();
        if (p.drawHold > BOW_DRAW) {                          // trajectory preview
            Vec q = from, w = v;
            for (int i = 0; i < 60; ++i) {
                for (int k = 0; k < 3; ++k) { w.y += ARROW_G * 0.012f; q.x += w.x * 0.012f; q.y += w.y * 0.012f; }
                if (lvl.At((int)(q.x / TILE), (int)(q.y / TILE)) != world::Empty) break;   // branches and platforms stop arrows too
                aimArc.push_back(q);
            }
        }
        if ((!in.bowHeld || shaky) && p.drawHold >= BOW_DRAW) {
            if (shaky && in.bowHeld) { p.charge *= 0.5f; Text({ Center(p.box).x, p.box.y - 12 }, "shaky!", { 255, 160, 120, 255 }); }
            Arrow a;
            a.pos = from; a.vel = v; a.charge = p.charge; a.origin = from; a.range = BOW_RANGE * (1.0f + 0.4f * p.charge);
            a.crit = p.charge >= 0.98f || rng.Chance(st.CritChance());
            a.dmg = 9.0f * st.RangedMult() * WeaponMult() * (1.0f + 1.5f * p.charge) * (a.crit ? st.CritMult() : 1.0f);
            a.life = 2.6f;
            if (p.fireOn && p.fireArrows > 0) { a.fire = true; --p.fireArrows; a.dmg *= 1.15f; Sfx("fire_cast", Center(p.box), 0.3f, 1.4f); }
            if (Has(items::L_MOONSTRING)) a.pierce = 99; else if (Rank(skills::HU_PIERCE) && p.charge >= 0.98f) a.pierce = 3;
            if (Has(items::L_EMBERGRIPS)) a.fire = true;
            arrows.push_back(a);
            if (Rank(skills::HU_VOLLEY) && p.charge >= 0.98f)            // Volley: two more arrows fanned out
                for (int k = -1; k <= 1; k += 2) {
                    Arrow b2 = a; const float an = 0.11f * k, c = std::cos(an), s2 = std::sin(an);
                    b2.vel = { a.vel.x * c - a.vel.y * s2, a.vel.x * s2 + a.vel.y * c }; b2.dmg *= 0.5f; b2.crit = false;
                    arrows.push_back(b2);
                }
            Sfx("bow_release", Center(p.box), 0.8f + 0.2f * p.charge, 1.1f - 0.2f * p.charge);
            p.drawing = false; p.bowCd = 0.34f; p.bowAnim = BOW_ANIM - BOW_DRAW; aimArc.clear();
        }
    } else p.aimAng *= 0.8f;
    p.drawT = p.drawing ? 1.0f : 0.0f;                        // flag used elsewhere: slows movement, blocks casting

    if (in.spell >= 0) CastSpell(in.spell);

    // ---- Down on a branch: lower yourself to hang beneath it (Down again drops, Jump climbs back up)
    if (in.downP && p.onGround && !tired && p.stamina > 2 && p.rollT <= 0 && p.attackT <= 0 && !p.drawing && p.hangCd <= 0) {
        const int fr = (int)((p.box.y + p.box.h + 1) / TILE);
        const int cxm = (int)((p.box.x + p.box.w / 2) / TILE);
        if (lvl.At(cxm, fr) == world::Platform && lvl.At(cxm, fr + 1) == world::Empty && lvl.At(cxm, fr + 2) != world::Solid) {
            p.hanging = true; p.hangUnder = true; p.hangCol = cxm; p.hangTop = fr * (float)TILE;
            p.box.y = p.hangTop - 4;
            p.vel = {}; p.onGround = false; p.peakY = p.box.y;
            return;
        }
    }

    // ---- ledge grab: falling past the top of a ledge/branch while holding toward it
    if (!p.onGround && p.vel.y > 0 && dir != 0 && p.hangCd <= 0 && p.rollT <= 0 && !tired && p.stamina > 2 && p.attackT <= 0 && !p.drawing) {
        int cx = dir > 0 ? (int)((p.box.x + p.box.w + 3) / TILE) : (int)((p.box.x - 3) / TILE);
        int r = (int)((p.box.y + 8) / TILE);
        float top = r * (float)TILE;
        bool ledge = lvl.At(cx, r) != world::Empty && lvl.At(cx, r - 1) == world::Empty && lvl.At(cx, r - 2) != world::Solid;
        bool reach = top >= p.box.y - 2 && top <= p.box.y + 16;
        int ownCol = dir > 0 ? (int)((p.box.x + p.box.w - 1) / TILE) : (int)((p.box.x + 1) / TILE);
        if (ledge && reach && ownCol != cx && lvl.At(ownCol, r) == world::Empty) {
            p.hanging = true; p.hangCol = cx; p.hangTop = top; p.facing = dir;
            p.box.y = top - 4;
            p.box.x = dir > 0 ? cx * (float)TILE - p.box.w - 0.5f : (cx + 1) * (float)TILE + 0.5f;
            p.vel = {}; p.peakY = p.box.y;
            return;
        }
    }
    const bool wasOnGround = p.onGround; const float fallV = p.vel.y;
    world::MoveAndCollide(lvl, p.box, p.vel, dt, p.onGround, p.dropT > 0);
    if (!wasOnGround && p.onGround && fallV > 300) { Event(EV_LAND, { Center(p.box).x, p.box.y + p.box.h }, fallV); Sfx("land", Center(p.box), std::min(1.0f, fallV / 800.0f)); p.stepDist = 0; }
    if (p.onGround && std::fabs(p.vel.x) > 20 && p.rollT <= 0) {                // footsteps: grass, or wood on branches / decks
        p.stepDist += std::fabs(p.vel.x) * dt;
        if (p.stepDist > 34) {
            p.stepDist = 0;
            const bool wood = lvl.At((int)((p.box.x + p.box.w / 2) / TILE), (int)((p.box.y + p.box.h + 2) / TILE)) == world::Platform;
            Sfx(wood ? "step_wood" : "step_grass", { Center(p.box).x, p.box.y + p.box.h }, p.sprinting ? 0.55f : 0.4f);
        }
    }
    if (!p.onGround) p.peakY = std::min(p.peakY, p.box.y);
    else {
        if (!wasOnGround) {                                   // falling damage beyond 5 tiles: 4% max HP per extra tile, a roll on landing cuts it to 40%
            float tiles = (p.box.y - p.peakY) / TILE;
            if (tiles > 5.0f) {
                float dmg = st.MaxHp() * 0.04f * (tiles - 5.0f);
                bool rolled = p.rollT > 0 || p.rollBuf > 0;
                if (rolled) { dmg *= 0.4f; Text({ Center(p.box).x, p.box.y - 24 }, "ROLL!", { 160, 230, 255, 255 }); }
                p.hp -= dmg; p.hurtFlash = 0.25f; shake = std::max(shake, 0.2f + 0.02f * tiles);
                Text(Center(p.box), "-" + std::to_string((int)std::ceil(dmg)), { 255, 80, 80, 255 });
                Event(EV_LAND, { Center(p.box).x, p.box.y + p.box.h }, 1400);
            }
        }
        p.peakY = p.box.y;
    }
    if (p.onGround) {
        int c0 = (int)(p.box.x / TILE), c1 = (int)((p.box.x + p.box.w) / TILE);
        int row = (int)((p.box.y + p.box.h + 1) / TILE);
        if (lvl.At(c0, row) != world::Empty && lvl.At(c1, row) != world::Empty && !lvl.IsLava(c0) && !lvl.IsLava(c1)) p.lastSafe = { p.box.x, p.box.y };
    }

    // Lava: a quarter of max HP, set alight, and flung back onto the nearer bank
    for (const auto& lv : lvl.lava) {
        const float lx0 = lv.x0 * (float)TILE, lx1 = (lv.x1 + 1) * (float)TILE, cx = Center(p.box).x;
        if (cx < lx0 + 2 || cx > lx1 - 2 || p.box.y + p.box.h < lv.row * (float)TILE + 12) continue;
        p.invuln = 0;
        const bool left = cx - lx0 < lx1 - cx;
        DamagePlayer(st.MaxHp() * 0.25f, left ? -1.0f : 1.0f);
        p.burnT = 2.0f; p.burnTick = 0.5f;
        p.box.x = left ? lx0 - p.box.w - 4 : lx1 + 4;
        p.box.y = lv.row * (float)TILE - p.box.h - 1;
        p.vel = { (left ? -1.0f : 1.0f) * 160.0f, -380.0f }; p.peakY = p.box.y;
        p.hanging = false; p.rollT = 0;
        p.invuln = 1.0f;
        Text({ cx, p.box.y - 20 }, "BURNED!", { 255, 150, 40, 255 });
        Sfx("explode", { cx, lv.row * (float)TILE }, 0.6f, 1.4f);
        Burst({ cx, lv.row * (float)TILE }, { 255, 140, 40, 255 }, 16, 220);
        Event(EV_BREAK, { cx, lv.row * (float)TILE }, 0, { 255, 120, 30, 255 });
        break;
    }
    if (p.burnT > 0) {                                       // after-burn: three small ticks, embers off the hero
        p.burnT -= dt; p.burnTick -= dt;
        if (rng.Chance(dt * 18)) {
            Particle q; q.pos = { p.box.x + rng.Float(0, p.box.w), p.box.y + rng.Float(0, p.box.h * 0.7f) };
            q.vel = { rng.Float(-20, 20), rng.Float(-160, -90) }; q.maxLife = q.life = rng.Float(0.2f, 0.4f); q.size = 1.6f;
            q.col = rng.Chance(0.5f) ? Color{ 255, 150, 40, 255 } : Color{ 255, 220, 90, 255 }; parts.push_back(q);
        }
        if (p.burnTick <= 0 && p.burnT > 0) {
            p.burnTick = 0.6f;
            float d = st.MaxHp() * 0.02f; p.hp -= d;
            Text(Center(p.box), "-" + std::to_string((int)std::ceil(d)), { 255, 150, 60, 255 });
        }
    }

    // Fell into a pit: lose 25% max HP, respawn at last safe ground
    if (p.box.y > lvl.PixelH() + 64) {
        p.invuln = 0;
        DamagePlayer(st.MaxHp() * 0.25f, 0);
        p.box.x = p.lastSafe.x; p.box.y = p.lastSafe.y; p.vel = {}; p.peakY = p.box.y;
        p.invuln = 1.0f;
    }
}

// Simple auto-player for screenshot / balance runs (--bot): walk right, fight what's close, jump gaps
Game::Input Game::BotInput(float dt) {
    if (lvl.throneTerrace) return KingBotInput(dt);
    Input in{};
    botT += dt;
    if (pl.hanging) {                                            // on a ledge: pull up as soon as there's the stamina for it
        in.right = pl.facing > 0; in.left = pl.facing < 0;
        in.jumpP = in.jumpH = pl.stamina >= 7 && std::fmod(botT, 0.25f) < dt;
        return in;
    }
    Vec pc = Center(pl.box);
    const Enemy* near = nullptr;
    float best = 1e9f;
    for (const auto& e : enemies) {
        float d = std::fabs(Center(e.box).x - pc.x);
        if (d < best) { best = d; near = &e; }
    }
    int col = (int)(pc.x / TILE), row = (int)((pl.box.y + pl.box.h + 2) / TILE);
    if (near && best < 300 && std::fmod(botT, 0.5f) < dt) {         // spells, by priority
        int close = 0;
        for (const auto& e : enemies) if (Dist(Center(e.box), pc) < 100) close++;
        auto Ok = [&](int s) { return pl.spellRank[s] > 0 && pl.spellCd[s] <= 0 && pl.mana >= ManaCost(s); };
        if (close >= 2 && Ok(SP_FROST)) in.spell = SP_FROST;
        else if (best < 150 && close >= 2 && Ok(SP_ROOT)) in.spell = SP_ROOT;
        else if (enemies.size() >= 3 && best < 250 && Ok(SP_LIGHTNING)) in.spell = SP_LIGHTNING;
        else if (best > 80 && Ok(SP_FIRE)) in.spell = SP_FIRE;
        if (in.spell >= 0 && (Center(near->box).x < pc.x ? -1 : 1) != pl.facing) { in.left = Center(near->box).x < pc.x; in.right = !in.left; }
        if (in.spell >= 0) return in;
    }
    const float ndy = near ? std::fabs(Center(near->box).y - pc.y) : 0;
    if (near && best < 70 && ndy > 44) {                          // enemy on a ledge above / below: sword can't reach -> shoot it
        if (std::fmod(botT, 0.9f) < dt) in.bow = true;
        if ((Center(near->box).x < pc.x ? -1 : 1) != pl.facing) { in.left = Center(near->box).x < pc.x; in.right = !in.left; }
    } else if (near && best < 70) {
        bool left = Center(near->box).x < pc.x;
        if ((left ? -1 : 1) != pl.facing) { in.left = left; in.right = !left; }
        in.attack = std::fmod(botT, 0.3f) < dt;
        in.roll = near->ai == Enemy::Lunge && std::fmod(botT, 1.7f) < dt;
    } else if (near && best < 300 && std::fmod(botT, 0.9f) < dt) {
        in.bow = true;
        if ((Center(near->box).x < pc.x ? -1 : 1) != pl.facing) in.left = Center(near->box).x < pc.x, in.right = !in.left;
    } else if (ShaftBot(in)) {                                    // depth 8: climbing the broken stair shaft
    } else if (col > (int)(lvl.exit.x / TILE)) {                 // walked past the exit: go back to it
        in.left = true;
    } else {
        in.right = true;
        bool pitAhead = lvl.At(col + 2, row) == world::Empty && lvl.At(col + 1, row) == world::Empty;
        pitAhead = pitAhead || lvl.IsLava(col + 1) || lvl.IsLava(col + 2);      // jump lava flows like gaps
        bool wallAhead = lvl.IsSolid(col + 1, row - 1);
        in.jumpP = in.jumpH = pl.onGround && (pitAhead || wallAhead);
        if (!pl.onGround && pl.vel.y < 0) in.jumpH = true;
    }
    return in;
}

void Game::DamagePlayer(float dmg, float knockDir) {
    if (pl.invuln > 0) return;
    dmg *= 1.0f - pl.st.Reduction(depth);                           // armor
    if (Rank(skills::BL_BERSERK) && pl.hp < pl.st.MaxHp() * 0.4f) dmg *= 0.9f;
    if (pl.shield > 0) {                                            // Arcane Ward soaks it first
        const float a = std::min(pl.shield, dmg); pl.shield -= a; dmg -= a;
        Burst(Center(pl.box), { 140, 190, 255, 255 }, 6, 110);
    }
    pl.hp -= dmg;
    if(dmg>0)pl.hpRegenDelay=4;
    if (pl.hp > 0) Sfx("hurt", Center(pl.box), 0.8f);
    pl.invuln = 0.7f; pl.hurtFlash = 0.2f;
    if (!Has(items::L_STONEHEART)) { pl.vel.x = knockDir * 220.0f; pl.vel.y = -220.0f; }
    pl.attackT = 0;
    shake = 0.25f;
    Text(Center(pl.box), "-" + std::to_string((int)std::ceil(dmg)), { 255, 80, 80, 255 });
    Burst(Center(pl.box), { 200, 30, 40, 255 }, 8, 120);
}

void Game::GainXp(int xp) {
    if (pl.level >= rpg::kMaxLevel) return;
    if (Blessed()) xp = (int)std::ceil(xp * 1.1f);               // Soul's Blessing
    pl.xp += xp;
    while (pl.level < rpg::kMaxLevel && pl.xp >= rpg::XpToNext(pl.level)) {
        pl.xp -= rpg::XpToNext(pl.level);
        pl.level++;
        pl.attrPoints += 3;
        pl.skillPoints += 1;
        const float health=pl.hp;
        if(bot && lvl.throneTerrace) {
            pl.st.str+=2;pl.st.vit+=1;pl.attrPoints-=3;
            if(pl.tree[skills::AR_ATTUNE]<skills::NODES[skills::AR_ATTUNE].maxRank) {++pl.tree[skills::AR_ATTUNE];--pl.skillPoints;}
        }
        RecalcBonus();
        pl.hp=std::min(health,pl.st.MaxHp());
        Text({ Center(pl.box).x, pl.box.y - 16 }, "LEVEL UP!", { 255, 220, 80, 255 });
        SfxUi("levelup", 0.8f);
        Burst(Center(pl.box), { 255, 220, 80, 255 }, 30, 200);
    }
}

// Bot: climb the shaft's landings (3 rows apart, alternating sides) up to the lip.
bool Game::ShaftBot(Input& in) {
    if (lvl.exitKind != 2) return false;
    const Vec pc = Center(pl.box);
    const int col = (int)(pc.x / TILE), feet = (int)std::lround((pl.box.y + pl.box.h) / TILE);
    if (col < lvl.featX - 1 || col > lvl.featX1 + 1 || feet <= lvl.featRow) return false;
    static int tx0 = -1, tx1 = -1, trow = -1;                      // the lowest landing (or the lip) above the feet; kept while airborne
    if (pl.onGround || trow < 0) {
        tx0 = tx1 = trow = -1;
        for (int r = feet - 1; r >= feet - 4 && trow < 0; --r)
            for (int x = lvl.featX; x <= std::min(lvl.w - 1, lvl.featX1 + 2); ++x)
                if (lvl.At(x, r) != world::Empty && lvl.At(x, r - 1) == world::Empty) { if (tx0 < 0) tx0 = x; tx1 = x; trow = r; }
    }
    if (trow < 0) return false;
    if (pl.hanging) { in.jumpP = in.jumpH = true; return true; }   // pull up
    const float L0 = tx0 * (float)TILE, R0 = (tx1 + 1) * (float)TILE;
    if (pl.onGround && pc.x > L0 - 8 && pc.x < R0 + 8) { in.left = true; return true; }   // under it (shaft floor): step out to the side first
    in.right = pc.x < L0; in.left = pc.x > R0;
    const float edge = in.right ? L0 - pc.x : pc.x - R0;            // distance to the landing's near edge
    if (pl.onGround && edge < 22) { std::swap(in.left, in.right); return true; }   // too close: under-cut the plank -> back off a step
    if (pl.onGround && edge < 60) in.jumpP = in.jumpH = true;
    else in.jumpH = !pl.onGround && pl.vel.y < 0;
    return true;
}
