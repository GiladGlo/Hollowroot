// Cave3D.inl - Crystal Caves dressing (region 1): rock ledges on stone pillars, stalactites and stalagmites, the cave
// ceiling and back wall, and glowing crystal clusters (drawn every frame with self-light, and lighting the scene).
// Included from Render3D.cpp (namespace-level helpers + Renderer members).

namespace {
const Color CAVE_ROCK = { 70, 74, 86, 255 }, CAVE_ROCK_DARK = { 42, 45, 56, 255 }, CAVE_MOSS = { 60, 104, 98, 255 };
const Color CRYSTAL_COLS[4] = { { 90, 210, 255, 255 }, { 170, 110, 255, 255 }, { 110, 255, 200, 255 }, { 255, 130, 210, 255 } };

// a tapering, slightly kinked rock spike from `base` along `dir` (stalactite: dir down; stalagmite: up)
void Spike(MB& mb, Vector3 base, Vector3 dir, float len, float r, Color c, int seed) {
    std::vector<Vector3> pts; std::vector<float> rad;
    const int n = 5;
    for (int i = 0; i <= n; ++i) {
        float u = (float)i / n;
        Vector3 q = Vector3Add(base, Vector3Scale(dir, len * u));
        q.x += (H(seed, i, 1) - 0.5f) * r * 0.5f * u; q.z += (H(seed, i, 2) - 0.5f) * r * 0.5f * u;
        pts.push_back(q); rad.push_back(r * (1.0f - 0.93f * std::pow(u, 0.8f)) + 0.005f);
    }
    Tube(mb, pts, rad, 7, c, 0.0f);
}

// rock ledge across tiles [xa, xb) with its walking surface at `top`: a rough slab with a crystal or two on it, drips of
// stalactites under it and a stone pillar down to the ground (so nothing floats)
void BuildCaveLedge(MB& mb, float xa, float xb, float top, int seed, const std::function<float(float, float)>& groundUnder,
                    std::vector<Renderer::CaveCrystal>& crystals) {
    const float len = xb - xa, z0 = -1.7f, z1 = 0.3f;
    const int nx = std::max(3, (int)(len * 3)), nz = 6;
    auto Edge = [&](float u) { return 0.08f * (H(seed, (int)(u * 40), 3) - 0.5f); };
    auto Pt = [&](int i, int j, bool under) {
        float u = (float)i / nx, v = (float)j / nz;
        float x = xa - 0.12f + (len + 0.24f) * u, z = z0 + (z1 - z0) * v;
        float round = std::sin(v * PI) * std::sin(u * PI);
        float y = under ? top - 0.18f - 0.32f * round - 0.12f * H(seed, i * 13 + j, 4) : top - 0.02f + 0.035f * (H(seed, i * 7 + j, 5) - 0.5f) * round;
        if (i == 0 || i == nx || j == 0 || j == nz) y = top - 0.12f + Edge(u + v);
        return Vector3{ x, y, z };
    };
    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < nx; ++i)
            for (int j = 0; j < nz; ++j) {
                Vector3 a = Pt(i, j, s), b = Pt(i + 1, j, s), c = Pt(i + 1, j + 1, s), d = Pt(i, j + 1, s);
                float m = H(seed, i * 31 + j, 6);
                Color col = s ? Shade(CAVE_ROCK_DARK, 0.8f + 0.3f * m) : Mix(Shade(CAVE_ROCK, 0.85f + 0.3f * m), CAVE_MOSS, m < 0.25f ? 0.6f : 0.0f);
                if (s == 0) mb.Quad(a, d, c, b, col); else mb.Quad(a, b, c, d, col);
            }
    for (int i = 0; i < nx; ++i) {                                   // front face (rough rim)
        Vector3 a = Pt(i, nz, false), b = Pt(i + 1, nz, false), c = Pt(i + 1, nz, true), d = Pt(i, nz, true);
        mb.Quad(d, c, b, a, Shade(CAVE_ROCK, 0.7f));
    }
    for (int k = 0; k < (int)(len * 2) + 1; ++k)                    // stalactites dripping from the underside
        if (H(seed, k, 7) < 0.7f) {
            float x = xa + len * H(seed, k, 8), z = z0 + 0.4f + (z1 - z0 - 0.6f) * H(seed, k, 9);
            Spike(mb, { x, top - 0.3f, z }, { 0, -1, 0 }, 0.25f + 0.55f * H(seed, k, 10), 0.08f + 0.05f * H(seed, k, 11), CAVE_ROCK_DARK, seed + k);
        }
    {                                                                // stone pillar to the ground
        float px = xa + len * (0.3f + 0.4f * H(seed, 12));
        float gy = groundUnder(px, 0.35f);
        if (gy < top - 0.6f) {
            std::vector<Vector3> pts; std::vector<float> rad;
            for (int i = 0; i <= 6; ++i) {
                float u = i / 6.0f;
                pts.push_back({ px + 0.1f * std::sin(u * 5 + seed), gy - 0.3f + (top - 0.25f - gy + 0.3f) * u, -0.9f + 0.08f * std::cos(u * 4 + seed) });
                rad.push_back(0.3f + 0.12f * std::fabs(std::sin(u * 3.14f * 2 + seed)) + (i == 0 || i == 6 ? 0.18f : 0.0f));
            }
            Tube(mb, pts, rad, 9, CAVE_ROCK, 0.0f);
        }
    }
    if (H(seed, 13) < 0.55f) {                                       // a crystal cluster at the back of the ledge
        Color c = CRYSTAL_COLS[(int)(H(seed, 14) * 4) % 4];
        float x = xa + len * (0.2f + 0.6f * H(seed, 15));
        for (int k = 0; k < 3 + (int)(H(seed, 16) * 3); ++k)
            crystals.push_back({ { x + (H(seed, k, 17) - 0.5f) * 0.5f, top - 0.05f, -1.35f + 0.3f * H(seed, k, 18) }, 0.25f + 0.35f * H(seed, k, 19), 0.06f + 0.04f * H(seed, k, 20),
                                 H(seed, k, 21) * 6.28f, (H(seed, k, 22) - 0.5f) * 0.7f, (H(seed, k, 23) - 0.5f) * 0.7f, c, k == 0 });
    }
}

void CrystalCluster(std::vector<Renderer::CaveCrystal>& out, Vector3 p, float s, int seed, bool light) {
    Color c = CRYSTAL_COLS[(int)(H(seed, 1) * 4) % 4];
    int n = 4 + (int)(H(seed, 2) * 5);
    for (int k = 0; k < n; ++k) {
        float big = k == 0 ? 1.0f : 0.45f + 0.5f * H(seed, k, 3);
        out.push_back({ { p.x + (H(seed, k, 4) - 0.5f) * 0.6f * s, p.y - 0.05f, p.z + (H(seed, k, 5) - 0.5f) * 0.45f * s }, (0.5f + 0.6f * big) * s, (0.09f + 0.06f * big) * s,
                        H(seed, k, 6) * 6.28f, (H(seed, k, 7) - 0.5f) * (k == 0 ? 0.2f : 0.9f), (H(seed, k, 8) - 0.5f) * (k == 0 ? 0.2f : 0.9f), c, light && k == 0 });
    }
}
// plank-and-rope bridge from xa to xb at walking height `top` (planks sag a hair; hand ropes sag more)
void Seg(MB& mb, Vector3 a, Vector3 b, float r, Color c, int sides = 5) {
    Vector3 d = Vector3Subtract(b, a);
    float len = Vector3Length(d);
    if (len < 1e-4f) return;
    Matrix m = MatrixMultiply(QuaternionToMatrix(QuaternionFromVector3ToVector3({ 0, 1, 0 }, Vector3Scale(d, 1.0f / len))), MatrixTranslate(a.x, a.y, a.z));
    PrismM(mb, m, r, r, len, sides, c);
}
void BuildBridge(MB& mb, float xa, float xb, float top, bool cave, int seed, std::vector<Vector3>& glowsOut) {
    const Color wood = cave ? Color{ 104, 84, 66, 255 } : Color{ 128, 98, 66, 255 }, rope = { 150, 128, 92, 255 }, post = { 92, 70, 52, 255 };
    const float x0 = xa - 0.45f, x1 = xb + 0.45f, L = x1 - x0, zr = 0.95f, zc = -0.15f;
    auto Sag = [&](float x, float amt) { float u = std::clamp((x - x0) / L, 0.0f, 1.0f); return amt * std::sin(u * PI); };
    for (float x = x0 + 0.15f; x < x1 - 0.1f; x += 0.3f) {                   // planks, slightly irregular, a few missing/broken
        int k = (int)((x - x0) * 10) + seed * 13;
        if (H(k, 1, 501) < 0.06f && x > xa + 0.5f && x < xb - 0.5f) continue;
        float w = 0.24f + 0.03f * H(k, 2, 502), len = 1.75f + 0.25f * H(k, 3, 503);
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(w, 0.07f, len), MatrixRotateY((H(k, 4, 504) - 0.5f) * 0.12f)),
                                  MatrixTranslate(x, top - 0.04f - Sag(x, 0.06f), zc + (H(k, 5, 505) - 0.5f) * 0.12f));
        mb.BoxM(m, Shade(wood, 0.78f + 0.35f * H(k, 6, 506)));
    }
    for (int sd = -1; sd <= 1; sd += 2) {                                       // stringers under the planks
        const float z = zc + sd * 0.7f;
        for (int i = 0; i < 12; ++i) {
            float xa_ = x0 + L * i / 12, xb_ = x0 + L * (i + 1) / 12;
            Seg(mb, { xa_, top - 0.11f - Sag(xa_, 0.06f), z }, { xb_, top - 0.11f - Sag(xb_, 0.06f), z }, 0.035f, Shade(rope, 0.8f));
        }
        const float zp = zc + sd * zr;
        for (float px : { x0 + 0.05f, x1 - 0.05f }) {                           // posts at both banks
            Seg(mb, { px, top - 0.35f, zp }, { px, top + 1.05f, zp }, 0.07f, post, 6);
            if (cave) {
                Vector3 lp = { px, top + 1.12f, zp };
                mb.Blob(lp, { 0.09f, 0.11f, 0.09f }, { 110, 230, 255, 255 }, 255, seed + (int)(px * 10), 3, 5);   // glow-crystal lantern
                glowsOut.push_back(lp);
            } else mb.Blob({ px, top + 1.07f, zp }, { 0.09f, 0.05f, 0.09f }, Shade(post, 0.8f), 255, seed, 3, 5);
        }
        Vector3 prev{};                                                          // hand rope (sagging), with hangers down to the planks
        const int n = 16;
        for (int i = 0; i <= n; ++i) {
            float x = x0 + 0.05f + (L - 0.1f) * i / n;
            Vector3 p = { x, top + 0.98f - Sag(x, 0.38f), zp };
            if (i > 0) Seg(mb, prev, p, 0.022f, rope, 4);
            if (i > 0 && i < n && i % 2 == 0) Seg(mb, p, { x, top - 0.02f - Sag(x, 0.06f), zc + sd * 0.72f }, 0.012f, Shade(rope, 0.85f), 3);
            prev = p;
        }
    }
}
} // namespace

// lava flows crossing the path: a scrolling, self-lit surface running from the back of the cave to the front,
// two layers moving at different speeds, a heat glow above, embers, and point lights (see CaveLights)
void Renderer::DrawLava(const Game& g) {
    if (lavaSpans.empty() || lavaTex.id == 0) return;
    const float cx = cam.target.x;
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    for (const auto& ls : lavaSpans) {
        if (ls.x1 < cx - 24 || ls.x0 > cx + 24) continue;
        const float xa = ls.x0 - 0.08f, xb = ls.x1 + 0.08f, za = ZB - 2.5f, zb = ZF + 0.45f, y = ls.y + 0.02f * std::sin(g.time * 1.1f + ls.x0);
        for (int layer = 0; layer < 2; ++layer) {
            if (layer == 1) BeginBlendMode(BLEND_ADDITIVE);
            const float sp = layer ? 0.13f : 0.07f, rep = layer ? 0.55f : 0.33f, off = g.time * sp;
            const unsigned char a = layer ? 120 : 255;
            rlSetTexture(lavaTex.id);
            rlBegin(RL_QUADS);
            const int nz = 8;                                                // a gentle bulge across the flow
            for (int i = 0; i < nz; ++i) {
                float z0 = za + (zb - za) * i / nz, z1 = za + (zb - za) * (i + 1) / nz;
                float y0 = y + 0.03f * std::sin(z0 * 1.7f + g.time * 2.0f), y1 = y + 0.03f * std::sin(z1 * 1.7f + g.time * 2.0f);
                if (layer) { y0 += 0.005f; y1 += 0.005f; }
                rlColor4ub(255, 255, 255, a);
                rlTexCoord2f(xa * rep + layer * 0.37f, z0 * rep - off); rlVertex3f(xa, y0, z0);
                rlTexCoord2f(xa * rep + layer * 0.37f, z1 * rep - off); rlVertex3f(xa, y1, z1);
                rlTexCoord2f(xb * rep + layer * 0.37f, z1 * rep - off); rlVertex3f(xb, y1, z1);
                rlTexCoord2f(xb * rep + layer * 0.37f, z0 * rep - off); rlVertex3f(xb, y0, z0);
            }
            // ...and over the front edge: a lava fall pouring down the cliff face into the dark
            const float zf = zb, ybot = y - 9.0f, fo = -g.time * (layer ? 0.9f : 0.6f);   // negative: the pattern pours downward
            for (int i = 0; i < 6; ++i) {
                float ya_ = y - (y - ybot) * i / 6, yb_ = y - (y - ybot) * (i + 1) / 6;
                float bulge0 = 0.12f * std::min(1.0f, (y - ya_) * 2.0f), bulge1 = 0.12f * std::min(1.0f, (y - yb_) * 2.0f);
                unsigned char aa = (unsigned char)(a * std::clamp(1.0f - i / 6.0f * 0.6f, 0.0f, 1.0f));
                rlColor4ub(255, 255, 255, aa);
                rlTexCoord2f(xa * rep + layer * 0.37f, (y - ya_) * rep * 1.6f + fo); rlVertex3f(xa + 0.06f, ya_, zf + bulge0);
                rlTexCoord2f(xb * rep + layer * 0.37f, (y - ya_) * rep * 1.6f + fo); rlVertex3f(xb - 0.06f, ya_, zf + bulge0);
                rlTexCoord2f(xb * rep + layer * 0.37f, (y - yb_) * rep * 1.6f + fo); rlVertex3f(xb - 0.1f, yb_, zf + bulge1);
                rlTexCoord2f(xa * rep + layer * 0.37f, (y - yb_) * rep * 1.6f + fo); rlVertex3f(xa + 0.1f, yb_, zf + bulge1);
            }
            rlEnd();
            rlSetTexture(0);
            rlDrawRenderBatchActive();
            if (layer == 1) EndBlendMode();
        }
        const float mx = (ls.x0 + ls.x1) * 0.5f;                            // heat glow + embers
        for (int k = 0; k < 4; ++k) glows.push_back({ { mx + (ls.x1 - ls.x0) * 0.3f * std::sin(k * 1.9f), ls.y + 0.25f, -2.6f + 1.2f * k }, 1.1f, { 255, 110, 30, 60 } });
        if (FR(0, 1) < frameDt * 9) SpawnFlame({ FR(ls.x0, ls.x1), ls.y + 0.05f, FR(-3.0f, 0.8f) }, { FR(-0.1f, 0.1f), FR(0.6f, 1.3f), 0 }, FR(0.5f, 0.9f), FR(0.04f, 0.08f), 3, { 255, 170, 60, 255 });
    }
    rlEnableBackfaceCulling();
}

void Renderer::DrawCaveCrystals(const Game& g) {
    const float cx = cam.target.x;
    for (const auto& cr : caveCrystals) {
        if (std::fabs(cr.p.x - cx) > 24) continue;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(cr.w, cr.h, cr.w), MatrixRotateY(cr.ry)), MatrixRotateXYZ({ cr.tx, 0, cr.tz })), MatrixTranslate(cr.p.x, cr.p.y, cr.p.z));
        Part(crystalM, m, Mix(cr.c, Color{ 255, 255, 255, 255 }, 0.25f), shadowPass ? 0.0f : 0.7f);
        if (!shadowPass) {
            float pulse = 0.8f + 0.2f * std::sin(g.time * 1.3f + cr.p.x * 3 + cr.p.z);
            glows.push_back({ { cr.p.x, cr.p.y + cr.h * 0.5f, cr.p.z }, cr.h * 0.9f + 0.2f, { cr.c.r, cr.c.g, cr.c.b, (unsigned char)(22 * pulse) } });
        }
    }
}

void Renderer::CaveLights(const Game& g) {                         // the brightest crystal clusters near the camera light the cave
    const float cx = cam.target.x;
    for (const auto& ls : lavaSpans) {                                   // lava flows light the cave orange
        if (std::fabs((ls.x0 + ls.x1) * 0.5f - cx) > 18 || lights.size() >= 11) continue;
        float fl = 0.9f + 0.1f * std::sin(g.time * 3.1f + ls.x0) + 0.05f * std::sin(g.time * 7.3f);
        lights.push_back({ { (ls.x0 + ls.x1) * 0.5f, ls.y + 0.7f, -0.6f }, 7.5f, { 1.0f, 0.42f, 0.12f }, 3.2f * fl });
        lights.push_back({ { (ls.x0 + ls.x1) * 0.5f, ls.y + 0.6f, -3.2f }, 6.0f, { 1.0f, 0.38f, 0.1f }, 2.4f * fl });
    }
    std::vector<std::pair<float, const CaveCrystal*>> near;
    for (const auto& cr : caveCrystals) if (cr.light && std::fabs(cr.p.x - cx) < 16) near.push_back({ std::fabs(cr.p.x - cx), &cr });
    std::sort(near.begin(), near.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < near.size() && lights.size() < 13; ++i) {
        const CaveCrystal& cr = *near[i].second;
        float pulse = 0.85f + 0.15f * std::sin(g.time * 1.3f + cr.p.x * 3 + cr.p.z);
        lights.push_back({ { cr.p.x, cr.p.y + 0.6f, cr.p.z + 0.5f }, 5.5f, { cr.c.r / 255.0f, cr.c.g / 255.0f, cr.c.b / 255.0f }, 1.6f * pulse });
    }
}
