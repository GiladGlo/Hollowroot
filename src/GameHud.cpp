// Hollowroot - HUD, character panel, overlays (2D)
#include "GameInternal.h"

// ---------------------------------------------------------------- rendering

void Game::DrawHud() {
    float maxHp = pl.st.MaxHp();
    const float lowK = LowHp();
    float beat = 0;                                              // 0..1 heartbeat pulse ("lub-dub") in step with the sound
    if (lowK > 0 && heartPeriod > 0) {
        const float ph = heartT;
        beat = std::exp(-ph * 9.0f) + (ph > 0.19f ? 0.7f * std::exp(-(ph - 0.19f) * 9.0f) : 0.0f);
        beat = std::min(1.0f, beat);
        // red edges: fade in below 35% HP, stronger and wider when critical
        const float a = std::min(1.0f, (0.32f + 0.4f * lowK) * (0.55f + 0.45f * beat));
        const Color r{ 160, 0, 12, (unsigned char)(255 * a) }, z{ 160, 0, 12, 0 };
        const int tv = (int)(34 + 40 * lowK), th = (int)(60 + 70 * lowK);
        DrawRectangleGradientV(0, 0, VW, tv, r, z);
        DrawRectangleGradientV(0, VH - tv, VW, tv, z, r);
        DrawRectangleGradientH(0, 0, th, VH, r, z);
        DrawRectangleGradientH(VW - th, 0, th, VH, z, r);
        // a way out: point to the nearest healing orb or the campfire when it's off to the side
        const Vec pc = Center(pl.box);
        float best = 1e9f; Vec tgt{}; bool fire = false;
        for (const auto& o : orbs) if (o.alive && o.heal && std::fabs(o.pos.x - pc.x) < best) { best = std::fabs(o.pos.x - pc.x); tgt = o.pos; }
        if (campfire.x > 0 && std::fabs(campfire.x - pc.x) < best && std::fabs(campfire.x - pc.x) < 60 * TILE) { best = std::fabs(campfire.x - pc.x); tgt = campfire; fire = true; }
        if (best < 1e8f && best > 260) {
            const bool right = tgt.x > pc.x;
            const float ax = right ? VW - 18.0f : 18.0f, ay = VH * 0.5f, d = right ? 1.0f : -1.0f, bob = 3 * std::sin(time * 6);
            const Color gc{ 120, 255, 150, (unsigned char)(170 + 85 * beat) };
            DrawTriangle({ ax + d * (8 + bob), ay }, { ax - d * (4 - bob), right ? ay - 9 : ay + 9 }, { ax - d * (4 - bob), right ? ay + 9 : ay - 9 }, gc);
            const char* lbl = TextFormat("%s %dm", fire ? "campfire" : "heal", (int)(best / TILE));
            const int lw = MeasureText(lbl, 10);
            DrawText(lbl, right ? (int)ax - 12 - lw : (int)ax + 12, (int)ay - 5, 10, gc);
        }
    }
    DrawRectangle(8, 8, 124, 12, { 0, 0, 0, 160 });
    DrawRectangle(10, 10, (int)(120 * std::max(0.0f, pl.hp) / maxHp), 8, lowK > 0 ? Color{ (unsigned char)(200 + 55 * beat), (unsigned char)(50 + 60 * beat), 60, 255 } : Color{ 200, 50, 60, 255 });
    DrawText(TextFormat("%d/%d", (int)std::ceil(std::max(0.0f, pl.hp)), (int)maxHp), 14, 9, 10, WHITE);
    DrawRectangle(8, 22, 124, 6, { 0, 0, 0, 160 });
    bool exh = pl.exhaustT > 0 && std::fmod(time, 0.25f) < 0.13f;
    DrawRectangle(10, 23, (int)(120 * pl.stamina / pl.st.MaxStamina()), 4, exh ? Color{ 230, 70, 60, 255 } : pl.sprinting ? Color{ 160, 240, 140, 255 } : Color{ 90, 200, 110, 255 });
    DrawRectangle(8, 29, 124, 7, { 0, 0, 0, 160 });
    DrawRectangle(10, 30, (int)(120 * pl.mana / pl.st.MaxMana()), 5, { 70, 130, 255, 255 });
    DrawText(TextFormat("Lv %d", pl.level), 138, 9, 10, { 255, 230, 140, 255 });
    if (Blessed()) {                                           // Soul's Blessing: a little wisp in a halo, +10% XP this depth
        const int bx = 146 + MeasureText(TextFormat("Lv %d", pl.level), 10), by = 14;
        const float pulse = 0.8f + 0.2f * std::sin(time * 3);
        DrawCircleGradient(bx, by, 7 * pulse, { 170, 215, 255, 200 }, { 90, 140, 255, 0 });
        DrawCircleLines(bx, by, 6, { 190, 225, 255, 120 });
        DrawCircle(bx, by - 1, 2, WHITE);
        DrawText("+10%", bx + 9, 9, 10, { 170, 215, 255, 255 });
    }
    if (const Enemy* b = Boss()) {                                  // boss health bar, top centre
        const int bw = 240, bx = VW / 2 - bw / 2, byb = 40;
        const char* nm = b->form == 2 ? "ANCIENT CRYSTAL GOLEM" : b->form == 1 ? "GREATER CRYSTAL GOLEM" : "CRYSTAL GOLEM";
        DrawText(nm, VW / 2 - MeasureText(nm, 10) / 2, byb - 12, 10, { 170, 230, 255, 255 });
        DrawRectangle(bx - 2, byb - 2, bw + 4, 10, { 0, 0, 0, 180 });
        DrawRectangle(bx, byb, (int)(bw * std::max(0.0f, b->hp) / b->maxHp), 6, b->bt > 0 ? Color{ 120, 240, 255, 255 } : Color{ 190, 70, 80, 255 });
        if (b->hp < b->maxHp * 0.5f) DrawText("ENRAGED", bx + bw - MeasureText("ENRAGED", 10), byb + 8, 10, { 255, 120, 90, 255 });
    }

    // spell bar: keys 1-4
    const int SZ = 24, GAP = 4, bx0 = 8, by = 40;
    {   // weapons, right of the spells: sword (Flame Blade burns orange, +N forge rank) and bow (fire-arrow count, X toggles)
        const Color fc{ 255, 140, 50, 255 }, grey{ 200, 205, 215, 255 }, dim{ 90, 90, 100, 255 };
        int x = bx0 + NSPELL * (SZ + GAP) + 6;
        const float fx = (float)x, fy = (float)by, fl = 0.5f + 0.5f * std::sin((float)GetTime() * 14);
        DrawRectangle(x, by, SZ, SZ, { 10, 10, 16, 190 });
        {   // a proper little sword (pommel, grip, crossguard, blade); the Flame Blade burns with flickering tongues of fire
            auto Tri = [](Vector2 p, Vector2 q, Vector2 r, Color c) { DrawTriangle(p, q, r, c); DrawTriangle(p, r, q, c); };   // either winding
            const Vector2 d{ 0.7071f, -0.7071f }, n{ 0.7071f, 0.7071f };                       // along the blade, across it
            auto P = [&](float u, float v) { return Vector2{ fx + 5.5f + d.x * u + n.x * v, fy + 18.5f + d.y * u + n.y * v }; };
            const bool fl = pl.swordTier > 0;
            const Color steel = fl ? Color{ 255, 214, 170, 255 } : grey, hilt{ 150, 110, 70, 255 };
            if (fl) {                                                                    // fire behind the blade
                const float tm = (float)GetTime();
                for (int i = 0; i < 4; ++i) {
                    const Vector2 b0 = P(7.5f + i * 3.4f, 0);
                    const float h = 5.5f + 2.5f * std::sin(tm * (9 + 2 * i) + i * 1.7f), sway = 1.4f * std::sin(tm * 7 + i * 2.3f);
                    Tri({ b0.x - 3.2f, b0.y + 1 }, { b0.x + 3.2f, b0.y + 1 }, { b0.x + sway, b0.y - h }, { 255, 105, 25, 210 });
                    DrawCircleV({ b0.x, b0.y + 0.5f }, 3.2f, { 255, 105, 25, 210 });
                    Tri({ b0.x - 1.7f, b0.y + 1 }, { b0.x + 1.7f, b0.y + 1 }, { b0.x + sway * 0.6f, b0.y - h * 0.6f }, { 255, 220, 90, 235 });
                    DrawCircleV({ b0.x, b0.y + 0.5f }, 1.7f, { 255, 220, 90, 235 });
                }
            }
            Tri(P(4.5f, -1.1f), P(4.5f, 1.1f), P(17.5f, 1.0f), steel);                  // blade, tapering to the point
            Tri(P(4.5f, -1.1f), P(17.5f, 1.0f), P(17.5f, -1.0f), steel);
            Tri(P(17.5f, -1.0f), P(17.5f, 1.0f), P(20.0f, 0.0f), steel);
            DrawLineEx(P(3.8f, -3.6f), P(3.8f, 3.6f), 1.8f, fl ? Color{ 255, 190, 90, 255 } : Color{ 210, 180, 120, 255 });   // crossguard
            DrawLineEx(P(0.2f, 0), P(3.8f, 0), 1.8f, hilt);                              // grip
            DrawCircleV(P(-0.3f, 0), 1.4f, fl ? Color{ 255, 190, 90, 255 } : Color{ 210, 180, 120, 255 });   // pommel
        }
        DrawRectangleLines(x, by, SZ, SZ, pl.swordTier ? fc : dim);
        if (pl.weaponRank) DrawText(TextFormat("+%d", pl.weaponRank), x + 2, by + 1, 10, { 255, 220, 140, 255 });
        x += SZ + GAP;
        const bool on = pl.fireArrows > 0 && pl.fireOn;
        DrawRectangle(x, by, SZ, SZ, { 10, 10, 16, 190 });
        {   // bow with a nocked arrow; fire arrows: the arrowhead is ablaze
            auto Tri = [](Vector2 p, Vector2 q, Vector2 r, Color c) { DrawTriangle(p, q, r, c); DrawTriangle(p, r, q, c); };
            const float cx = x + SZ / 2.0f - 1, cy = by + SZ / 2.0f + 2, tm = (float)GetTime();
            const Color wood = on ? Color{ 225, 170, 110, 255 } : grey, shaft = on ? Color{ 235, 200, 150, 255 } : grey;
            DrawRing({ cx - 3, cy }, 7.0f, 8.4f, -75, 75, 14, wood);                    // bow limb
            DrawLineEx({ cx - 1.2f, cy - 7.6f }, { cx - 1.2f, cy + 7.6f }, 1, { 200, 200, 210, 255 });   // string
            DrawLineEx({ cx - 8, cy }, { cx + 6, cy }, 1.6f, shaft);                       // arrow shaft
            Tri({ cx - 8, cy }, { cx - 10.5f, cy - 2.2f }, { cx - 10.5f, cy + 2.2f }, shaft); // fletching
            const Color tip = on ? Color{ 255, 120, 40, 255 } : grey;
            Tri({ cx + 10, cy }, { cx + 5.5f, cy - 2.6f }, { cx + 5.5f, cy + 2.6f }, tip);   // arrowhead
            if (on) for (int i = 0; i < 3; ++i) {                                         // flames rising off the burning head
                const float bx = cx + 4.5f + i * 2.6f, h = (i == 1 ? 10.0f : 7.5f) + 2.5f * std::sin(tm * (10 + 3 * i) + i * 2.1f), sw = 1.8f * std::sin(tm * 8 + i * 1.9f);
                Tri({ bx - 3.0f, cy + 1 }, { bx + 3.0f, cy + 1 }, { bx + sw, cy - h }, { 255, 95, 20, 225 });
                DrawCircleV({ bx, cy }, 2.9f, { 255, 95, 20, 225 });
                Tri({ bx - 1.6f, cy + 1 }, { bx + 1.6f, cy + 1 }, { bx + sw * 0.6f, cy - h * 0.62f }, { 255, 225, 100, 245 });
                DrawCircleV({ bx, cy }, 1.5f, { 255, 225, 100, 245 });
            }
        }
        DrawRectangleLines(x, by, SZ, SZ, on ? fc : dim);
        if (pl.fireArrowCap > 0) {                                                       // arrow count: black on an orange tag, over the icon
            const char* n = TextFormat("%d", pl.fireArrows);
            const int nw = MeasureText(n, 10);
            const Color tag = on ? fc : Color{ 150, 150, 160, 255 };
            DrawRectangle(x + SZ - nw - 4, by - 1, nw + 5, 10, tag);
            DrawText(n, x + SZ - nw - 2, by - 1, 10, BLACK);
            { std::string kn = KName(ctl::A_FIRE); if (kn.size() > 3) kn = kn.substr(0, 3); DrawText(kn.c_str(), x + 2, by + 1, 10, WHITE); }
        }
        if (pl.emberShards > 0 && pl.weaponRank < 3) DrawText(TextFormat("shards %d/3", pl.emberShards), x - SZ - GAP, by + SZ + 2, 10, { 255, 190, 110, 255 });
    }
    for (int slotK = 0; slotK < NSPELL; ++slotK) {
        const int i = pl.slot[slotK];
        const SpellDef& d = SPELLS[i];
        int x = bx0 + slotK * (SZ + GAP), cx = x + SZ / 2, cy = by + SZ / 2;
        bool known = pl.spellRank[i] > 0, ready = known && pl.spellCd[i] <= 0 && pl.mana >= ManaCost(i);
        DrawRectangle(x, by, SZ, SZ, { 10, 10, 16, 190 });
        Color c = known ? d.col : Color{ 80, 80, 90, 255 };
        if (known && !ready) c = { (unsigned char)(c.r / 2), (unsigned char)(c.g / 2), (unsigned char)(c.b / 2), 255 };
        DrawSpellIcon(i, (float)cx, (float)cy, c, known);
        if (known && pl.spellCd[i] > 0) {
            float k = pl.spellCd[i] / d.cooldown;
            DrawRectangle(x, by + (int)(SZ * (1 - k)), SZ, (int)(SZ * k) + 1, { 0, 0, 0, 140 });
        }
        if (!known) DrawText("?", cx - 3, cy - 5, 10, { 150, 150, 160, 255 });
        DrawRectangleLines(x, by, SZ, SZ, ready ? d.col : Color{ 90, 90, 100, 255 });
        { std::string kn = KName(ctl::A_SPELL1 + slotK); if (kn.size() > 3) kn = kn.substr(0, 3); DrawText(kn.c_str(), x + 2, by + 1, 10, WHITE); }   // the bound key

        if (known) {
            for (int k = 0; k < pl.spellRank[i]; ++k) DrawRectangle(x + 3 + k * 4, by + SZ - 4, 3, 2, d.col);
            DrawText(TextFormat("%d", (int)ManaCost(i)), x + SZ - MeasureText(TextFormat("%d", (int)ManaCost(i)), 10) - 2, by + 1, 10, { 140, 180, 255, 255 });
        }
    }
    if (msgT > 0) {
        // place the notice where it hides the least: score the top / middle / bottom bands against the hero and enemies
        // (flying ones weigh more: the hawk fight happens up high), keep the current band unless another is clearly better
        const int fs = lvl.throneTerrace ? 10 : 16, w = MeasureText(msg.c_str(), fs);
        const float k = 1.33f;                                   // world px -> HUD px at the gameplay plane (camera fov / distance)
        auto ToHud = [&](float wx, float wy) { return Vector2{ VW / 2.0f + (wx - cam.x) * k, VH / 2.0f + (wy - cam.y + 29) * k }; };
        auto Cost = [&](float y) {
            Rectangle band = { VW / 2.0f - w / 2.0f - 30, y - 18, (float)w + 60, 58 };
            auto Hit = [&](const Box& b, float wgt) {
                Vector2 a = ToHud(b.x, b.y), c = ToHud(b.x + b.w, b.y + b.h);
                Rectangle r = { a.x - 10, a.y - 10, c.x - a.x + 20, c.y - a.y + 20 };
                if (!CheckCollisionRecs(band, r)) return 0.0f;
                Rectangle o = GetCollisionRec(band, r);
                return o.width * o.height * wgt;
            };
            float cst = Hit(pl.box, 3.0f);
            for (const auto& e : enemies) if (e.alive) cst += Hit(e.box, e.flying ? 4.0f : 1.5f);
            if (banner > 0 && y < 120) cst += 1e6f;                // the depth title owns the top while it shows
            return cst;
        };
        const float bands[3] = { 86.0f, 132.0f, (float)VH - 66 };
        if (lvl.throneTerrace) { msgY=76; msgTargetY=76; }
        else if (heavyNotice) {
            msgY = 68.0f;  // just below the quick slots
            msgTargetY = -1;
        } else {
            int cur = 1; float best = 1e30f, curCost = 0;
            for (int i = 0; i < 3; ++i) { float c = Cost(bands[i]); if (std::fabs(bands[i] - msgTargetY) < 1) curCost = c; if (c < best) { best = c; cur = i; } }
            if (msgTargetY < 0 || best < curCost * 0.6f - 50) msgTargetY = bands[cur];
            msgY += (msgTargetY - msgY) * std::min(1.0f, GetFrameTime() * 10);
        }
        const float fade = std::min(1.0f, msgT);
        Color c = msgCol; c.a = (unsigned char)(255 * fade);
        DrawRectangle(VW / 2 - w / 2 - 8, (int)msgY - 3, w + 16, fs + 7, { 0, 0, 0, (unsigned char)(110 * fade) });
        DrawText(msg.c_str(), VW / 2 - w / 2, (int)msgY, fs, c);
    } else msgTargetY = -1;
    if (NearCampfire() || NearRemains()) {                       // campfire / remains prompt
        const char* t = TextFormat("[%s]  %s", KName(ctl::A_INTERACT).c_str(), NearRemains() ? "Search the remains" : "Rest & save");
        float a = 0.75f + 0.25f * std::sin(time * 4);
        DrawText(t, VW / 2 - MeasureText(t, 10) / 2, VH - 34, 10, { 255, 210, 140, (unsigned char)(255 * a) });
    }

    const char* right = TextFormat("Depth %d   Threat %.1f   Kills %d", depth, threat, kills);
    DrawRectangle(VW - MeasureText(right, 10) - 14, 6, MeasureText(right, 10) + 10, 15, { 0, 0, 0, 120 });
    DrawText(right, VW - MeasureText(right, 10) - 8, 9, 10, WHITE);
    const char* fps = TextFormat("%d FPS", GetFPS());                          // small debug counter
    DrawText(fps, VW - MeasureText(fps, 10) - 8, 24, 10, { 160, 255, 160, 170 });

    int need = rpg::XpToNext(pl.level);
    DrawRectangle(0, VH - 5, VW, 5, { 0, 0, 0, 170 });
    DrawRectangle(0, VH - 4, (int)(VW * (float)pl.xp / need), 3, { 170, 110, 255, 255 });
    DrawText(TextFormat("XP %d / %d", pl.xp, need), 8, VH - 16, 10, { 210, 190, 255, 255 });

    if (pl.attrPoints > 0 && std::fmod(time, 1.0f) < 0.7f) {
        const char* t = TextFormat("+%d attribute points  [%s]", pl.attrPoints, KName(ctl::A_CHAR).c_str());
        DrawText(t, VW - MeasureText(t, 10) - 8, VH - 16, 10, { 255, 220, 80, 255 });
    }
    {                                                            // second line: new gear in the bag, unspent skill points
        int y = VH - 28;
        if (newGearT > 0 && std::fmod(time, 1.0f) < 0.7f) { const char* t = TextFormat("new gear in the bag  [%s]", KName(ctl::A_GEAR).c_str()); DrawText(t, VW - MeasureText(t, 10) - 8, y, 10, { 255, 214, 80, 255 }); y -= 12; }
        if (pl.skillPoints > 0 && std::fmod(time + 0.5f, 1.0f) < 0.7f) { const char* t = TextFormat("+%d skill point%s  [%s]", pl.skillPoints, pl.skillPoints > 1 ? "s" : "", KName(ctl::A_SKILLS).c_str()); DrawText(t, VW - MeasureText(t, 10) - 8, y, 10, { 140, 200, 255, 255 }); }
    }
    if (pl.shield > 0) DrawRectangle(10, 6, (int)(120 * std::min(1.0f, pl.shield / (pl.st.MaxHp() * 0.12f))), 2, { 150, 200, 255, 255 });   // Arcane Ward
    if (banner > 0) {
        unsigned char a = (unsigned char)(255 * std::min(1.0f, banner));
        const char* t1 = TextFormat("DEPTH %d", depth);
        DrawText(t1, VW / 2 - MeasureText(t1, 30) / 2, 70, 30, { 255, 240, 210, a });
        DrawText(BiomeName(depth), VW / 2 - MeasureText(BiomeName(depth), 10) / 2, 104, 10, { 230, 220, 200, a });
    }
}

void Game::DrawCharPanel() {
    const Color gold = { 214, 176, 104, 255 }, goldDim = { 120, 96, 60, 255 }, ink = { 18, 16, 24, 246 }, text = { 226, 222, 210, 255 }, mute = { 150, 146, 150, 255 };
    const float pulse = 0.5f + 0.5f * std::sin(time * 5);
    DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 150 });
    // ---- ornate frame
    Rectangle P = { (float)CP_X, (float)CP_Y, (float)CP_W, (float)CP_H };
    DrawRectangleRec(P, ink);
    DrawRectangleGradientV(CP_X, CP_Y, CP_W, 44, { 70, 52, 30, 110 }, { 0, 0, 0, 0 });
    DrawRectangleLinesEx(P, 1.5f, gold);
    DrawRectangleLinesEx({ P.x + 4, P.y + 4, P.width - 8, P.height - 8 }, 1, goldDim);
    for (int k = 0; k < 4; ++k) {                                 // corner gems
        Vector2 c = { P.x + (k % 2 ? P.width : 0), P.y + (k / 2 ? P.height : 0) };
        DrawPoly(c, 4, 6, 0, gold); DrawPoly(c, 4, 3, 0, { 170, 40, 40, 255 });
    }
    auto Section = [&](const char* t, float x, float y, float w) {
        DrawText(t, (int)x, (int)y, 10, gold);
        float tx = x + MeasureText(t, 10) + 6;
        DrawLineEx({ tx, y + 5 }, { x + w, y + 5 }, 1, goldDim);
    };
    // ---- header
    {                                                             // tabs: CHARACTER [C]  GEAR [I]  SKILLS [K]
        const char* tn[3] = { "CHARACTER", "GEAR", "SKILLS" };
        std::string tk[3]; for (int i = 0; i < 3; ++i) { tk[i] = KName(ctl::A_CHAR + i); if (tk[i].size() > 1) tk[i] = tk[i].substr(0, 1); }
        const Vector2 mm = VMouse();
        for (int i = 0; i < 3; ++i) {
            const Rectangle r = TabRect(i);
            const bool on = panelTab == i, hv = CheckCollisionPointRec(mm, r);
            DrawRectangleRounded(r, 0.3f, 6, on ? Color{ 92, 70, 36, 255 } : hv ? Color{ 50, 46, 52, 255 } : Color{ 34, 32, 40, 255 });
            DrawRectangleRoundedLinesEx(r, 0.3f, 6, 1, on ? gold : goldDim);
            KeyCap(r.x + 3, r.y + 2.5f, tk[i].c_str(), on);
            DrawText(tn[i], (int)r.x + 20, (int)r.y + 5, 10, on ? Color{ 255, 228, 160, 255 } : mute);
            const bool dot = (i == 1 && newGearT > 0) || (i == 2 && pl.skillPoints > 0 && !on);
            if (dot && !on) DrawCircleV({ r.x + r.width - 4, r.y + 3 }, 2.5f + pulse, { 255, 210, 90, 255 });
        }
    }
    DrawLineEx({ (float)CP_X + 10, (float)CP_Y + 34 }, { (float)CP_X + CP_W - 10, (float)CP_Y + 34 }, 1, goldDim);
    DrawPoly({ CP_X + CP_W / 2.0f, (float)CP_Y + 34 }, 4, 3.5f, 0, gold);
    {
        float x = (float)CP_X + CP_W - 14;
        auto Badge = [&](const char* t, int n, Color c, bool glow) {
            const char* s2 = TextFormat("%d %s", n, t);
            float w = (float)MeasureText(s2, 10) + 14;
            x -= w;
            Color bg = glow ? Color{ (unsigned char)(70 + 40 * pulse), (unsigned char)(54 + 30 * pulse), 20, 255 } : Color{ 36, 34, 42, 255 };
            DrawRectangleRounded({ x, (float)CP_Y + 10, w, 16 }, 0.5f, 6, bg);
            DrawRectangleRoundedLinesEx({ x, (float)CP_Y + 10, w, 16 }, 0.5f, 6, 1, glow ? c : Color{ 80, 78, 90, 255 });
            DrawText(s2, (int)x + 7, CP_Y + 13, 10, glow ? c : mute);
            x -= 6;
        };
        Badge(pl.skillPoints == 1 ? "SKILL POINT" : "SKILL POINTS", pl.skillPoints, { 140, 200, 255, 255 }, pl.skillPoints > 0);
        Badge(pl.attrPoints == 1 ? "ATTRIBUTE POINT" : "ATTRIBUTE POINTS", pl.attrPoints, { 255, 220, 110, 255 }, pl.attrPoints > 0);
    }
    if (panelTab != 0) {
        if (panelTab == 1) DrawGearTab(); else DrawSkillTab();
        float fx = CP_X + 14, fy = CP_Y + CP_H - 19;
        auto Hint = [&](const char* k, const char* t) {
            float w = (float)MeasureText(k, 10) + 8;
            DrawRectangleRounded({ fx, fy - 1, w, 12 }, 0.3f, 4, { 40, 38, 46, 255 });
            DrawText(k, (int)fx + 4, (int)fy, 10, { 230, 200, 130, 255 });
            fx += w + 4;
            DrawText(t, (int)fx, (int)fy, 10, mute);
            fx += MeasureText(t, 10) + 14;
        };
        if (panelTab == 1) { Hint("DOUBLE / RIGHT-CLICK", "equip / take off"); Hint("X", "salvage"); }
        else { Hint("CLICK / ENTER", "learn"); Hint("ARROWS", "select"); }
        Hint("TAB", "next tab"); Hint("ESC", "close");
        return;
    }
    const rpg::Stats& st = pl.st;
    // ---- hero card (left column)
    const float LX = CP_X + 12, LW = 168;
    {
        Vector2 b = { LX + 18, (float)CP_Y + 58 };                // level badge
        DrawCircleV(b, 17, gold); DrawCircleV(b, 15, { 40, 32, 24, 255 }); DrawCircleLinesV(b, 12.5f, goldDim);
        const char* lv = TextFormat("%d", pl.level);
        DrawText(lv, (int)(b.x - MeasureText(lv, 20) / 2.0f), (int)b.y - 9, 20, { 255, 230, 150, 255 });
        DrawText("LEVEL", (int)LX + 42, CP_Y + 44, 10, gold);
        int need = rpg::XpToNext(pl.level);
        DrawRectangle((int)LX + 42, CP_Y + 57, 120, 6, { 30, 26, 40, 255 });
        DrawRectangleGradientH((int)LX + 42, CP_Y + 57, (int)(120.0f * pl.xp / need), 6, { 120, 70, 220, 255 }, { 200, 150, 255, 255 });
        DrawRectangleLines((int)LX + 42, CP_Y + 57, 120, 6, { 80, 70, 110, 255 });
        DrawText(TextFormat("%d / %d XP", pl.xp, need), (int)LX + 42, CP_Y + 66, 10, mute);
    }
    auto Bar = [&](float y, const char* name, float v, float mx, Color c0, Color c1) {
        DrawText(name, (int)LX, (int)y, 10, text);
        const char* val = TextFormat("%d / %d", (int)std::ceil(std::max(0.0f, v)), (int)mx);
        DrawText(val, (int)(LX + LW - MeasureText(val, 10)), (int)y, 10, mute);
        DrawRectangle((int)LX, (int)y + 12, (int)LW, 5, { 30, 26, 36, 255 });
        DrawRectangleGradientH((int)LX, (int)y + 12, (int)(LW * std::clamp(v / mx, 0.0f, 1.0f)), 5, c0, c1);
    };
    Bar(CP_Y + 86.0f, "Health", pl.hp, st.MaxHp(), { 170, 30, 40, 255 }, { 240, 80, 80, 255 });
    Bar(CP_Y + 108.0f, "Mana", pl.mana, st.MaxMana(), { 40, 80, 200, 255 }, { 100, 170, 255, 255 });
    Bar(CP_Y + 130.0f, "Stamina", pl.stamina, st.MaxStamina(), { 40, 140, 70, 255 }, { 120, 220, 120, 255 });
    Section("COMBAT", LX, CP_Y + 156.0f, LW);
    struct Line { const char* k; std::string v; };
    const Line combat[6] = {
        { pl.swordTier ? "Golemheart Blade" : "Sword hit", TextFormat("%d  (3rd hit %d)%s", (int)std::lround(12 * st.MeleeMult() * WeaponMult() * (pl.swordTier ? 1.35f : 1.0f)), (int)std::lround(18 * st.MeleeMult() * WeaponMult() * (pl.swordTier ? 1.35f : 1.0f)), pl.swordTier ? " +burn" : "") },
        { pl.fireArrowCap ? "Fire arrow" : "Arrow", TextFormat("%d  (full draw %d)%s", (int)std::lround(9 * st.RangedMult() * WeaponMult() * (pl.fireArrowCap ? 1.15f : 1.0f)), (int)std::lround(22.5f * st.RangedMult() * WeaponMult() * (pl.fireArrowCap ? 1.15f : 1.0f)), pl.fireArrowCap ? TextFormat(" +burn  %d/%d", pl.fireArrows, pl.fireArrowCap) : "") },
        { "Spell power", TextFormat("x%.2f", st.SpellMult()) },
        { "Crit chance", TextFormat("%.1f%%  (x%.2f)", st.CritChance() * 100, st.CritMult()) },
        { "Run speed", TextFormat("%d", (int)st.MoveSpeed()) },
        { "Armor", TextFormat("%d  (-%d%% damage)", (int)std::lround(st.b.armor), (int)std::lround(100 * st.Reduction(depth))) },
    };
    for (int i = 0; i < 6; ++i) {
        float y = CP_Y + 170.0f + i * 13;
        DrawText(combat[i].k, (int)LX, (int)y, 10, mute);
        DrawText(combat[i].v.c_str(), (int)(LX + LW - MeasureText(combat[i].v.c_str(), 10)), (int)y, 10, text);
    }
    Section("JOURNEY", LX, CP_Y + 254.0f, LW);
    const char* jv[3] = { TextFormat("%d", depth), TextFormat("%d", kills), BiomeName(depth) };
    const char* jk[3] = { "Depth", "Kills", "Region" };
    for (int i = 0; i < 3; ++i) {
        std::string v = jv[i];
        DrawText(jk[i], (int)LX, CP_Y + 268 + i * 13, 10, mute);
        DrawText(v.c_str(), (int)(LX + LW - MeasureText(v.c_str(), 10)), CP_Y + 268 + i * 13, 10, text);
    }
    DrawLineEx({ LX + LW + 10, (float)CP_Y + 42 }, { LX + LW + 10, (float)CP_Y + CP_H - 26 }, 1, { 60, 52, 44, 255 });
    // ---- attribute cards
    struct Attr { const char* name; int val; std::string now, plus; Color col; };
    const Attr at[5] = {
        { "STRENGTH",  st.S(),  TextFormat("Sword damage x%.2f", st.MeleeMult()), "+2% sword damage", { 235, 110, 90, 255 } },
        { "DEXTERITY", st.D(),  TextFormat("Bow x%.2f   Crit %.1f%%", st.RangedMult(), st.CritChance() * 100), "+2% bow  +0.5% crit", { 120, 220, 120, 255 } },
        { "INTELLECT", st.I(), TextFormat("Mana %d  Regen %.2f/s  Spells x%.2f", (int)st.MaxMana(), st.ManaRegen(), st.SpellMult()), "+3 mana  +0.25/s  +3% spells", { 120, 170, 255, 255 } },
        { "VITALITY",  st.V(),  TextFormat("Max HP %d   Regen %.1f/s", (int)st.MaxHp(), st.HpRegen()), "+10 max HP  +0.2 HP/s", { 255, 140, 160, 255 } },
        { "AGILITY",   st.A(),  TextFormat("Speed %d   Stamina %d   Regen %.1f/s", (int)st.MoveSpeed(), (int)st.MaxStamina(), st.StaminaRegen()), "+1% speed  +2 stamina  +0.6/s", { 255, 205, 100, 255 } },
    };
    const bool canA = pl.attrPoints > 0;
    for (int i = 0; i < 5; ++i) {
        Rectangle r = AttrRect(i);
        bool hov = panelHover == i;
        Color c = at[i].col;
        DrawRectangleRec(r, { 30, 28, 38, 255 });
        DrawRectangleGradientH((int)r.x, (int)r.y, (int)(r.width * 0.6f), (int)r.height, { c.r, c.g, c.b, (unsigned char)(hov ? 46 : 26) }, { c.r, c.g, c.b, 0 });
        DrawRectangle((int)r.x, (int)r.y, 3, (int)r.height, c);
        if (hov || panelFlash[i] > 0) DrawRectangleLinesEx(r, 1, { c.r, c.g, c.b, (unsigned char)(hov ? 200 : 255) });
        if (panelFlash[i] > 0) DrawRectangleRec(r, { 255, 255, 255, (unsigned char)(160 * panelFlash[i] / 0.35f) });
        KeyCap(r.x + 8, r.y + 4, TextFormat("%d", i + 1), canA);
        DrawAttrIcon(i, r.x + 14, r.y + 26, c);
        DrawText(at[i].name, (int)r.x + 28, (int)r.y + 4, 10, c);
        DrawText(TextFormat("%d", at[i].val), (int)r.x + 28, (int)r.y + 16, 20, text);
        { const int gb[5] = { st.b.str, st.b.dex, st.b.intl, st.b.vit, st.b.agi };
          if (gb[i] > 0) DrawText(TextFormat("+%d", gb[i]), (int)r.x + 28 + MeasureText(TextFormat("%d", at[i].val), 20) + 3, (int)r.y + 17, 10, { 130, 235, 140, 255 }); }
        DrawRectangle((int)r.x + 52, (int)r.y + 29, 40, 3, { 20, 18, 26, 255 });
        DrawRectangle((int)r.x + 52, (int)r.y + 29, (int)(40 * std::min(1.0f, at[i].val / 30.0f)), 3, c);
        DrawText(at[i].now.c_str(), (int)r.x + 112, (int)r.y + 7, 10, text);
        DrawText(TextFormat("next:  %s", at[i].plus.c_str()), (int)r.x + 112, (int)r.y + 22, 10, canA ? Color{ 130, 235, 140, 255 } : Color{ 100, 130, 105, 255 });
        if (canA) {                                               // pulsing "+" to spend
            Vector2 pc = { r.x + r.width - 13, r.y + r.height / 2 };
            DrawCircleV(pc, 7 + (hov ? 1.5f : pulse), { 60, 150, 70, (unsigned char)(hov ? 255 : 200) });
            DrawRectangle((int)pc.x - 4, (int)pc.y - 1, 8, 2, WHITE); DrawRectangle((int)pc.x - 1, (int)pc.y - 4, 2, 8, WHITE);
        }
    }
    // ---- spell cards
    Section("SPELLS", (float)CP_AX, CP_Y + 250.0f, (float)CP_AW);
    const char* shortName[NSPELL] = { "Firebolt", "Frost Nova", "Lightning", "Root Snare" };
    const bool canS = pl.skillPoints > 0;
    for (int k = 0; k < NSPELL; ++k) {
        const int i = pl.slot[k];                                  // card k shows the spell on key k+1
        Rectangle r = SpellRect(k);
        if (panelDrag == k) { Vector2 mm = VMouse(); r.x += mm.x - panelDragFrom.x; r.y += mm.y - panelDragFrom.y; }   // dragged card follows the mouse
        const SpellDef& d = SPELLS[i];
        const int nextLv = pl.spellRank[i] < SPELL_MAX_RANK ? SpellRankLevel(pl.spellRank[i] + 1) : 0;
        bool known = pl.spellRank[i] > 0, hov = panelHover == 5 + k, capped = known && pl.spellRank[i] < SPELL_MAX_RANK && pl.level < nextLv;
        bool up = known && canS && pl.spellRank[i] < SPELL_MAX_RANK && !capped;
        if (panelDrag >= 0 && panelDrag != k && hov) DrawRectangleLinesEx({ r.x - 3, r.y - 3, r.width + 6, r.height + 6 }, 2, { 255, 220, 120, 255 });   // drop target
        DrawRectangleRec(r, known ? Color{ 32, 30, 40, 255 } : Color{ 24, 22, 28, 255 });
        if (known) DrawRectangleGradientV((int)r.x, (int)r.y, (int)r.width, (int)r.height, { d.col.r, d.col.g, d.col.b, (unsigned char)(hov ? 50 : 28) }, { 0, 0, 0, 0 });
        DrawRectangleLinesEx(r, 1, known ? (hov ? d.col : Color{ (unsigned char)(d.col.r / 2), (unsigned char)(d.col.g / 2), (unsigned char)(d.col.b / 2), 255 }) : Color{ 60, 58, 66, 255 });
        if (panelFlash[5 + k] > 0) DrawRectangleRec(r, { 255, 255, 255, (unsigned char)(160 * panelFlash[5 + k] / 0.35f) });
        { std::string kn = KName(ctl::A_SPELL1 + k); KeyCap(r.x + 3, r.y + 3, kn.size() == 1 ? kn.c_str() : TextFormat("%d", k + 1), true); }   // the key that casts it
        if (known) {
            DrawSpellIcon(i, r.x + 12, r.y + 26, d.col, true);
            DrawText(shortName[i], (int)r.x + 25, (int)r.y + 4, 10, d.col);
            for (int k = 0; k < SPELL_MAX_RANK; ++k)
                DrawRectangle((int)r.x + 25 + k * 7, (int)r.y + 17, 5, 4, k < pl.spellRank[i] ? d.col : Color{ 60, 58, 66, 255 });
            if (capped && canS) DrawText(TextFormat("next: Lv %d", nextLv), (int)r.x + 25, (int)r.y + 25, 10, { 200, 140, 120, 255 });
            else DrawText(TextFormat("%d mana", (int)ManaCost(i)), (int)r.x + 25, (int)r.y + 25, 10, { 140, 180, 255, 255 });
            if (up) { Vector2 pc = { r.x + r.width - 8, r.y + 8 }; DrawCircleV(pc, 5 + pulse, { 60, 110, 170, 230 }); DrawRectangle((int)pc.x - 3, (int)pc.y - 1, 6, 2, WHITE); DrawRectangle((int)pc.x - 1, (int)pc.y - 3, 2, 6, WHITE); }
        } else {                                                  // locked: padlock + hint
            float lx = r.x + 12, ly = r.y + 26;
            DrawRing({ lx, ly - 3 }, 3, 4.5f, 180, 360, 8, { 110, 108, 118, 255 });
            DrawRectangle((int)lx - 5, (int)ly - 2, 10, 8, { 110, 108, 118, 255 });
            DrawText("???", (int)r.x + 25, (int)r.y + 6, 10, mute);
            DrawText("find scroll", (int)r.x + 25, (int)r.y + 21, 10, { 110, 108, 118, 255 });
        }
    }
    // ---- footer hints
    float fx = CP_X + 14, fy = CP_Y + CP_H - 19;
    auto Hint = [&](const char* k, const char* t) {
        float w = (float)MeasureText(k, 10) + 8;
        DrawRectangleRounded({ fx, fy - 1, w, 12 }, 0.3f, 4, { 40, 38, 46, 255 });
        DrawText(k, (int)fx + 4, (int)fy, 10, { 230, 200, 130, 255 });
        fx += w + 4;
        DrawText(t, (int)fx, (int)fy, 10, mute);
        fx += MeasureText(t, 10) + 14;
    };
    Hint("1-5", "spend attribute");
    Hint("6-9 / CLICK", "rank up spell");
    Hint("DRAG", "swap spell keys");
    Hint("TAB", "gear / skills");
}

void Game::DrawQuitAsk() {                                       // title screen ESC: confirm before closing the game
    const Color gold = { 214, 176, 104, 255 };
    DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 140 });
    const Rectangle P = { VW / 2.0f - 120, 140, 240, 100 };
    DrawRectangleRec(P, { 18, 16, 24, 246 });
    DrawRectangleLinesEx(P, 1.5f, gold);
    const char* t = "Quit Hollowroot?";
    DrawText(t, VW / 2 - MeasureText(t, 20) / 2, 156, 20, { 255, 228, 160, 255 });
    const Vector2 m = VMouse();
    const char* lab[2] = { "QUIT", "STAY" }, *key[2] = { "Y", "N" };
    for (int i = 0; i < 2; ++i) {
        const Rectangle r = QuitBtn(i);
        const bool sel = quitSel == i || CheckCollisionPointRec(m, r);
        DrawRectangleRounded(r, 0.3f, 6, sel ? Color{ 92, 70, 36, 255 } : Color{ 36, 34, 42, 255 });
        DrawRectangleRoundedLinesEx(r, 0.3f, 6, sel ? 2 : 1, i == 0 ? Color{ 235, 130, 110, 255 } : gold);
        KeyCap(r.x + 4, r.y + 3.5f, key[i], true);
        DrawText(lab[i], (int)(r.x + 24), (int)r.y + 6, 10, WHITE);
    }
    const char* h = "ARROWS choose   ENTER confirm";
    DrawText(h, VW / 2 - MeasureText(h, 10) / 2, 220, 10, { 150, 146, 150, 255 });
}

void Game::DrawCredits() {                                      // title screen: K shows the full credits (mirrors CREDITS.md)
    DrawRectangle(VW / 2 - 290, 132, 580, VH - 138, { 0, 0, 0, 150 });
    const char* t[] = {
        "CREDITS",
        "3D models",
        "Hero, goblins, lizard men: Quaternius base characters, outfits, animations (CC0)",
        "Wolf: Quaternius, Ultimate Animated Animal Pack (CC0)",
        "Hawk: \"Hawk Lp Rigged\" by Sherkiz, via Poly Pizza (CC BY 4.0)",
        "creativecommons.org/licenses/by/4.0  -  animations re-baked, extra poses added in code",
        "All other models, terrain and textures are generated in code.",
        "Sound effects (CC0)",
        "Kenney (kenney.nl): RPG Audio, Impact Sounds, Interface Sounds",
        "OpenGameArt.org CC0 packs (rubberduck, StarNinjas and others, see CREDITS.md)",
        "Music (CC0, OpenGameArt.org)",
        "RandomMind: The Bard's Tale, Rising Moon     HaelDB: Lost in the Meadows",
        "cynicmusic: Another August, Dark Forest Theme, Battle Theme A",
        "ESC / ENTER  back" };
    const int n = (int)(sizeof(t) / sizeof(t[0]));
    int y = 138;
    for (int i = 0; i < n; ++i) {
        const bool head = i == 0 || i == 1 || i == 7 || i == 10, last = i == n - 1;
        if ((head && i > 0) || last) y += 6;                       // gap before each section
        DrawText(t[i], VW / 2 - MeasureText(t[i], 10) / 2, y, 10, head ? Color{ 255, 220, 140, 255 } : last ? Color{ 255, 220, 80, 255 } : Color{ 225, 225, 225, 255 });
        y += 13;
    }
}

void Game::DrawOverlay() {
    if (state != State::Title) {                                   // Ruins Deep: the daylight fades behind you in the temple passage;
        float dark = 0; Color tint = BLACK;                         // arriving below, eyes adjust to the dark; arriving above, to the light
        if (lvl.exitKind == 1) {
            const float px = Center(pl.box).x / TILE, span = std::max(1.0f, lvl.exit.x / TILE - lvl.featX - 1.0f);
            dark = std::clamp((px - lvl.featX - 1.0f) / span, 0.0f, 1.0f) * 0.94f;
        }
        if (lvl.entryKind && banner > 1.8f) {
            const float k = std::clamp((banner - 1.8f) / 1.2f, 0.0f, 1.0f);
            if (k > dark) { dark = k; tint = lvl.entryKind == 2 ? Color{ 255, 248, 232, 255 } : BLACK; }
        }
        if (dark > 0.01f) DrawRectangle(0, 0, VW, VH, { tint.r, tint.g, tint.b, (unsigned char)(255 * dark) });
    }

    switch (state) {
    case State::Title: {
        DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 110 });
        DrawText("HOLLOWROOT", VW / 2 - MeasureText("HOLLOWROOT", 40) / 2, 70, 40, { 255, 230, 160, 255 });
        DrawText("prototype M0", VW / 2 - MeasureText("prototype M0", 10) / 2, 116, 10, LIGHTGRAY);
        using namespace ctl;
        auto Two = [](int a) { std::string s = CodeName(bind[a][0]); if (bind[a][1]) s += " / " + CodeName(bind[a][1]); return s; };
        const std::string l0 = KName(A_LEFT) + " / " + KName(A_RIGHT) + "  move     " + Two(A_JUMP) + "  jump (grab ledges while falling, jump again to pull up)";
        const std::string l1 = Two(A_ATTACK) + "  sword combo     " + Two(A_BOW) + "  bow (hold to charge)";
        const std::string l2 = KName(A_SPELL1) + "-" + KName(A_SPELL4) + " spells    " + Two(A_ROLL) + "  roll    hold " + KName(A_SPRINT) + "  sprint    " + KName(A_TARGET) + "  target    " + KName(A_CHAR) + "  character";
        const std::string lines[6] = { l0, l1, l2, "", "Press ENTER to descend      L  load game      O  settings      C  controls      K  credits", "" };
        if (ctlOpen) DrawControls();
        else if (titleOpts) DrawVolumeMenu(170);
        else if (titleCredits) DrawCredits();
        else if (quitAsk) DrawQuitAsk();
        else {
            for (int i = 0; i < 5; ++i)
                DrawText(lines[i].c_str(), VW / 2 - MeasureText(lines[i].c_str(), 10) / 2, 170 + i * 18, 10, i == 4 ? Color{ 255, 220, 80, 255 } : WHITE);
            // third-party models still in the game (CC BY requires attribution; CC0 credited as thanks). Full list: K / CREDITS.md
            const char* c1 = "Hero & wolf models: Quaternius (CC0)";
            const char* c2 = "Hawk model: \"Hawk Lp Rigged\" by Sherkiz, via Poly Pizza (CC BY 4.0)";
            DrawText(c1, VW / 2 - MeasureText(c1, 10) / 2, VH - 30, 10, { 200, 200, 200, 200 });
            DrawText(c2, VW / 2 - MeasureText(c2, 10) / 2, VH - 17, 10, { 200, 200, 200, 200 });
        }
        break;
    }
    case State::Playing:   DrawHud(); break;
    case State::CharPanel: DrawHud(); DrawCharPanel(); break;
    case State::Slots:
        if (slotReturn == State::Playing) DrawHud();
        DrawSlots();
        break;
    case State::Paused:
        DrawHud();
        DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 140 });
        DrawText("PAUSED", VW / 2 - MeasureText("PAUSED", 30) / 2, 140, 30, WHITE);
        DrawText("ESC resume    C controls    Q quit to title", VW / 2 - MeasureText("ESC resume    C controls    Q quit to title", 10) / 2, 180, 10, LIGHTGRAY);
        DrawVolumeMenu(204);
        if (ctlOpen) DrawControls();
        break;
    case State::Victory:
        DrawRectangle(0,0,VW,VH,{8,13,23,205});
        DrawText("THE HOLLOW KING HAS FALLEN",VW/2-MeasureText("THE HOLLOW KING HAS FALLEN",22)/2,120,22,{233,211,168,255});
        DrawText("The storm breaks. The roots can breathe again.",VW/2-MeasureText("The storm breaks. The roots can breathe again.",10)/2,164,10,{193,208,224,255});
        DrawText("VICTORY",VW/2-MeasureText("VICTORY",30)/2,196,30,{255,166,77,255});
        DrawText("Enter / Interact - return to title",VW/2-MeasureText("Enter / Interact - return to title",10)/2,257,10,{193,208,224,255});
        break;
    case State::Dead:
        DrawRectangle(0, 0, VW, VH, { 40, 0, 0, 170 });
        DrawText("YOU DIED", VW / 2 - MeasureText("YOU DIED", 40) / 2, 110, 40, { 230, 60, 60, 255 });
    {
        const char* l1 = restDepth > 0 ? TextFormat("Fell at depth %d with %d kills.  You rested at a campfire: no XP lost.", depth, kills)
                                       : TextFormat("Fell at depth %d with %d kills.  Lost %d XP (level kept).", depth, kills, lostXp);
        DrawText(l1, VW / 2 - MeasureText(l1, 10) / 2, 160, 10, WHITE);
        if (restDepth > 1) {                                       // where to wake: the campfire, or easier ground to level up
            const int w = std::max(1, wakeDepth);
            const char* l2 = TextFormat("<   Wake at depth %d %s   >", w, w == restDepth ? "(campfire)" : "(easier ground)");
            DrawText(l2, VW / 2 - MeasureText(l2, 10) / 2, 180, 10, { 255, 200, 120, 255 });
        }
        const char* l3 = restDepth > 1 ? "LEFT / RIGHT choose      ENTER wake      L  load game" : "Press ENTER to try again      L  load game";
        DrawText(l3, VW / 2 - MeasureText(l3, 10) / 2, 200, 10, { 255, 220, 80, 255 });
    }
        break;
    }
}
