// Hollowroot - the released soul: when the hero searches a fallen adventurer (Game::SearchRemains) the bones glow, a
// whisper reads "Thank you... for releasing me.", the skeleton crumbles piece by piece into glowing dust, and a ghostly
// soul rises in an S-curve, nods to the hero and fades into a beam of light from above. Everything is a function of
// g.releaseT (stateless, ~8 s) and runs alongside play - nothing here pauses or blocks the game.
#include "R3DInternal.h"
#include <map>
#include <tuple>

// Split the remains mesh into small chunks of bone/cloth/iron (by position) so each can fall on its own.
void Renderer::BuildRemainsPieces(MB& src, Vector3 ground) {
    remGround = ground;
    remTopH = 0.01f;
    std::map<std::tuple<int, int, int>, MB> cells;
    const size_t nv = src.p.size() / 3;
    for (size_t v = 0; v + 2 < nv; v += 3) {                    // triangle soup: every 3 vertices are one triangle
        float cx = 0, cy = 0, cz = 0;
        for (int k = 0; k < 3; ++k) { cx += src.p[(v + k) * 3]; cy += src.p[(v + k) * 3 + 1]; cz += src.p[(v + k) * 3 + 2]; }
        cx /= 3; cy /= 3; cz /= 3;
        auto key = std::make_tuple((int)std::floor((cx - ground.x) / 0.22f), (int)std::floor((cy - ground.y) / 0.2f), (int)std::floor((cz - ground.z) / 0.4f));
        MB& m = cells[key];
        for (int k = 0; k < 3; ++k) {
            const size_t i = v + k;
            m.p.insert(m.p.end(), { src.p[i * 3], src.p[i * 3 + 1], src.p[i * 3 + 2] });
            m.n.insert(m.n.end(), { src.n[i * 3], src.n[i * 3 + 1], src.n[i * 3 + 2] });
            m.c.insert(m.c.end(), { src.c[i * 4], src.c[i * 4 + 1], src.c[i * 4 + 2], src.c[i * 4 + 3] });
        }
    }
    for (auto& [key, m] : cells) {
        Vector3 c{};
        const size_t n = m.p.size() / 3;
        for (size_t i = 0; i < n; ++i) { c.x += m.p[i * 3]; c.y += m.p[i * 3 + 1]; c.z += m.p[i * 3 + 2]; }
        c = Vector3Scale(c, 1.0f / (float)n);
        for (size_t i = 0; i < n; ++i) { m.p[i * 3] -= c.x; m.p[i * 3 + 1] -= c.y; m.p[i * 3 + 2] -= c.z; }   // local to the piece
        RemPiece rp;
        rp.m = LoadModelFromMesh(m.Build());
        rp.m.materials[0].shader = lit;
        rp.c = c;
        rp.h = c.y - ground.y;
        remTopH = std::max(remTopH, rp.h);
        remPieces.push_back(rp);
    }
}

// The soul's position t seconds into the release (it appears at 2.2 s).
static Vector3 SoulPos(Vector3 ground, float t, float toHero) {
    const float u = std::max(0.0f, t - 2.2f);
    Vector3 p = { ground.x + 0.1f * toHero, ground.y + 0.45f + 0.28f * std::min(u, 1.6f), ground.z + 0.3f };
    p.y += 1.3f * std::pow(std::max(0.0f, u - 1.6f), 1.55f);             // then it rises, faster and faster
    p.x += 0.35f * std::sin(u * 1.9f) * std::min(1.0f, u / 1.2f);      // in a gentle S-curve
    return p;
}

void Renderer::DrawRemains(const Game& g) {
    if (remPieces.empty() || !g.remainsOk) return;
    const float t = g.releaseT;
    if (g.remainsFound && t < 0) return;                           // released earlier: nothing left but the satchel
    for (size_t i = 0; i < remPieces.size(); ++i) {
        RemPiece& rp = remPieces[i];
        if (t < 0) { Part(rp.m, MatrixTranslate(rp.c.x, rp.c.y, rp.c.z), WHITE); continue; }
        const float hn = rp.h / remTopH;                           // top first: the skull, then arms and ribs, the spine folds last
        const float delay = 1.25f + (1.0f - hn) * 0.9f + 0.18f * H((int)i, 91);
        const float ft = t - delay;
        Vector3 c = rp.c;
        Matrix rot = MatrixIdentity();
        float k = 1;
        if (ft <= 0) {                                             // the bones tremble before they give way
            if (t > 0.85f) c.x += 0.012f * std::sin(t * 55 + (float)i) * std::min(1.0f, (t - 0.85f) * 3);
        } else {
            const float G = 11.0f, h0 = std::max(0.02f, rp.h - 0.04f), tHit = std::sqrt(2 * h0 / G);
            if (ft < tHit) c.y -= 0.5f * G * ft * ft;
            else {                                                 // one small bounce, then rest
                const float u = ft - tHit, vb = 0.28f * G * tHit;
                c.y -= h0;
                c.y += std::max(0.0f, vb * u - 0.5f * G * u * u);
            }
            const float drift = std::min(ft, tHit + 0.45f);
            c.x += (H((int)i, 92) - 0.5f) * 0.9f * drift;
            c.z += (H((int)i, 93) - 0.5f) * 0.4f * drift;
            const Vector3 axis = Vector3Normalize({ H((int)i, 94) - 0.5f, H((int)i, 95) - 0.5f, H((int)i, 96) - 0.5f + 0.01f });
            rot = MatrixRotate(axis, (2.0f + 6.0f * H((int)i, 97)) * drift);
            if (ft > 1.25f) { k = 1.0f - (ft - 1.25f) / 0.9f; c.y -= (1 - k) * 0.12f; }   // the pile dissolves into dust
        }
        if (k <= 0.01f) continue;
        Part(rp.m, MatrixMultiply(MatrixMultiply(MatrixScale(k, k, k), rot), MatrixTranslate(c.x, c.y, c.z)), WHITE);
    }
}

// Additive pass: ribcage glow, bone dust, the soul with its trail of motes, and the beam of light.
void Renderer::DrawSoulFx(const Game& g) {
    const float t = g.releaseT;
    if (t < 0 || !g.remainsOk) return;
    const Vector3 gr = remPieces.empty() ? W(g.remains.x, g.remains.y, -1.15f) : remGround;
    const float toHero = g.pl.box.x + g.pl.box.w * 0.5f >= g.remains.x ? 1.0f : -1.0f;
    auto A = [](float a) { return (unsigned char)std::clamp(a, 0.0f, 255.0f); };
    auto Ramp = [](float x, float a, float b) { return std::clamp((x - a) / (b - a), 0.0f, 1.0f); };

    if (t < 2.6f) {                                                // 1. a pale-blue glow inside the ribcage
        const float k = Ramp(t, 0.0f, 0.5f) * (1 - Ramp(t, 2.0f, 2.6f)) * (0.8f + 0.2f * std::sin(t * 9));
        DrawBillboard(cam, glowTex, { gr.x, gr.y + 0.32f, gr.z + 0.2f }, 0.9f, { 120, 180, 255, A(150 * k) });
        DrawBillboard(cam, glowTex, { gr.x, gr.y + 0.32f, gr.z + 0.25f }, 0.35f, { 220, 240, 255, A(220 * k) });
    }
    for (int i = 0; i < 40; ++i) {                                 // 3. bone dust, faintly glowing
        const float a = t - (1.35f + 1.0f * H(i, 81));
        if (a < 0 || a > 1.5f) continue;
        const float f = a / 1.5f;
        const Vector3 p = { gr.x + (H(i, 82) - 0.5f) * (0.5f + 0.7f * f), gr.y + 0.08f + a * (0.25f + 0.5f * H(i, 83)), gr.z + (H(i, 84) - 0.5f) * 0.5f };
        DrawBillboard(cam, glowTex, p, 0.16f + 0.45f * f, { 225, 210, 180, A(70 * (1 - f)) });
        if (i % 3 == 0) DrawBillboard(cam, glowTex, { p.x, p.y + 0.1f, p.z + 0.05f }, 0.05f, { 200, 230, 255, A(230 * (1 - f)) });
    }
    if (t > 2.9f && t < 7.8f) {                                    // 5. a thin beam of light opens from above
        const float open = Ramp(t, 2.9f, 3.6f) * (1 - Ramp(t, 6.9f, 7.8f));
        const float bx = gr.x + 0.1f * toHero;
        for (float y = 0.6f; y < 22.0f; y += 0.22f) {
            const float fade = Ramp(y, 0.6f, 2.2f);
            DrawBillboard(cam, glowTex, { bx, gr.y + y, gr.z + 0.25f }, 1.3f * open, { 255, 210, 140, A(34 * open * fade) });
            DrawBillboard(cam, glowTex, { bx, gr.y + y, gr.z + 0.3f }, 0.4f * open, { 255, 240, 200, A(85 * open * fade) });
        }
        DrawBillboard(cam, glowTex, { bx, gr.y + 0.4f, gr.z + 0.3f }, 2.4f * open, { 255, 220, 160, A(40 * open) });   // light pooling on the ground
    }
    if (t > 2.2f && t < 7.4f) {                                    // 4. the soul
        const float alpha = Ramp(t, 2.2f, 2.9f) * (1 - Ramp(t, 6.3f, 7.3f));
        const Vector3 p = SoulPos(gr, t, toHero);
        const float u = t - 2.2f, nod = (u > 0.6f && u < 1.5f) ? std::sin(3.1416f * (u - 0.6f) / 0.9f) : 0.0f;
        const float S = 1.6f;                                      // figure scale (world units per "adventurer")
        const Vector3 head = { p.x + 0.07f * S * nod * toHero, p.y + 0.55f * S - 0.05f * S * nod, p.z };
        const Color body = { 160, 210, 255, A(185 * alpha) }, core = { 235, 248, 255, A(255 * alpha) };
        DrawBillboard(cam, glowTex, { p.x, p.y + 0.3f * S, p.z - 0.05f }, 2.2f * S, { 110, 160, 255, A(70 * alpha) });   // soft aura
        DrawBillboard(cam, glowTex, head, 0.46f * S, body);
        DrawBillboard(cam, glowTex, head, 0.22f * S, core);
        DrawBillboard(cam, glowTex, { head.x + 0.06f * S * toHero, head.y + 0.01f, head.z + 0.05f }, 0.08f * S, { 255, 255, 255, A(220 * alpha) });   // a glint where the eyes are
        for (int s = -1; s <= 1; s += 2) DrawBillboard(cam, glowTex, { p.x + 0.2f * S * s, p.y + 0.3f * S, p.z }, 0.42f * S, body);   // shoulders
        DrawBillboard(cam, glowTex, { p.x, p.y + 0.17f * S, p.z }, 0.52f * S, body);                                                 // chest
        DrawBillboard(cam, glowTex, { p.x, p.y + 0.22f * S, p.z + 0.03f }, 0.25f * S, core);
        for (int k = 1; k <= 14; ++k) {                            // the body trails off into a wisp
            const float f = k / 14.0f;
            const Vector3 q = { p.x + (std::sin(g.time * 3.0f + k * 0.55f) * 0.025f * k - 0.12f * f * std::cos(u * 1.9f)) * S,
                                p.y + (0.05f - k * 0.07f) * S, p.z };
            DrawBillboard(cam, glowTex, q, 0.44f * S * (1 - 0.8f * f), { 150, 205, 255, A(170 * alpha * (1 - f)) });
        }
        for (int i = 0; i < 30; ++i) {                             // shedding glowing motes as it goes
            const float ts = 2.5f + i * 0.16f, a = t - ts;
            if (a < 0 || a > 1.6f) continue;
            const Vector3 o = SoulPos(gr, ts, toHero);
            const Vector3 q = { o.x + (H(i, 71) - 0.5f) * 0.4f + 0.1f * std::sin(a * 4 + i), o.y + 0.1f - a * 0.25f + 0.35f * H(i, 72), o.z + (H(i, 73) - 0.5f) * 0.3f };
            DrawBillboard(cam, glowTex, q, 0.1f, { 210, 235, 255, A(255 * (1 - a / 1.6f) * Ramp(t, 2.2f, 2.9f)) });
        }
    }
}

// 2. the whisper above the skull, typed out letter by letter
void Renderer::DrawSoulText(const Game& g, float s, float offX, float offY) {
    const float t = g.releaseT;
    if (t < 0.35f || t > 4.6f || !g.remainsOk) return;
    static const char* line = "Thank you... for releasing me.";
    const int len = (int)std::strlen(line);
    float tt = t - 0.35f;
    int n = 0;                                                     // pace the ellipsis like the voice's pause
    for (float acc = 0; n < len; ++n) { acc += (n >= 9 && n <= 12) ? 0.16f : 0.055f; if (acc > tt) break; }
    const std::string shown(line, (size_t)n);
    const float alpha = std::min(1.0f, tt * 3) * (1 - std::clamp((t - 3.8f) / 0.8f, 0.0f, 1.0f));
    Vector2 v = GetWorldToScreenEx(W(g.remains.x, g.remains.y - 52, -0.9f), cam, curW, curH);
    v = { (v.x - offX) / s, (v.y - offY) / s - 4 * std::min(1.0f, tt) };
    const int full = ui::Measure(line, 11, ui::Whisper), x = (int)v.x - full / 2, y = (int)v.y;
    const unsigned char a = (unsigned char)(255 * alpha);
    for (int dx = -1; dx <= 1; ++dx) for (int dy = -1; dy <= 1; ++dy)
        if (dx || dy) ui::Text(shown.c_str(), x + dx, y + dy, 11, { 60, 110, 200, (unsigned char)(70 * alpha) }, ui::Whisper);   // ghostly glow
    ui::Text(shown.c_str(), x, y, 11, { 205, 230, 255, a }, ui::Whisper);
}
