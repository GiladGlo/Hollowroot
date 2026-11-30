// Hollowroot - Ruins Deep dressing (region 2): carved columns, arched walls and roofless houses of the mountainside city,
// flagstone streets, the temple doorway into the mountain (depth 7), the catacombs' arcades, tombs and torches and the
// broken stair shaft up to the daylight (depth 8), and the summit citadel's gate (depth 9). Plus the per-frame parts:
// sky (dawn / storm), rain and lightning, torch flames and daylight glows, and their lights.
#include "R3DInternal.h"

namespace r3d {
const Color RUIN_STONE = { 186, 172, 146, 255 }, RUIN_DARK = { 128, 116, 98, 255 }, RUIN_MOSS = { 98, 114, 64, 255 }, CRYPT_STONE = { 122, 112, 98, 255 };

static Color StoneVar(Color c, int seed, int k) { return Shade(c, 0.84f + 0.26f * H(seed, k, 401)); }

// a fluted column: plinth, base moulding, stacked drums (broken ones end in a jagged stump), capital and abacus
void RuinColumn(MB& mb, Vector3 b, float h, float r, bool broken, int seed, Color c) {
    mb.BoxAt({ b.x, b.y + 0.12f, b.z }, { 2.5f * r, 0.26f, 2.5f * r }, StoneVar(c, seed, 1), 0.1f * (H(seed, 2) - 0.5f));
    mb.Prism({ b.x, b.y + 0.25f, b.z }, 1.18f * r, 1.02f * r, 0.16f, 14, StoneVar(c, seed, 3));
    const int drums = std::max(1, (int)(h / 0.85f));
    float y = b.y + 0.41f;
    const float shaftH = h - 0.41f - (broken ? 0.0f : 0.42f);
    for (int i = 0; i < drums; ++i) {
        float dh = shaftH / drums, rr = r * (1.0f - 0.08f * (y - b.y) / std::max(1.0f, h));
        float off = broken ? 0.03f * (H(seed, i, 5) - 0.5f) * i : 0.0f;
        if (broken && i == drums - 1) {                                  // the broken top: a short drum and a jagged stump
            mb.Prism({ b.x + off, y, b.z }, rr, rr * 0.98f, dh * 0.45f, 16, StoneVar(c, seed, 10 + i));
            mb.Cone({ b.x + off, y + dh * 0.45f, b.z }, rr * 0.98f, dh * (0.25f + 0.3f * H(seed, 7)), 8, StoneVar(c, seed, 30), 255, seed);
            break;
        }
        mb.Prism({ b.x + off, y, b.z }, rr, rr * 0.99f, dh - 0.015f, 16, StoneVar(c, seed, 10 + i));
        y += dh;
    }
    if (!broken) {
        mb.Prism({ b.x, y, b.z }, r * 0.95f, r * 1.35f, 0.24f, 14, StoneVar(c, seed, 40));
        mb.BoxAt({ b.x, y + 0.32f, b.z }, { 2.9f * r, 0.17f, 2.9f * r }, StoneVar(c, seed, 41));
    }
    if (H(seed, 50) < 0.6f) mb.Blob({ b.x + r * 0.5f, b.y + 0.5f + 0.4f * H(seed, 51), b.z + r * 0.7f }, { r * 0.6f, 0.18f, r * 0.4f }, RUIN_MOSS, 255, seed, 3, 6);
}

// a stone wall of staggered courses along `rotY`, with arched openings and a broken, ragged top
void RuinWall(MB& mb, Vector3 b, float len, float h, float thick, int arches, float rotY, int seed, Color c) {
    const Vector3 ax = { std::cos(rotY), 0, -std::sin(rotY) };
    const float course = 0.42f;
    auto TopAt = [&](float s) { return h * (0.5f + 0.5f * VN(s * 0.55f + seed * 0.37f, 1.3f, seed)) * (0.8f + 0.2f * std::sin(s / len * 3.14f)); };
    auto InOpening = [&](float s, float y) {
        for (int k = 0; k < arches; ++k) {
            const float cx = len * (k + 0.5f) / arches, hw = std::min(0.75f, len / arches * 0.32f), spring = 1.55f;
            const float dx = std::fabs(s - cx);
            if (dx < hw && y < spring) return true;
            if (y >= spring && dx * dx + (y - spring) * (y - spring) < hw * hw) return true;
        }
        return false;
    };
    for (int row = 0; row * course < h; ++row) {
        const float y = row * course + course * 0.5f, bw = 0.62f + 0.2f * H(seed, row, 3), shift = (row % 2) * bw * 0.5f;
        for (float s = -shift; s < len; s += bw) {
            const float s0 = std::max(0.0f, s), s1 = std::min(len, s + bw), sm = (s0 + s1) * 0.5f;
            if (s1 - s0 < 0.08f || y > TopAt(sm) || InOpening(sm, y)) continue;
            const Vector3 p = Vector3Add(b, Vector3Scale(ax, sm));
            const int k = row * 97 + (int)(s * 10);
            Color cc = StoneVar(c, seed, k);
            if (y < 0.9f && H(seed, k, 6) < 0.3f) cc = Mix(cc, RUIN_MOSS, 0.45f);
            mb.BoxAt({ p.x, p.y + y, p.z }, { s1 - s0 - 0.025f, course - 0.025f, thick * (0.94f + 0.08f * H(seed, k, 7)) }, cc, rotY);
        }
    }
    for (int k = 0; k < arches; ++k) {                                  // voussoirs round each arch
        const float cx = len * (k + 0.5f) / arches, hw = std::min(0.75f, len / arches * 0.32f), spring = 1.55f;
        if (spring + hw > TopAt(cx) + 0.2f) continue;
        for (int i = 0; i <= 6; ++i) {
            const float a = PI * i / 6;
            const float s = cx + std::cos(a) * (hw + 0.12f), y = spring + std::sin(a) * (hw + 0.12f);
            const Vector3 p = Vector3Add(b, Vector3Scale(ax, s));
            Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.26f, 0.2f, thick * 1.06f), MatrixRotateZ(a - PI / 2)), MatrixRotateY(rotY)), MatrixTranslate(p.x, p.y + y, p.z));
            mb.BoxM(m, StoneVar(c, seed, 300 + i));
        }
    }
}

// a roofless house or tower: four walls with windows, a doorway at the front
void RuinBuilding(MB& mb, Vector3 b, float w, float d, float h, int seed, Color c) {
    const float t = 0.34f;
    RuinWall(mb, { b.x - w / 2, b.y, b.z + d / 2 }, w, h, t, std::max(1, (int)(w / 1.8f)), 0, seed, c);
    RuinWall(mb, { b.x - w / 2, b.y, b.z - d / 2 }, w, h * 1.08f, t, std::max(1, (int)(w / 2.2f)), 0, seed + 1, c);
    RuinWall(mb, { b.x - w / 2, b.y, b.z + d / 2 }, d, h * 0.95f, t, 1, PI / 2, seed + 2, c);
    RuinWall(mb, { b.x + w / 2, b.y, b.z + d / 2 }, d, h * 1.02f, t, 1, PI / 2, seed + 3, c);
    for (int i = 0; i < 4; ++i)                                            // fallen blocks round it
        mb.BoxAt({ b.x + (H(seed, i, 60) - 0.5f) * (w + 1.5f), b.y + 0.15f, b.z + d / 2 + 0.3f + 0.6f * H(seed, i, 61) }, { 0.55f, 0.3f, 0.4f }, StoneVar(c, seed, 400 + i), 6.28f * H(seed, i, 62));
}

// a slender dark cypress, the trees of the old city
void Cypress(MB& mb, Vector3 b, float h, int seed) {
    mb.Prism(b, 0.09f, 0.06f, h * 0.2f, 6, { 84, 64, 46, 255 });
    const Color dk = { 34, 62, 40, 255 };
    for (int i = 0; i < 4; ++i) {
        float u = i / 4.0f;
        mb.Blob({ b.x + 0.05f * (H(seed, i) - 0.5f), b.y + h * (0.28f + 0.5f * u), b.z }, { h * (0.13f - 0.025f * i), h * 0.26f, h * (0.13f - 0.025f * i) }, Shade(dk, 0.85f + 0.3f * H(seed, i, 2)), 200, seed + i, 4, 8);
    }
    mb.Cone({ b.x, b.y + h * 0.82f, b.z }, h * 0.06f, h * 0.2f, 7, dk, 160, seed);
}

// a cut stone block / fallen column drum lying in the grass
void RuinBlock(MB& mb, Vector3 p, float s, int seed, Color c) {
    if (H(seed, 70) < 0.45f) {                                              // a drum on its side
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixRotateZ(PI / 2), MatrixRotateY(6.28f * H(seed, 71))), MatrixTranslate(p.x, p.y + 0.32f * s, p.z));
        PrismM(mb, m, 0.32f * s, 0.32f * s, 0.6f * s, 14, StoneVar(c, seed, 72));
    } else mb.BoxAt({ p.x, p.y + 0.2f * s, p.z }, { 0.8f * s, 0.42f * s, 0.55f * s }, StoneVar(c, seed, 73), 6.28f * H(seed, 74));
    if (H(seed, 75) < 0.5f) mb.Blob({ p.x, p.y + 0.42f * s, p.z }, { 0.3f * s, 0.06f, 0.2f * s }, RUIN_MOSS, 255, seed, 3, 6);
}

// a stone landing / balcony: a slab on corbels (the walk height and front edge match the cave ledges)
void RuinLedge(MB& mb, float xa, float xb, float top, int seed, const std::function<float(float, float)>& groundUnder, Color c) {
    const float len = xb - xa;
    const int n = std::max(1, (int)std::round(len / 0.75f));
    for (int i = 0; i < n; ++i) {                                          // the slab in a few worn pieces
        const float s0 = xa + len * i / n, s1 = xa + len * (i + 1) / n;
        mb.BoxAt({ (s0 + s1) * 0.5f, top - 0.14f - 0.02f * H(seed, i, 1), -0.55f }, { s1 - s0 - 0.03f, 0.28f, 2.3f + 0.1f * H(seed, i, 2) }, StoneVar(c, seed, i));
    }
    mb.BoxAt({ (xa + xb) * 0.5f, top - 0.33f, -0.55f }, { len + 0.1f, 0.1f, 2.45f }, Shade(c, 0.7f));   // moulding under the lip
    for (float x = xa + 0.35f; x < xb - 0.2f; x += 1.1f) {                  // corbels / a pier down to the ground
        const float g = groundUnder(x, 0.3f);
        if (top - g < 4.5f && g > -5) RuinColumn(mb, { x, g, -1.2f }, top - 0.38f - g, 0.17f, false, seed + (int)(x * 7), c);
        else for (int k = 0; k < 3; ++k) mb.BoxAt({ x, top - 0.5f - 0.18f * k, -1.4f + 0.12f * k }, { 0.34f - 0.06f * k, 0.18f, 0.9f - 0.25f * k }, Shade(c, 0.85f));
    }
}

// flagstones paving the street over the top surface of a column (x0..x0+1), z band zA..zB
void Flagstones(MB& mb, float x0, float top, float zA, float zB, int seed) {
    for (float z = zA; z < zB - 0.1f; z += 0.5f)
        for (int i = 0; i < 2; ++i) {
            const int k = (int)(z * 10) * 7 + i;
            if (H(seed, k, 80) < 0.12f) continue;                         // a missing stone: grass shows through
            const float off = ((int)(z * 2) % 2) * 0.25f;
            const float xa = x0 + i * 0.5f + off, w = 0.47f - 0.06f * H(seed, k, 81);
            const float zz = std::min(zB - 0.05f, z + 0.47f);
            const float wear = H(seed, k, 85);
            Color c = Shade(Mix({ 150, 138, 116, 255 }, { 112, 104, 92, 255 }, wear), 0.78f + 0.28f * H(seed, k, 86));
            if (H(seed, k, 82) < 0.18f) c = Mix(c, RUIN_MOSS, 0.45f);
            mb.BoxAt({ xa + 0.25f, top + 0.01f - 0.035f * H(seed, k, 83), (z + zz) * 0.5f }, { w, 0.06f, zz - z - 0.05f }, c, 0.1f * (H(seed, k, 84) - 0.5f));
        }
}

// a sarcophagus with a carved lid
void Sarcophagus(MB& mb, Vector3 p, float rotY, int seed) {
    mb.BoxAt({ p.x, p.y + 0.32f, p.z }, { 1.6f, 0.64f, 0.72f }, StoneVar(CRYPT_STONE, seed, 1), rotY);
    mb.BoxAt({ p.x, p.y + 0.7f, p.z }, { 1.7f, 0.14f, 0.8f }, StoneVar(CRYPT_STONE, seed, 2), rotY + 0.03f * (H(seed, 3) - 0.5f));
    mb.Blob({ p.x, p.y + 0.82f, p.z }, { 0.55f, 0.09f, 0.2f }, Shade(CRYPT_STONE, 1.05f), 255, seed, 3, 6);     // the effigy
    mb.Blob({ p.x + 0.62f * std::cos(rotY), p.y + 0.82f, p.z - 0.62f * std::sin(rotY) }, { 0.12f, 0.1f, 0.12f }, Shade(CRYPT_STONE, 1.05f), 255, seed + 1, 3, 6);
}

// a skull and bones heap (wall niches, floor)
void Bones(MB& mb, Vector3 p, float s, int seed) {
    const Color bone = { 214, 204, 176, 255 };
    for (int i = 0; i < 3; ++i) {
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixRotateZ(PI / 2 + 0.4f * (H(seed, i) - 0.5f)), MatrixRotateY(6.28f * H(seed, i, 1))), MatrixTranslate(p.x + (H(seed, i, 2) - 0.5f) * 0.3f * s, p.y + 0.04f * s, p.z));
        PrismM(mb, m, 0.03f * s, 0.03f * s, 0.42f * s, 5, Shade(bone, 0.9f));
    }
    mb.Blob({ p.x, p.y + 0.11f * s, p.z + 0.05f }, { 0.11f * s, 0.1f * s, 0.12f * s }, bone, 255, seed, 4, 7);
    mb.Blob({ p.x + 0.02f * s, p.y + 0.09f * s, p.z + 0.15f * s }, { 0.03f * s, 0.03f * s, 0.01f }, { 30, 26, 22, 255 }, 255, seed + 1, 2, 4);
}
}   // namespace r3d

using namespace r3d;

// ------------------------------------------------------------------ big set pieces, called from Renderer::Build

// depth 7: the street ends at a cliff; a temple front is carved into it and its doorway leads into the mountain.
// The mountain's front face stands in front of the gameplay plane, so the hero walks in behind it and is gone.
void Renderer::BuildTempleDoorway(MB& mb, const world::Level& L) {
    const int h = L.h;
    const float x0 = (float)L.featX, yD = (float)(h - L.surf[L.featX]);
    const float zF = 0.95f, xL = x0 - 0.6f, xR = (float)L.w + 10, yTop = yD + 24, yBot = yD - 10;
    const float dA = x0 + 0.15f, dB = x0 + 2.55f, dT = yD + 3.2f;                 // the doorway opening
    auto Z = [&](float x, float y) {                                   // rough rock, kept flush round the carved front
        const float near = std::clamp(1.0f - (std::max(std::fabs(x - (x0 + 1.35f)) - 2.6f, y - (yD + 5.4f)) / 1.5f), 0.0f, 1.0f);
        const float strata = 0.3f * std::floor(FBM(x * 0.15f, y * 0.9f, 508) * 4.0f);     // stepped beds of rock
        return zF + (1.0f - near) * (1.5f * FBM(x * 0.22f, y * 0.22f, 501) + 0.55f * FBM(x * 1.2f, y * 1.2f, 502) + 0.22f * VN(x * 4.0f, y * 4.0f, 509) + strata);
    };
    auto Rock = [&](float x, float y) {
        const float n = FBM(x * 0.22f, y * 0.22f, 503), s2 = FBM(x * 0.9f, y * 0.9f, 505), strata = 0.5f + 0.5f * std::sin(y * 2.3f + 2.0f * FBM(x * 0.2f, y * 0.1f, 506));
        Color c = Mix({ 126, 110, 92, 255 }, { 74, 68, 64, 255 }, n);
        c = Shade(c, 0.62f + 0.3f * s2 + 0.16f * strata);
        const float moss = std::clamp((FBM(x * 0.5f, y * 0.5f, 507) - 0.6f) * 3.0f, 0.0f, 1.0f);
        return Mix(c, Color{ 88, 104, 60, 255 }, moss * 0.6f);
    };
    const float st = 0.5f;
    for (float y = yBot; y < yTop; y += st)
        for (float x = xL; x < xR; x += st) {
            const float xc = x + st * 0.5f, yc = y + st * 0.5f;
            if (xc > dA && xc < dB && yc > yD - 0.6f && yc < dT) continue;          // the opening
            if (xc < x0 + 3.6f && xc > x0 - 1.2f && yc > yD - 0.6f && yc < yD + 5.2f && !(xc > dA && xc < dB)) {   // dressed stone round the facade
                mb.Quad({ x, y, zF - 0.05f }, { x + st, y, zF - 0.05f }, { x + st, y + st, zF - 0.05f }, { x, y + st, zF - 0.05f }, Shade(RUIN_STONE, 0.75f));
                continue;
            }
            const float ex = std::max(0.0f, 1.0f - (x - xL) / 1.5f);              // the left edge rounds back into the cliff
            auto P = [&](float px, float py) { float e = std::max(0.0f, 1.0f - (px - xL) / 1.5f); return Vector3{ px + 0.3f * e * e, py, Z(px, py) - 2.5f * e * e }; };
            (void)ex;
            QuadC(mb, P(x, y), P(x + st, y), P(x + st, y + st), P(x, y + st), Rock(x, y), Rock(x + st, y), Rock(x + st, y + st), Rock(x, y + st));
        }
    for (float y = yBot; y < yTop; y += 1.0f)                                    // the cliff's left flank, back into the mountain
        for (float z = -40; z < zF - 2.4f; z += 1.0f)
            mb.Quad({ xL + 0.3f, y, z + 1 }, { xL + 0.3f, y, z }, { xL + 0.3f, y + 1, z }, { xL + 0.3f, y + 1, z + 1 }, Rock(z, y));
    // inside: a dark back wall and ceiling behind the doorway
    const float ceil = yD + (float)L.featRow + 0.2f;
    for (int c = L.featX; c < L.w; ++c) {
        const float fy = (float)(h - L.surf[c]);
        mb.Quad({ (float)c, fy - 1, -1.3f }, { c + 1.0f, fy - 1, -1.3f }, { c + 1.0f, ceil, -1.3f }, { (float)c, ceil, -1.3f }, Shade(RUIN_DARK, 0.45f));
        mb.Quad({ (float)c, ceil, -1.3f }, { c + 1.0f, ceil, -1.3f }, { c + 1.0f, ceil, zF }, { (float)c, ceil, zF }, Shade(RUIN_DARK, 0.35f));
    }
    // the temple front: steps, two columns, entablature and pediment
    const float fz = zF - 0.15f;                                  // engaged in the rock face, standing on the street
    for (int k = 0; k < 2; ++k) mb.BoxAt({ (dA + dB) * 0.5f, yD + 0.08f + 0.16f * k - 0.16f, std::min(0.55f, fz) - 0.2f * k }, { dB - dA + 2.6f - 0.5f * k, 0.16f, 0.8f - 0.3f * k }, StoneVar(RUIN_STONE, 7, k));
    for (int k = 0; k < 9; ++k) {                                      // boulders, shrubs and creepers along the foot of the cliff
        const float bx = x0 + 4.0f + 2.2f * k + H(k, 51), by = (float)(h - L.surf[std::min(L.w - 1, (int)bx)]);
        mb.Blob({ bx, by + 0.3f, zF + 0.5f + 0.3f * H(k, 52) }, { 0.5f + 0.4f * H(k, 53), 0.4f + 0.3f * H(k, 54), 0.4f }, Shade({ 96, 88, 78, 255 }, 0.8f + 0.3f * H(k, 55)), 255, 900 + k, 4, 7);
        mb.Blob({ bx + 0.6f, by + 0.35f, zF + 0.7f }, { 0.45f, 0.3f, 0.3f }, Shade(RUIN_MOSS, 0.8f + 0.3f * H(k, 56)), 255, 950 + k, 4, 7);
    }
    for (int k = 0; k < 14; ++k) {                                     // creepers hanging down the face
        const float vx = xL + 1.0f + 1.7f * k + H(k, 61), vy = yD + 5.0f + 6.0f * H(k, 62), len = 1.5f + 3.0f * H(k, 63);
        if (vx > x0 - 1.3f && vx < x0 + 4.0f) continue;
        Blade2(mb, { vx, vy, zF + 1.2f }, -len, 0.15f * (H(k, 64) - 0.5f), 0.09f, Shade(RUIN_MOSS, 0.7f), Shade(RUIN_MOSS, 1.05f));
    }
    RuinColumn(mb, { dA - 0.45f, yD, fz }, 3.6f, 0.28f, false, 711, RUIN_STONE);
    RuinColumn(mb, { dB + 0.45f, yD, fz }, 3.6f, 0.28f, false, 713, RUIN_STONE);
    const float eY = yD + 3.62f, eA = dA - 1.0f, eB = dB + 1.0f;
    mb.BoxAt({ (eA + eB) * 0.5f, eY + 0.22f, fz }, { eB - eA, 0.44f, 0.9f }, StoneVar(RUIN_STONE, 9, 1));
    mb.BoxAt({ (eA + eB) * 0.5f, eY + 0.52f, fz }, { eB - eA + 0.2f, 0.16f, 1.0f }, StoneVar(RUIN_STONE, 9, 2));
    const Vector3 pa = { eA - 0.1f, eY + 0.6f, fz + 0.5f }, pb = { eB + 0.1f, eY + 0.6f, fz + 0.5f }, pt = { (eA + eB) * 0.5f, eY + 1.75f, fz + 0.5f };
    mb.Tri(pa, pb, pt, StoneVar(RUIN_STONE, 9, 3));
    mb.Tri({ pa.x, pa.y, fz - 0.5f }, { pt.x, pt.y, fz - 0.5f }, { pb.x, pb.y, fz - 0.5f }, StoneVar(RUIN_STONE, 9, 3));
    mb.Quad(pa, pt, { pt.x, pt.y, fz - 0.5f }, { pa.x, pa.y, fz - 0.5f }, StoneVar(RUIN_STONE, 9, 4));
    mb.Quad(pt, pb, { pb.x, pb.y, fz - 0.5f }, { pt.x, pt.y, fz - 0.5f }, StoneVar(RUIN_STONE, 9, 5));
    mb.Tri({ pa.x + 0.35f, pa.y + 0.1f, pa.z + 0.02f }, { pb.x - 0.35f, pb.y + 0.1f, pb.z + 0.02f }, { pt.x, pt.y - 0.25f, pt.z + 0.02f }, Shade(RUIN_STONE, 0.78f));   // tympanum
    mb.BoxAt({ (dA + dB) * 0.5f, dT + 0.12f, fz - 0.25f }, { dB - dA + 0.3f, 0.25f, 0.5f }, StoneVar(RUIN_STONE, 9, 6));   // lintel
    for (int k = 0; k < 2; ++k) mb.BoxAt({ k ? dB + 0.08f : dA - 0.08f, (yD + dT) * 0.5f, fz - 0.3f }, { 0.16f, dT - yD, 0.5f }, StoneVar(RUIN_STONE, 9, 7 + k));   // door jambs
    torches.push_back({ { dA - 1.0f, yD + 2.0f, fz + 0.3f }, 0.3f });
    torches.push_back({ { dB + 1.0f, yD + 2.0f, fz + 0.3f }, 1.7f });
}

// depth 8: the broken stair shaft. A round masonry well behind the landings, open to the daylight at the top.
void Renderer::BuildStairShaft(MB& mb, const world::Level& L) {
    const int h = L.h;
    const float xa = (float)L.featX, xb = (float)L.featX1 + 1, cx = (xa + xb) * 0.5f;
    const float yF = (float)(h - L.surf[L.featX]), yL = (float)(h - L.featRow);
    const float R = (xb - xa) * 0.5f + 0.9f, cz = -1.6f;
    for (float y = yF - 0.5f; y < yL + 2.4f; y += 0.42f) {                       // the well's back half, course by course
        const int row = (int)((y - yF) / 0.42f);
        const float broken = y > yL - 0.5f ? (y - yL + 0.5f) * 0.5f : 0.0f;
        for (int i = 0; i < 14; ++i) {
            const float a = PI * (i + 0.5f * (row % 2)) / 14.0f;
            if (broken > 0 && H(row, i, 9) < broken) continue;
            Vector3 p = { cx - std::cos(a) * R, y, cz - std::sin(a) * R * 0.75f };
            Color bc = Shade(StoneVar(CRYPT_STONE, row, i), 0.75f);
            if (H(row, i, 11) < 0.2f) bc = Mix(bc, { 70, 92, 60, 255 }, 0.5f);       // damp moss where the light reaches
            mb.BoxAt(p, { PI * R / 14.0f * 0.97f, 0.4f, 0.5f }, bc, a - PI / 2);
        }
    }
    for (int k = 0; k < 7; ++k)                                                // rubble from the collapsed stair on the floor
        RuinBlock(mb, { xa + 0.4f + (xb - xa - 0.8f) * H(k, 41), yF, -2.6f + 2.2f * H(k, 42) }, 0.7f + 0.5f * H(k, 43), 4400 + k, CRYPT_STONE);
    Bones(mb, { xa + 1.0f, yF, -0.2f }, 1.1f, 4410);
    // the sky beyond the top: a bright wash behind the opening and the light pouring down
    for (int i = 0; i < 6; ++i) {
        const float ya = yL - 1.0f + i * 2.0f, yb = ya + 2.0f;
        Color c = Mix({ 196, 186, 166, 255 }, { 120, 146, 186, 255 }, i / 5.0f);
        mb.Quad({ xa - 6, ya, -7.0f }, { xb + 14, ya, -7.0f }, { xb + 14, yb, -7.0f }, { xa - 6, yb, -7.0f }, c);
    }
    caveShafts.push_back({ { cx, yF, -0.8f }, yL + 6.0f, 0.0f });
    caveShafts.push_back({ { cx - 1.2f, yF, -2.2f }, yL + 6.0f, 2.0f });
    doorGlows.push_back({ cx, yL + 2.5f, -3.0f });
    doorGlows.push_back({ xb + 3.0f, yL + 2.0f, -2.0f });
}

// depth 8 start: the passage down from the temple doorway, daylight behind at the top of the slope
void Renderer::BuildPassageTop(MB& mb, const world::Level& L) {
    const float y0 = (float)(L.h - L.surf[0]);
    for (int k = 0; k < 2; ++k) mb.BoxAt({ 0.25f + 2.9f * k, y0 + 1.8f - 0.5f * k, -1.4f }, { 0.5f, 3.6f, 0.7f }, StoneVar(CRYPT_STONE, 3, k));
    mb.BoxAt({ 1.6f, y0 + 3.75f, -1.4f }, { 3.6f, 0.4f, 0.8f }, StoneVar(CRYPT_STONE, 3, 5));
    doorGlows.push_back({ 0.3f, y0 + 1.6f, -1.0f });
    torches.push_back({ { 3.2f, y0 + 1.6f, -1.0f }, 0.9f });
}

// depth 9 start: the top of the broken stairwell the hero climbed out of
void Renderer::BuildStairwellTop(MB& mb, const world::Level& L) {
    const float y0 = (float)(L.h - L.surf[1]), cx = 1.4f, cz = -2.4f;
    for (int i = 0; i < 16; ++i) {
        const float a = 6.2832f * i / 16;
        if (i >= 4 && i <= 6) continue;                                        // the gap the hero came out of
        const float hh = 0.5f + 0.7f * H(i, 91);
        mb.BoxAt({ cx + std::cos(a) * 1.3f, y0 + hh * 0.5f, cz + std::sin(a) * 1.0f }, { 0.55f, hh, 0.4f }, StoneVar(RUIN_STONE, i, 92), -a);
    }
    for (int k = 0; k < 4; ++k) mb.BoxAt({ cx + 0.4f - 0.2f * k, y0 - 0.15f - 0.28f * k, cz + 0.2f - 0.3f * k }, { 0.9f, 0.16f, 0.5f }, StoneVar(RUIN_STONE, k, 93), 0.6f * k);
}

// depth 9 end: the citadel gate - two towers, an arch and the wall over it
void Renderer::BuildCitadelGate(MB& mb, const world::Level& L) {
    const float ex = L.exit.x / world::TILE, y0 = (float)(L.h - L.surf[L.w - 4]), z = -1.9f;
    for (int s = -1; s <= 1; s += 2) {
        const float tx = ex + s * 2.6f;
        for (float y = y0 - 1; y < y0 + 10; y += 0.5f)
            for (int i = 0; i < 4; ++i) mb.BoxAt({ tx - 0.84f + 0.56f * i + 0.28f * ((int)(y * 2) % 2), y + 0.25f, z }, { 0.54f, 0.48f, 2.2f }, StoneVar({ 118, 116, 120, 255 }, (int)(y * 2), i + s * 7));
        for (int i = 0; i < 4; ++i) if (i % 2 == 0) mb.BoxAt({ tx - 0.84f + 0.56f * i, y0 + 10.4f, z }, { 0.5f, 0.8f, 2.3f }, { 108, 106, 112, 255 });   // merlons
        mb.Quad({ tx - 0.3f, y0 + 8.6f, z + 1.15f }, { tx + 0.3f, y0 + 8.6f, z + 1.15f }, { tx + 0.3f, y0 + 4.6f, z + 1.15f }, { tx - 0.3f, y0 + 4.6f, z + 1.15f }, { 150, 30, 36, 255 });   // banner
    }
    for (float y = y0 + 3.8f; y < y0 + 8; y += 0.5f)                          // the wall over the arch
        for (float x = ex - 1.6f; x < ex + 1.6f; x += 0.55f) {
            const float dx = x + 0.27f - ex, ay = y + 0.25f - (y0 + 2.4f);
            if (ay < 0 || dx * dx + ay * ay < 1.9f * 1.9f) continue;
            mb.BoxAt({ x + 0.27f, y + 0.25f, z }, { 0.53f, 0.48f, 1.8f }, StoneVar({ 118, 116, 120, 255 }, (int)(y * 2), (int)(x * 5)));
        }
    for (int i = 0; i <= 8; ++i) {                                               // the arch
        const float a = PI * i / 8, ax = ex + std::cos(a) * 1.75f, ay = y0 + 2.4f + std::sin(a) * 1.75f;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(0.36f, 0.3f, 1.9f), MatrixRotateZ(a - PI / 2)), MatrixTranslate(ax, ay, z));
        mb.BoxM(m, StoneVar({ 136, 132, 130, 255 }, i, 95));
    }
    for (int s = -1; s <= 1; s += 2) torches.push_back({ { ex + s * 1.95f, y0 + 2.2f, z + 1.2f }, 1.0f + s });
}

// ------------------------------------------------------------------ per frame

void Renderer::RuinLights(const Game& g) {
    const float cx = cam.target.x;
    std::vector<std::pair<float, const Torch*>> near;
    for (const auto& t : torches) if (std::fabs(t.p.x - cx) < 14) near.push_back({ std::fabs(t.p.x - cx), &t });
    std::sort(near.begin(), near.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < near.size() && i < 4 && lights.size() < 13; ++i) {
        const Torch& t = *near[i].second;
        const float fl = 0.85f + 0.1f * std::sin(g.time * 13 + t.ph * 7) + 0.06f * std::sin(g.time * 31 + t.ph);
        lights.push_back({ Vector3Add(t.p, { 0, 0.3f, 0.4f }), under ? 6.5f : 5.0f, { 1.0f, 0.58f, 0.24f }, (under ? 2.4f : 1.6f) * fl });
    }
    for (const auto& d : doorGlows)                                             // daylight from the openings
        if (std::fabs(d.x - cx) < 16 && lights.size() < 14) lights.push_back({ d, 9.0f, { 1.0f, 0.93f, 0.8f }, 1.8f });
}

void Renderer::DrawRuinSky(const Game& g) {
    const int step = world::RegionStep(g.depth);
    if (step == 0) {                                                            // dawn: a low sun on the right, pink and gold bands
        const float sx = sceneW * 0.8f, sy = sceneH * 0.5f;
        sunScreen = { sx / sceneW, 1.0f - sy / sceneH };
        DrawCircleGradient((int)sx, (int)sy, sceneH * 0.6f, Color{ 255, 190, 140, 110 }, Color{ 255, 190, 140, 0 });
        DrawCircleGradient((int)sx, (int)sy, sceneH * 0.18f, Color{ 255, 236, 200, 180 }, Color{ 255, 220, 170, 0 });
        DrawCircle((int)sx, (int)sy, sceneH * 0.05f, Color{ 255, 248, 225, 255 });
        for (int i = 0; i < 7; ++i) {                                           // long thin clouds lit from below
            float span = sceneW * 1.6f;
            float cxp = std::fmod(H(i, 14) * span - g.cam.x * 0.04f + g.time * 3 * (0.5f + H(i, 15)), span);
            if (cxp < 0) cxp += span;
            cxp -= sceneW * 0.3f;
            const float cy = sceneH * (0.08f + 0.32f * H(i, 16)), w = sceneW * (0.12f + 0.12f * H(i, 17)), hh = sceneH * 0.018f;
            const Color c = Mix({ 255, 170, 150, 120 }, { 255, 214, 170, 140 }, H(i, 18));
            for (int j = 0; j < 6; ++j)
                DrawEllipse((int)(cxp + (j - 2.5f) * w * 0.3f), (int)(cy + std::sin(j * 1.7f + i) * hh), w * 0.32f, hh * (1.2f + 0.6f * H(i, j)), c);
        }
        return;
    }
    // storm: heavy rolling cloud masses, a lightning bolt across the sky on a strike
    sunScreen = { 0.5f, 0.9f };
    for (int i = 0; i < 16; ++i) {
        float span = sceneW * 1.8f;
        float cxp = std::fmod(H(i, 24) * span - g.cam.x * 0.05f + g.time * 14 * (0.5f + H(i, 25)), span);
        if (cxp < 0) cxp += span;
        cxp -= sceneW * 0.4f;
        const float cy = sceneH * (0.02f + 0.3f * H(i, 26)), s = sceneH * (0.1f + 0.08f * H(i, 27));
        const Color in = Mix({ 24, 26, 34, 200 }, { 60, 64, 80, 170 }, H(i, 28)), out = { in.r, in.g, in.b, 0 };
        for (int j = 0; j < 7; ++j) DrawCircleGradient((int)(cxp + (j - 3) * s * 0.6f), (int)(cy + std::sin(j * 1.3f + i) * s * 0.2f), s * (0.7f + 0.4f * H(i, j)), in, out);
    }
    if (g.flashT > 0.2f) {
        const int seed = (int)(g.thunderT * 100);
        float x = sceneW * (0.15f + 0.7f * H(seed, 1)), y = 0;
        const Color bc = { 230, 236, 255, (unsigned char)(255 * std::min(1.0f, (g.flashT - 0.2f) * 6)) };
        for (int k = 0; k < 10; ++k) {
            float nx = x + sceneW * 0.05f * (H(seed, k, 2) - 0.5f), ny = y + sceneH * 0.05f;
            DrawLineEx({ x, y }, { nx, ny }, 3.0f, bc);
            if (H(seed, k, 3) < 0.25f) DrawLineEx({ nx, ny }, { nx + sceneW * 0.04f * (H(seed, k, 4) - 0.5f), ny + sceneH * 0.06f }, 1.5f, bc);
            x = nx; y = ny;
        }
    }
}

void Renderer::DrawRuinAtmos(const Game& g) {
    const float cx = cam.target.x, t = g.time;
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    BeginBlendMode(BLEND_ADDITIVE);
    for (const auto& tc : torches) {                                            // torch flames: glow + licking flame particles
        if (std::fabs(tc.p.x - cx) > 24) continue;
        const float fl = 0.85f + 0.15f * std::sin(t * 17 + tc.ph * 9);
        DrawBillboard(cam, glowTex, Vector3Add(tc.p, { 0, 0.25f, 0 }), 1.6f * fl, { 255, 150, 60, 70 });
        DrawBillboard(cam, glowTex, Vector3Add(tc.p, { 0, 0.18f, 0 }), 0.45f * fl, { 255, 220, 150, 200 });
        if (FR(0, 1) < frameDt * 30) SpawnFlame(Vector3Add(tc.p, { FR(-0.05f, 0.05f), 0.05f, FR(-0.05f, 0.05f) }), { FR(-0.05f, 0.05f), FR(0.5f, 0.9f), 0 }, FR(0.25f, 0.45f), FR(0.08f, 0.13f), 0);
    }
    for (const auto& e : g.enemies) {                                           // a heavy's leap: a pulsing mark where it will land
        if (!e.alive || (e.kind != 5 && e.kind != 6) || e.bstate != 6 || (e.ai != Enemy::Windup && e.ai != Enemy::Lunge)) continue;
        const Vector3 p = W(e.homeX, e.climbFromY, 0.0f);
        const float k = e.ai == Enemy::Windup ? std::clamp(1.0f - e.aiT, 0.0f, 1.0f) : 1.0f, pu = 0.75f + 0.25f * std::sin(t * 14);
        const float R = (1.6f - 0.5f * k) * e.scale;
        const Color c = e.kind == 5 ? Color{ 255, 150, 60, 255 } : Color{ 200, 120, 60, 255 };
        rlSetTexture(glowTex.id);
        rlBegin(RL_QUADS);
        rlColor4ub(c.r, c.g, c.b, (unsigned char)std::min(255.0f, (150 + 105 * k) * pu));
        rlTexCoord2f(0, 0); rlVertex3f(p.x - R, p.y + 0.04f, p.z - R * 0.8f);
        rlTexCoord2f(0, 1); rlVertex3f(p.x - R, p.y + 0.04f, p.z + R * 0.8f);
        rlTexCoord2f(1, 1); rlVertex3f(p.x + R, p.y + 0.04f, p.z + R * 0.8f);
        rlTexCoord2f(1, 0); rlVertex3f(p.x + R, p.y + 0.04f, p.z - R * 0.8f);
        rlEnd();
        rlSetTexture(0);
        for (int ring = 0; ring < 3; ++ring)
            DrawCircle3D({ p.x, p.y + 0.05f, p.z }, R * (0.72f + 0.025f * ring), { 1, 0, 0 }, 90, { 255, 200, 120, (unsigned char)(230 * pu) });
        DrawCircle3D({ p.x, p.y + 0.05f, p.z }, R * 0.45f, { 1, 0, 0 }, 90, { 255, 220, 150, (unsigned char)(120 * pu * k) });
    }
    for (const auto& d : doorGlows) {                                           // daylight pouring in
        if (std::fabs(d.x - cx) > 26) continue;
        DrawBillboard(cam, glowTex, d, 6.0f, { 255, 236, 200, 55 });
        DrawBillboard(cam, glowTex, d, 2.5f, { 255, 248, 230, 80 });
    }
    rlDrawRenderBatchActive();
    EndBlendMode();
    if (!under && world::RegionStep(g.depth) == 2) {                             // rain: streaks around the camera, slanted by the wind
        rlBegin(RL_LINES);
        const Vector3 c0 = cam.target;
        for (int i = 0; i < 700; ++i) {
            const float ph = H(i, 61), sp = 18.0f + 6.0f * H(i, 62);
            const float y = c0.y + 9.0f - std::fmod(ph * 18.0f + t * sp, 18.0f);
            const float x = c0.x - 16 + 32 * H(i, 63) + (c0.y + 9.0f - y) * 0.25f, z = -6.0f + 14.0f * H(i, 64);
            const unsigned char a = (unsigned char)(60 + 60 * H(i, 65));
            rlColor4ub(190, 200, 225, a); rlVertex3f(x, y, z);
            rlColor4ub(190, 200, 225, 0); rlVertex3f(x - 0.12f, y + 0.55f, z);
        }
        rlEnd();
        rlDrawRenderBatchActive();
    }
    rlEnableDepthMask();
}
