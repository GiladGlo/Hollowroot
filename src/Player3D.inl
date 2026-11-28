// Hollowroot - detailed 3D hero: smooth sculpted body parts, two-bone limbs, cloth cape (verlet).
// Included at the end of Render3D.cpp (shares its mesh helpers).
#include <functional>

namespace {

enum PM { PM_THIGH, PM_SHIN, PM_BOOT, PM_UPPER, PM_FORE, PM_HAND, PM_TORSO, PM_SKIRT, PM_HEAD, PM_HAIR, PM_SWORD, PM_BOW, PM_QUIVER, PM_ARROW, PM_COUNT };

const Color kSkin{ 232, 190, 156, 255 }, kHair{ 92, 58, 34, 255 }, kTunic{ 44, 92, 162, 255 }, kVest{ 110, 76, 48, 255 }, kPants{ 66, 54, 46, 255 },
            kBoot{ 64, 44, 32, 255 }, kGlove{ 88, 60, 40, 255 }, kBelt{ 54, 36, 26, 255 }, kSteel{ 212, 218, 228, 255 }, kGold{ 214, 176, 88, 255 };

// smooth grid surface: rows x cols (cols wrap), normals from central differences, oriented away from In(row)
void GridSurf(MB& m, int rows, int cols, const std::function<Vector3(int, int)>& P, const std::function<Color(int, int)>& C,
              const std::function<Vector3(int)>& In) {
    std::vector<Vector3> g((size_t)(rows + 1) * cols), nr((size_t)(rows + 1) * cols);
    for (int i = 0; i <= rows; ++i) for (int j = 0; j < cols; ++j) g[(size_t)i * cols + j] = P(i, j);
    auto G = [&](int i, int j) { i = std::clamp(i, 0, rows); j = ((j % cols) + cols) % cols; return g[(size_t)i * cols + j]; };
    for (int i = 0; i <= rows; ++i)
        for (int j = 0; j < cols; ++j) {
            Vector3 n = Vector3CrossProduct(Vector3Subtract(G(i, j + 1), G(i, j - 1)), Vector3Subtract(G(i + 1, j), G(i - 1, j)));
            Vector3 out = Vector3Subtract(G(i, j), In(i));
            if (Vector3Length(n) < 1e-7f) n = out;
            if (Vector3DotProduct(n, out) < 0) n = Vector3Negate(n);
            nr[(size_t)i * cols + j] = Vector3Normalize(n);
        }
    auto Emit = [&](int ia, int ja, int ib, int jb, int ic, int jc, int row) {
        Vector3 a = G(ia, ja), b = G(ib, jb), c = G(ic, jc);
        Vector3 fn = Vector3CrossProduct(Vector3Subtract(b, a), Vector3Subtract(c, a));
        if (Vector3Length(fn) < 1e-10f) return;
        Vector3 cen = Vector3Scale(Vector3Add(Vector3Add(a, b), c), 1.0f / 3);
        Vector3 mid = Vector3Scale(Vector3Add(In(row), In(row + 1)), 0.5f);
        if (Vector3DotProduct(fn, Vector3Subtract(cen, mid)) < 0) { std::swap(ib, ic); std::swap(jb, jc); }
        PushV(m, G(ia, ja), nr[(size_t)ia * cols + ((ja % cols) + cols) % cols], 0, 0, C(ia, ja));
        PushV(m, G(ib, jb), nr[(size_t)ib * cols + ((jb % cols) + cols) % cols], 0, 0, C(ib, jb));
        PushV(m, G(ic, jc), nr[(size_t)ic * cols + ((jc % cols) + cols) % cols], 0, 0, C(ic, jc));
    };
    for (int i = 0; i < rows; ++i)
        for (int j = 0; j < cols; ++j) { Emit(i, j, i, j + 1, i + 1, j + 1, i); Emit(i, j, i + 1, j + 1, i + 1, j, i); }
}

void Ellipsoid(MB& m, Vector3 c, Vector3 r, Color col, int lat = 10, int lon = 14, Color col2 = BLANK) {
    GridSurf(m, lat, lon,
        [&](int i, int j) { float th = PI * i / lat, ph = 2 * PI * j / lon; return Vector3{ c.x + std::sin(th) * std::cos(ph) * r.x, c.y + std::cos(th) * r.y, c.z + std::sin(th) * std::sin(ph) * r.z }; },
        [&](int i, int) { return col2.a ? Mix(col, col2, (float)i / lat) : col; },
        [&](int) { return c; });
}

// tapered, rounded limb hanging from the joint along -Y; colour runs c0 -> c1 with an optional hard switch at `cut`
void LimbMesh(MB& m, float len, float r0, float r1, Color c0, Color c1, float bulge = 0, float cut = -1, Color c2 = BLANK, float zScale = 1) {
    std::vector<float> ys, rs;
    ys.push_back(r0 * 0.75f); rs.push_back(0);
    ys.push_back(r0 * 0.55f); rs.push_back(r0 * 0.7f);
    for (int k = 0; k <= 8; ++k) {
        float t = k / 8.0f;
        ys.push_back(-len * t);
        rs.push_back((r0 + (r1 - r0) * t) * (1 + bulge * std::sin(PI * t)));
    }
    ys.push_back(-len - r1 * 0.55f); rs.push_back(r1 * 0.7f);
    ys.push_back(-len - r1 * 0.75f); rs.push_back(0);
    int rows = (int)ys.size() - 1;
    GridSurf(m, rows, 12,
        [&](int i, int j) { float a = 2 * PI * j / 12; return Vector3{ std::cos(a) * rs[i], ys[i], std::sin(a) * rs[i] * zScale }; },
        [&](int i, int) {
            float t = std::clamp(-ys[i] / len, 0.0f, 1.0f);
            if (cut >= 0 && t >= cut) return c2;
            return Mix(c0, c1, t);
        },
        [&](int i) { return Vector3{ 0, ys[i], 0 }; });
}

struct Ring { float y, rx, rz; };
void Loft(MB& m, const std::vector<Ring>& rings, const std::function<Color(int, float)>& col, bool capBottom, bool capTop) {
    std::vector<Ring> R;
    if (capBottom) R.push_back({ rings.front().y - 0.02f, 0, 0 });
    R.insert(R.end(), rings.begin(), rings.end());
    if (capTop) R.push_back({ rings.back().y + 0.02f, 0, 0 });
    int off = capBottom ? 1 : 0;
    GridSurf(m, (int)R.size() - 1, 16,
        [&](int i, int j) { float a = 2 * PI * j / 16; return Vector3{ std::cos(a) * R[i].rx, R[i].y, std::sin(a) * R[i].rz }; },
        [&](int i, int j) { return col(std::clamp(i - off, 0, (int)rings.size() - 1), std::cos(2 * PI * j / 16)); },
        [&](int i) { return Vector3{ 0, R[i].y, 0 }; });
}

Matrix Tz(float x, float y, float z) { return MatrixTranslate(x, y, z); }
Matrix Rz(float deg) { return MatrixRotateZ(deg * DEG2RAD); }
Matrix Mul(const Matrix& a, const Matrix& b) { return MatrixMultiply(a, b); }

} // namespace

void Renderer::BuildPlayerModel() {
    pm.assign(PM_COUNT, Model{});
    auto Make = [&](int id, MB& m) { pm[id] = LoadModelFromMesh(m.Build()); };
    { MB m; LimbMesh(m, 0.25f, 0.068f, 0.052f, kPants, Shade(kPants, 0.9f), 0.12f); Make(PM_THIGH, m); }
    { MB m; LimbMesh(m, 0.24f, 0.05f, 0.043f, kPants, kPants, 0.15f, 0.42f, kBoot); Make(PM_SHIN, m); }
    {   MB m;                                                   // boot: rounded foot + folded cuff
        Ellipsoid(m, { 0.035f, -0.025f, 0 }, { 0.1f, 0.05f, 0.052f }, kBoot, 8, 14, Shade(kBoot, 0.7f));
        Ellipsoid(m, { -0.005f, 0.05f, 0 }, { 0.058f, 0.03f, 0.058f }, Shade(kBoot, 1.2f), 6, 12);
        Make(PM_BOOT, m); }
    { MB m; LimbMesh(m, 0.2f, 0.052f, 0.042f, kTunic, Shade(kTunic, 0.92f), 0.1f); Make(PM_UPPER, m); }
    { MB m; LimbMesh(m, 0.19f, 0.042f, 0.034f, kTunic, kTunic, 0.08f, 0.55f, kGlove); Make(PM_FORE, m); }
    {   MB m;
        Ellipsoid(m, { 0.005f, -0.035f, 0 }, { 0.036f, 0.048f, 0.03f }, kGlove, 8, 10);
        Ellipsoid(m, { 0.03f, -0.025f, 0.02f }, { 0.014f, 0.03f, 0.014f }, kGlove, 6, 8);      // thumb
        Make(PM_HAND, m); }
    {   MB m;                                                   // torso: hips -> belt -> tunic -> leather jerkin -> shoulders -> neck
        std::vector<Ring> rings = { { -0.06f, 0.1f, 0.145f }, { 0.0f, 0.097f, 0.142f }, { 0.025f, 0.1f, 0.146f }, { 0.065f, 0.1f, 0.146f },
                                    { 0.1f, 0.09f, 0.132f }, { 0.18f, 0.1f, 0.15f }, { 0.25f, 0.108f, 0.164f }, { 0.31f, 0.1f, 0.174f },
                                    { 0.355f, 0.074f, 0.165f }, { 0.39f, 0.046f, 0.06f }, { 0.45f, 0.041f, 0.048f } };
        Loft(m, rings, [&](int i, float fwd) {
            if (i <= 1) return kPants;
            if (i <= 3) return kBelt;
            if (i >= 9) return kSkin;
            if (i >= 5 && i <= 7 && fwd > 0.2f) return Shade(kVest, 0.9f + 0.15f * (i - 5) / 2.0f);
            return i == 8 ? Shade(kTunic, 1.05f) : kTunic;
        }, true, true);
        Ellipsoid(m, { 0.02f, 0.045f, 0.142f }, { 0.045f, 0.04f, 0.022f }, Shade(kVest, 0.8f), 6, 10);   // pouch
        Ellipsoid(m, { 0.1f, 0.045f, 0.0f }, { 0.01f, 0.022f, 0.03f }, kGold, 5, 8);                      // buckle
        for (int k = 0; k < 3; ++k) Ellipsoid(m, { 0.104f, 0.15f + k * 0.06f, 0 }, { 0.008f, 0.01f, 0.01f }, kGold, 4, 6);   // jerkin clasps
        Make(PM_TORSO, m); }
    {   MB m;                                                   // tunic skirt below the belt
        std::vector<Ring> rings = { { 0.07f, 0.1f, 0.147f }, { 0.0f, 0.112f, 0.155f }, { -0.07f, 0.125f, 0.165f }, { -0.11f, 0.13f, 0.17f } };
        Loft(m, rings, [&](int i, float) { return i == 3 ? Shade(kTunic, 0.7f) : Shade(kTunic, 0.95f); }, false, false);
        Make(PM_SKIRT, m); }
    {   MB m;                                                   // head with jaw taper and simple facial features (front = +x)
        GridSurf(m, 14, 16,
            [&](int i, int j) {
                float th = PI * i / 14, ph = 2 * PI * j / 16;
                float x = std::sin(th) * std::cos(ph), y = std::cos(th), z = std::sin(th) * std::sin(ph);
                float jaw = y < 0 ? 1.0f + 0.25f * y : 1.0f;                   // narrower chin
                return Vector3{ x * 0.092f * (x > 0 ? 1.0f : 1.05f), y * 0.112f, z * 0.083f * jaw };
            },
            [&](int, int) { return kSkin; }, [&](int) { return Vector3{ 0, 0, 0 }; });
        Ellipsoid(m, { 0.09f, -0.008f, 0 }, { 0.022f, 0.03f, 0.016f }, Shade(kSkin, 0.97f), 6, 8);         // nose
        for (float z : { -0.034f, 0.034f }) {
            Ellipsoid(m, { 0.078f, 0.018f, z }, { 0.012f, 0.009f, 0.016f }, { 240, 238, 232, 255 }, 5, 8);  // eye white
            Ellipsoid(m, { 0.087f, 0.018f, z }, { 0.006f, 0.008f, 0.008f }, { 52, 40, 30, 255 }, 5, 8);     // iris
            Ellipsoid(m, { 0.084f, 0.038f, z }, { 0.01f, 0.006f, 0.02f }, Shade(kHair, 0.8f), 4, 6);        // brow
            Ellipsoid(m, { -0.005f, 0.0f, z * 2.45f }, { 0.018f, 0.03f, 0.01f }, Shade(kSkin, 0.95f), 5, 8); // ear
        }
        Ellipsoid(m, { 0.083f, -0.052f, 0 }, { 0.008f, 0.006f, 0.024f }, { 150, 88, 80, 255 }, 4, 8);       // mouth
        Make(PM_HEAD, m); }
    {   MB m;                                                   // tousled hair cap, longer at the back
        GridSurf(m, 10, 18,
            [&](int i, int j) {
                float ph = 2 * PI * j / 18, back = std::max(0.0f, -std::cos(ph));
                float thMax = PI * (0.42f + 0.33f * back);
                float th = thMax * i / 10;
                float jit = 1.0f + 0.07f * H(i, j, 900) * (i > 2 ? 1 : 0);
                return Vector3{ std::sin(th) * std::cos(ph) * 0.1f * jit, std::cos(th) * 0.123f * jit + 0.008f, std::sin(th) * std::sin(ph) * 0.093f * jit };
            },
            [&](int i, int j) { return Shade(kHair, 0.85f + 0.3f * H(i, j, 901)); }, [&](int) { return Vector3{ 0, 0.01f, 0 }; });
        for (int k = 0; k < 7; ++k) {                                       // fringe locks
            float a = -0.9f + 0.3f * k;
            Ellipsoid(m, { 0.075f * std::cos(a * 0.4f), 0.07f, 0.075f * std::sin(a) }, { 0.025f, 0.035f, 0.02f }, Shade(kHair, 0.9f + 0.2f * H(k, 902)), 5, 7);
        }
        Make(PM_HAIR, m); }
    {   MB m;                                                   // longsword along -Y from the grip
        Ellipsoid(m, { 0, 0.055f, 0 }, { 0.022f, 0.022f, 0.022f }, kGold, 6, 10);
        LimbMesh(m, 0.13f, 0.017f, 0.017f, { 70, 46, 30, 255 }, { 50, 34, 22, 255 });
        Ellipsoid(m, { 0, -0.14f, 0 }, { 0.022f, 0.018f, 0.105f }, kGold, 6, 12);
        GridSurf(m, 7, 4,
            [&](int i, int j) {
                float t = i / 7.0f, y = -0.15f - 0.68f * t;
                float w = (i == 7 ? 0.0f : 0.03f * (1 - 0.35f * t)), th = (i == 7 ? 0.0f : 0.009f);
                if (i == 6) { w *= 0.55f; th *= 0.7f; }
                const float ax[4] = { th, 0, -th, 0 }, az[4] = { 0, w, 0, -w };
                return Vector3{ ax[j], y, az[j] };
            },
            [&](int i, int) { return Shade(kSteel, 1.05f - 0.12f * i / 7.0f); }, [&](int i) { return Vector3{ 0, -0.15f - 0.68f * i / 7.0f, 0 }; });
        Make(PM_SWORD, m); }
    {   MB m;                                                   // recurve bow (vertical, bulging forward) + string
        std::vector<Vector3> pts; std::vector<float> rad;
        for (int k = 0; k <= 12; ++k) {
            float y = -0.42f + 0.84f * k / 12, t = std::fabs(y) / 0.42f;
            pts.push_back({ 0.09f * (1 - t * t) - 0.03f * t * t * t * 3, y, 0 });
            rad.push_back(0.016f - 0.009f * t);
        }
        Tube(m, pts, rad, 6, { 120, 82, 46, 255 }, 0.0f);
        Make(PM_BOW, m); }
    {   MB m;                                                   // quiver with arrows
        LimbMesh(m, 0.3f, 0.045f, 0.04f, { 96, 64, 40, 255 }, { 80, 52, 34, 255 });
        for (int k = 0; k < 4; ++k) {
            float zx = (k - 1.5f) * 0.018f;
            Tube(m, { { zx, 0.0f, zx * 0.5f }, { zx, 0.1f, zx * 0.5f } }, { 0.005f, 0.005f }, 4, { 170, 140, 100, 255 }, 0.0f);
            Ellipsoid(m, { zx, 0.1f, zx * 0.5f }, { 0.006f, 0.03f, 0.016f }, k % 2 ? Color{ 236, 236, 226, 255 } : Color{ 180, 40, 40, 255 }, 4, 6);
        }
        Make(PM_QUIVER, m); }
    {   MB m;                                                   // arrow along +x: nock at 0, broadhead tip at 0.74
        Tube(m, { { 0.0f, 0, 0 }, { 0.66f, 0, 0 } }, { 0.008f, 0.008f }, 6, { 176, 136, 88, 255 }, 0.0f);
        GridSurf(m, 4, 4,
            [&](int i, int j) {
                float tt = i / 4.0f, x = 0.64f + 0.1f * tt, w = (i == 4 ? 0.0f : 0.026f * (1 - tt * 0.85f)), th = (i == 4 ? 0.0f : 0.006f);
                const float ay[4] = { th, 0, -th, 0 }, az[4] = { 0, w, 0, -w };
                return Vector3{ x, ay[j], az[j] };
            },
            [&](int, int) { return Color{ 205, 210, 220, 255 }; }, [&](int i) { return Vector3{ 0.64f + 0.1f * i / 4.0f, 0, 0 }; });
        Ellipsoid(m, { 0.075f, 0.016f, 0 }, { 0.055f, 0.016f, 0.0025f }, { 196, 40, 40, 255 }, 4, 8);     // fletching
        Ellipsoid(m, { 0.075f, -0.016f, 0 }, { 0.055f, 0.016f, 0.0025f }, { 196, 40, 40, 255 }, 4, 8);
        Ellipsoid(m, { 0.075f, 0, 0.016f }, { 0.055f, 0.0025f, 0.016f }, { 236, 232, 220, 255 }, 4, 8);
        Ellipsoid(m, { 0.075f, 0, -0.016f }, { 0.055f, 0.0025f, 0.016f }, { 236, 232, 220, 255 }, 4, 8);
        Make(PM_ARROW, m); }

    // cape: dynamic strip simulated with verlet (8 points), mesh updated every frame
    const int N = 8, CC = 5, verts = (N - 1) * (CC - 1) * 6;
    Mesh cm{};
    cm.vertexCount = verts;
    cm.triangleCount = verts / 3;
    cm.vertices = (float*)MemAlloc(verts * 3 * sizeof(float));
    cm.normals = (float*)MemAlloc(verts * 3 * sizeof(float));
    cm.colors = (unsigned char*)MemAlloc(verts * 4);
    for (int i = 0; i < N - 1; ++i)
        for (int j = 0; j < CC - 1; ++j)
            for (int k = 0; k < 6; ++k) {
                const int rowOf[6] = { 0, 0, 1, 0, 1, 1 };
                float t = (float)(i + rowOf[k]) / (N - 1);
                Color c = Shade({ 150, 30, 38, 255 }, (1.0f - 0.35f * t) * (j == 0 || j == CC - 2 ? 0.9f : 1.0f));
                unsigned char* p = cm.colors + ((i * (CC - 1) + j) * 6 + k) * 4;
                p[0] = c.r; p[1] = c.g; p[2] = c.b; p[3] = 255;
            }
    UploadMesh(&cm, true);
    capeModel = LoadModelFromMesh(cm);
    capeP.clear();
}

void Renderer::UpdateCape(const Game& g) {
    const Player& p = g.pl;
    const int N = 8;
    const float seg = 0.085f;
    Vector3 feet = W(p.box.x + p.box.w / 2, p.box.y + p.box.h);
    Matrix yawM = MatrixRotateY(playerYaw * DEG2RAD);
    Vector3 fwd = Vector3Transform({ 1, 0, 0 }, yawM), side = Vector3Transform({ 0, 0, 1 }, yawM);
    Vector3 anchor = Vector3Add(feet, Vector3Transform({ -0.105f, 0.9f, 0 }, yawM));
    bool reset = capeP.size() != (size_t)N || Vector3Distance(capeP[0], anchor) > 1.5f || frameDt <= 0;
    if (reset) {
        capeP.assign(N, anchor); capePrev.assign(N, anchor);
        for (int i = 0; i < N; ++i) { capeP[i] = Vector3Add(anchor, Vector3Add(Vector3Scale(fwd, -0.03f * i), { 0, -seg * i, 0 })); capePrev[i] = capeP[i]; }
    } else {
        float dt = std::min(frameDt, 1.0f / 30);
        capeP[0] = anchor; capePrev[0] = anchor;
        for (int i = 1; i < N; ++i) {
            Vector3 v = Vector3Scale(Vector3Subtract(capeP[i], capePrev[i]), 0.93f);
            capePrev[i] = capeP[i];
            float flutter = std::sin(g.time * 9 + i) * 0.25f;
            capeP[i] = Vector3Add(capeP[i], Vector3Add(v, Vector3Scale(Vector3Add({ 0, -11.0f, 0 }, Vector3Scale(side, flutter)), dt * dt)));
        }
        for (int it = 0; it < 6; ++it) {
            for (int i = 1; i < N; ++i) {
                Vector3 d = Vector3Subtract(capeP[i], capeP[i - 1]);
                float l = std::max(Vector3Length(d), 1e-5f);
                Vector3 corr = Vector3Scale(d, (l - seg) / l);
                if (i == 1) capeP[i] = Vector3Subtract(capeP[i], corr);
                else { capeP[i] = Vector3Subtract(capeP[i], Vector3Scale(corr, 0.5f)); capeP[i - 1] = Vector3Add(capeP[i - 1], Vector3Scale(corr, 0.5f)); }
            }
            for (int i = 1; i < N; ++i) {                                     // stay behind the body
                Vector3 rel = Vector3Subtract(capeP[i], anchor);
                float df = Vector3DotProduct(rel, fwd) + 0.025f;
                if (df > 0) capeP[i] = Vector3Subtract(capeP[i], Vector3Scale(fwd, df));
                float ds = Vector3DotProduct(rel, side);                      // keep it flat-ish behind the back
                capeP[i] = Vector3Subtract(capeP[i], Vector3Scale(side, ds * 0.3f));
                if (capeP[i].y > anchor.y + 0.04f) capeP[i].y = anchor.y + 0.04f;   // never flip up over the head
            }
            capeP[0] = anchor;
        }
    }
    Mesh& cm = capeModel.meshes[0];
    const int CC = 5;
    auto Pt = [&](int i, int j) {                                     // cape cross-section wraps around the back
        float w = 0.13f + 0.07f * i / (N - 1), th = (-1.0f + 2.0f * j / (CC - 1)) * 1.35f;
        return Vector3Add(capeP[i], Vector3Add(Vector3Scale(side, std::sin(th) * w), Vector3Scale(fwd, -std::cos(th) * w * 0.45f + w * 0.25f)));
    };
    for (int i = 0; i < N - 1; ++i)
        for (int j = 0; j < CC - 1; ++j) {
            Vector3 a0 = Pt(i, j), b0 = Pt(i, j + 1), a1 = Pt(i + 1, j), b1 = Pt(i + 1, j + 1);
            Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(b0, a0), Vector3Subtract(a1, a0)));
            const Vector3 v[6] = { a0, b0, b1, a0, b1, a1 };
            for (int k = 0; k < 6; ++k) {
                float* pv = cm.vertices + ((i * (CC - 1) + j) * 6 + k) * 3;
                float* pn = cm.normals + ((i * (CC - 1) + j) * 6 + k) * 3;
                pv[0] = v[k].x; pv[1] = v[k].y; pv[2] = v[k].z;
                pn[0] = n.x; pn[1] = n.y; pn[2] = n.z;
            }
        }
    UpdateMeshBuffer(cm, 0, cm.vertices, cm.vertexCount * 3 * sizeof(float), 0);
    UpdateMeshBuffer(cm, 2, cm.normals, cm.vertexCount * 3 * sizeof(float), 0);
}

void Renderer::DrawPlayerHD(const Game& g) {
    const Player& p = g.pl;
    const bool hurt = p.hurtFlash > 0;
    const Color tint = hurt ? Color{ 255, 130, 130, 255 } : WHITE;
    Vector3 feet = W(p.box.x + p.box.w / 2, p.box.y + p.box.h);
    float yawTarget = p.facing > 0 ? -20.0f : 200.0f;
    if (!shadowPass) playerYaw += (yawTarget - playerYaw) * std::min(1.0f, frameDt * 14);

    // ---------------- pose
    const bool moving = p.onGround && std::fabs(p.vel.x) > 20;
    const bool attacking = p.attackT > 0, bow = !attacking && p.bowAnim > 0, rolling = p.rollT > 0;
    const float bt = BOW_ANIM - p.bowAnim;                       // seconds since the shot began
    float pull = 0, bowK = 0;
    const float ph = runPhase, t = g.time;
    float hipY = 0.55f, lean = 0, twist = 0, headTilt = 0;
    float thigh[2] = { 3, -3 }, knee[2] = { 6, 6 };              // [0] = front (camera-side) leg
    float arm[2] = { -6, 8 }, elbow[2] = { 14, 35 };             // [0] = back/bow arm, [1] = sword arm
    float bladeRel = 55;
    hipY += std::sin(t * 2.2f) * 0.005f;
    if (moving) {
        hipY = 0.53f + std::fabs(std::sin(ph)) * 0.035f;
        lean = 9;
        for (int l = 0; l < 2; ++l) {
            float a = ph + l * PI;
            thigh[l] = 38 * std::sin(a);
            knee[l] = 10 + 62 * std::max(0.0f, -std::sin(a + 0.5f));
        }
        arm[0] = -32 * std::sin(ph); elbow[0] = 25 + 18 * std::max(0.0f, std::sin(ph));
        arm[1] = 14 + 16 * std::sin(ph); elbow[1] = 40;
        headTilt = -3;
    } else if (!p.onGround) {
        bool up = p.vel.y < 0;
        thigh[0] = up ? 52 : 26; knee[0] = up ? 82 : 30;
        thigh[1] = up ? -16 : -6; knee[1] = up ? 38 : 16;
        arm[0] = up ? -55 : -35; elbow[0] = 30; arm[1] = up ? 40 : 25; elbow[1] = 45;
        lean = up ? 5 : 0;
    }
    if (attacking) {
        float dur = p.combo == 3 ? 0.36f : 0.28f, pr = std::clamp(1.0f - p.attackT / dur, 0.0f, 1.0f);
        float e = 1.0f - std::pow(1.0f - std::min(1.0f, pr * 1.7f), 3.0f);
        float from = p.combo == 2 ? 30.0f : 210.0f, to = p.combo == 2 ? 200.0f : 30.0f;
        arm[1] = from + (to - from) * e; elbow[1] = 8; bladeRel = 0;
        arm[0] = -35; elbow[0] = 45;
        twist = (p.combo == 2 ? -1.0f : 1.0f) * (18 - 36 * e);
        lean = 6 + 8 * e * (p.combo == 3 ? 1.5f : 1.0f);
        if (p.onGround) { thigh[0] = 22; knee[0] = 25; thigh[1] = -22; knee[1] = 12; hipY -= 0.03f; }
    } else if (bow) {
        // raise the bow, draw the string to the cheek, release, follow through, then lower back to the pose underneath
        auto Smooth = [](float a, float b, float x) { float u = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return u * u * (3 - 2 * u); };
        float raise = Smooth(0.0f, 0.07f, bt), lower = Smooth(0.3f, 0.5f, bt);
        bowK = raise * (1 - lower);
        pull = bt < BOW_DRAW ? Smooth(0.03f, BOW_DRAW, bt) : 0.0f;
        float follow = bt >= BOW_DRAW ? Smooth(BOW_DRAW, BOW_DRAW + 0.07f, bt) : 0.0f;
        float recoil = bt >= BOW_DRAW ? std::exp(-(bt - BOW_DRAW) * 22) : 0.0f;
        float bowArm = 88 + 7 * recoil, drawArm = 82 - 12 * follow;
        float drawElbow = bt < BOW_DRAW ? 22 + 104 * pull : 126 + 18 * follow;
        const float aimDeg = p.aimAng * RAD2DEG * 0.9f;            // tilt both arms toward the auto-aim angle
        arm[0] += (bowArm + aimDeg - arm[0]) * bowK; elbow[0] += (2 - elbow[0]) * bowK;
        arm[1] += (drawArm + aimDeg - arm[1]) * bowK; elbow[1] += (drawElbow - elbow[1]) * bowK;
        bladeRel = 172 - (arm[1] + elbow[1]);                  // sword hangs down from the drawing hand
        twist = -12 * bowK * (0.5f + 0.5f * pull); lean -= 4 * pull; headTilt = 2 * bowK;
    }
    if (!attacking && !bow && !rolling && p.castT > 0) {      // spell cast: off-hand thrust (fire, lightning), both arms flung (frost), palm to the ground (roots)
        const float dur = p.castSpell == SP_FROST ? 0.5f : 0.3f;
        float pr = 1.0f - p.castT / dur, kk = std::sin(std::min(1.0f, pr * 1.6f) * PI * 0.5f) * (pr > 0.7f ? 1 - (pr - 0.7f) / 0.3f : 1.0f);
        float ta0 = 85, te0 = 4, ta1 = arm[1], te1 = elbow[1];
        if (p.castSpell == SP_FROST) {                        // both hands up gathering frost, then slam down into the ground
            auto Sm = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3 - 2 * x); };
            float up = Sm(pr / 0.3f), slam = Sm((pr - 0.44f) / 0.14f), back = Sm((pr - 0.8f) / 0.2f);
            kk = up * (1 - back);
            ta0 = ta1 = 168 - 120 * slam; te0 = te1 = 18 - 10 * slam;
            hipY -= 0.1f * slam * (1 - back);
            if (slam > 0) { thigh[0] = 45 * slam; knee[0] = 80 * slam; thigh[1] = -20 * slam; knee[1] = 40 * slam; }
            lean += -6 * up * (1 - slam) + 14 * slam;
        }
        else if (p.castSpell == SP_ROOT) { ta0 = 45; te0 = 8; hipY -= 0.06f * kk; thigh[0] = 30; knee[0] = 55; }
        arm[0] += (ta0 - arm[0]) * kk; elbow[0] += (te0 - elbow[0]) * kk;
        arm[1] += (ta1 - arm[1]) * kk; elbow[1] += (te1 - elbow[1]) * kk;
        lean += 5 * kk; twist = -10 * kk;
    }
    if (rolling) {
        thigh[0] = thigh[1] = 100; knee[0] = knee[1] = 130;
        arm[0] = arm[1] = 80; elbow[0] = elbow[1] = 110;
        hipY = 0.45f;
    }
    if (p.sprinting && moving) { lean += 9; arm[0] *= 1.3f; arm[1] = 30 + 30 * std::sin(ph); }   // sprint: lean in, pump the arms
    if (p.exhaustT > 0 && !rolling) { lean += 14; headTilt += 12; arm[0] = -8; arm[1] = 12; elbow[0] = elbow[1] = 25; hipY -= 0.03f * (0.5f + 0.5f * std::sin(t * 9)); }   // panting
    if (p.hanging) {                                           // hanging from a ledge: arms up, legs dangling and swaying
        arm[0] = arm[1] = 174; elbow[0] = elbow[1] = 6;
        thigh[0] = 10 + 8 * std::sin(t * 2.2f); thigh[1] = -4 + 6 * std::sin(t * 2.2f + 1); knee[0] = 18; knee[1] = 26;
        lean = 0; headTilt = -10; twist = 0; hipY = 0.55f;
    } else if (p.pullT > 0) {                                  // pulling up: knee up, pushing down with both arms
        float k = p.pullT / 0.22f;
        thigh[0] = 70 * k; knee[0] = 100 * k; thigh[1] = 20 * k; knee[1] = 40 * k;
        arm[0] = arm[1] = 40 + 60 * k; elbow[0] = elbow[1] = 30; lean += 18 * k; hipY -= 0.08f * k;
    }
    if (hurt) { lean = -14; arm[0] = -40; arm[1] = -20; headTilt = 10; }

    // ---------------- frames
    Matrix root = Mul(MatrixRotateY(playerYaw * DEG2RAD), Tz(feet.x, feet.y, feet.z));
    if (rolling) {
        float pr = 1.0f - p.rollT / 0.30f;
        Matrix spin = Mul(Mul(Tz(0, -0.42f, 0), MatrixRotateZ(-pr * 2 * PI)), Tz(0, 0.38f, 0));
        root = Mul(spin, root);
    }
    auto P = [&](int id, const Matrix& m, float em = 0) { Part(pm[id], m, tint, em); };
    const float Lt = 0.25f, Ls = 0.24f, Lu = 0.2f, Lf = 0.19f;
    Matrix hips = Mul(Tz(0, hipY, 0), root);
    for (int l = 0; l < 2; ++l) {                                    // legs: hip -> knee -> ankle
        float z = l == 0 ? 0.085f : -0.085f;
        float a = thigh[l], s = thigh[l] - knee[l];
        Vector3 kneeP = { std::sin(a * DEG2RAD) * Lt, -std::cos(a * DEG2RAD) * Lt, z };
        Vector3 ankle = { kneeP.x + std::sin(s * DEG2RAD) * Ls, kneeP.y - std::cos(s * DEG2RAD) * Ls, z };
        P(PM_THIGH, Mul(Mul(Rz(a), Tz(0, 0, z)), hips));
        P(PM_SHIN, Mul(Mul(Rz(s), Tz(kneeP.x, kneeP.y, z)), hips));
        float footA = rolling ? s : -s * 0.55f + (moving ? 6 * std::sin(ph + l * PI) : 0);
        P(PM_BOOT, Mul(Mul(Rz(footA), Tz(ankle.x, ankle.y, z)), hips));
    }
    Matrix torso = Mul(Mul(Mul(MatrixRotateY(twist * DEG2RAD), Rz(-lean)), Tz(0, hipY, 0)), root);
    P(PM_TORSO, torso);
    P(PM_SKIRT, Mul(Tz(0, 0, 0), Mul(Rz(-lean * 0.3f), hips)));
    Matrix head = Mul(Mul(Rz(headTilt + lean * 0.4f), Tz(0.005f, 0.56f, 0)), torso);
    P(PM_HEAD, head);
    P(PM_HAIR, head);
    P(PM_QUIVER, Mul(Mul(Rz(-28), Tz(-0.12f, 0.36f, -0.05f)), torso));
    Vector3 bowGrip{}, drawGrip{};
    for (int s = 0; s < 2; ++s) {                                    // arms: shoulder -> elbow -> wrist
        float z = s == 1 ? 0.19f : -0.19f;
        float a = arm[s], f = arm[s] + elbow[s];
        Vector3 sh = { 0, 0.325f, z };
        Vector3 el = { sh.x + std::sin(a * DEG2RAD) * Lu, sh.y - std::cos(a * DEG2RAD) * Lu, z };
        Vector3 wr = { el.x + std::sin(f * DEG2RAD) * Lf, el.y - std::cos(f * DEG2RAD) * Lf, z };
        P(PM_UPPER, Mul(Mul(Rz(a), Tz(sh.x, sh.y, z)), torso));
        P(PM_FORE, Mul(Mul(Rz(f), Tz(el.x, el.y, z)), torso));
        P(PM_HAND, Mul(Mul(Rz(f), Tz(wr.x, wr.y, z)), torso));
        Vector3 grip = { wr.x + std::sin(f * DEG2RAD) * 0.035f, wr.y - std::cos(f * DEG2RAD) * 0.035f, z + (s ? 0.015f : -0.015f) };
        if (s == 1) {
            if (bowK > 0.3f) P(PM_SWORD, Mul(Mul(Rz(-24), Tz(-0.06f, 0.06f, 0.175f)), torso));    // sword at the hip while shooting
            else P(PM_SWORD, Mul(Mul(Rz(f + bladeRel), Tz(grip.x, grip.y, grip.z)), torso), attacking && !hurt ? 1.15f : 0);
        }
        if (s == 0) bowGrip = grip; else drawGrip = grip;
    }
    // bow: limbs flex with the draw; string runs to the drawing hand, then twangs after release; nocked arrow while drawing
    if (bow && bowK > 0.05f) {
        const float bend = 1.0f + 0.75f * pull;
        Matrix bm = Mul(Mul(MatrixScale(bend, 1, 1), Tz(bowGrip.x + 0.02f, bowGrip.y, bowGrip.z)), torso);
        P(PM_BOW, bm);
        Vector3 tipA = Vector3Transform({ -0.09f, 0.42f, 0 }, bm), tipB = Vector3Transform({ -0.09f, -0.42f, 0 }, bm);
        Vector3 hand = Vector3Transform(drawGrip, torso);
        Vector3 mid = Vector3Lerp(tipA, tipB, 0.5f);
        if (bt < BOW_DRAW && pull > 0.02f) mid = hand;
        else if (bt >= BOW_DRAW) {
            float rt = bt - BOW_DRAW;
            Vector3 fwd = Vector3Normalize(Vector3Subtract(Vector3Transform({ 1, 0, 0 }, bm), Vector3Transform({ 0, 0, 0 }, bm)));
            mid = Vector3Add(mid, Vector3Scale(fwd, std::sin(rt * 95) * 0.035f * std::exp(-rt * 14)));
        }
        auto Seg = [&](Vector3 a, Vector3 b2, float th, Color c) {
            Vector3 d = Vector3Subtract(b2, a);
            float len = Vector3Length(d);
            if (len < 1e-4f) return;
            Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 1, 0, 0 }, Vector3Scale(d, 1 / len)));
            Part(cube, Mul(Mul(Mul(MatrixScale(len, th, th), Tz(len / 2, 0, 0)), rot), Tz(a.x, a.y, a.z)), c);
        };
        Seg(tipA, mid, 0.006f, { 232, 228, 214, 255 });
        Seg(tipB, mid, 0.006f, { 232, 228, 214, 255 });
        if (bt < BOW_DRAW) {                                       // nocked arrow: from the string hand through the bow grip
            Vector3 gripW = Vector3Transform({ 0, 0, 0 }, bm);
            Vector3 dir = Vector3Normalize(Vector3Subtract(gripW, hand));
            Matrix rot = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 1, 0, 0 }, dir));
            P(PM_ARROW, Mul(rot, Tz(hand.x, hand.y, hand.z)));
        }
    }
    // cloth cape (simulated in world space)
    rlDisableBackfaceCulling();
    Part(capeModel, MatrixIdentity(), tint);
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();

    // slash trail for the FX pass
    if (!shadowPass && attacking) {
        float dur = p.combo == 3 ? 0.36f : 0.28f, pr = 1.0f - p.attackT / dur;
        if (pr > 0.1f && pr < 0.75f) {
            float from = p.combo == 2 ? 30.0f : 210.0f, r = p.combo == 3 ? 1.3f : 1.1f;
            const int steps = 10;
            for (int i = 0; i < steps; ++i) {
                float a0 = (from + (arm[1] - from) * i / steps) * DEG2RAD, a1 = (from + (arm[1] - from) * (i + 1) / steps) * DEG2RAD;
                auto At = [&](float a, float rr) { return Vector3Transform({ std::sin(a) * rr, 0.325f - std::cos(a) * rr, 0.22f }, torso); };
                unsigned char al = (unsigned char)(40 + 170 * i / steps);
                Color c{ 170, 210, 255, al };
                Vector3 i0 = At(a0, 0.45f), o0 = At(a0, r), o1 = At(a1, r), i1 = At(a1, 0.45f);
                trails.push_back({ i0, o0, o1, c }); trails.push_back({ i0, o1, o0, c });
                trails.push_back({ i0, o1, i1, c }); trails.push_back({ i0, i1, o1, c });
            }
        }
    }
}

// ======================================================================== detailed 3D wolves
namespace {
enum WMI { WM_BODY, WM_HEAD, WM_JAW, WM_EAR, WM_FUPPER, WM_FLOWER, WM_BUPPER, WM_BLOWER, WM_PAW, WM_TAIL, WM_SPIKES, WM_RUFF, WM_COUNT };
// fur pattern in near-white (tinted per form at draw time): darker back, pale belly
Color Fur(float up) { return Mix(Color{ 238, 232, 220, 255 }, Color{ 140, 136, 132, 255 }, std::clamp(up * 0.8f + 0.45f, 0.0f, 1.0f)); }

void AlongX(MB& m, const std::vector<Vector4>& rings /* x, cy, ry, rz */, float jitter, int seed) {
    int rows = (int)rings.size() - 1;
    GridSurf(m, rows, 16,
        [&](int i, int j) {
            float a = 2 * PI * j / 16;
            float jt = (i > 0 && i < rows) ? 1.0f + jitter * (H(i, j, seed) - 0.5f) : 1.0f;     // shaggy silhouette
            return Vector3{ rings[i].x, rings[i].y + std::cos(a) * rings[i].z * jt, std::sin(a) * rings[i].w * jt };
        },
        [&](int, int j) { return Fur(std::cos(2 * PI * j / 16)); },
        [&](int i) { return Vector3{ rings[i].x, rings[i].y, 0 }; });
}
// limb along -Y with fur colouring (darker outside)
void FurLimb(MB& m, float len, float r0, float r1, float bulge) {
    LimbMesh(m, len, r0, r1, Color{ 170, 165, 158, 255 }, Color{ 205, 198, 188, 255 }, bulge);
}
} // namespace

void Renderer::BuildWolfModel() {
    wm.assign(WM_COUNT, Model{});
    auto Make = [&](int id, MB& m) { wm[id] = LoadModelFromMesh(m.Build()); };
    { MB m; AlongX(m, { { -0.44f, 0.48f, 0, 0 }, { -0.41f, 0.48f, 0.08f, 0.075f }, { -0.33f, 0.485f, 0.13f, 0.115f }, { -0.18f, 0.5f, 0.11f, 0.1f },
                        { -0.02f, 0.49f, 0.13f, 0.12f }, { 0.14f, 0.47f, 0.17f, 0.135f }, { 0.26f, 0.5f, 0.155f, 0.125f }, { 0.35f, 0.57f, 0.1f, 0.085f },
                        { 0.42f, 0.62f, 0.075f, 0.07f }, { 0.45f, 0.63f, 0, 0 } }, 0.12f, 1001);
      Make(WM_BODY, m); }
    {   MB m;                                                       // skull + tapered muzzle + nose
        Ellipsoid(m, { 0, 0, 0 }, { 0.1f, 0.085f, 0.08f }, Fur(0.6f), 10, 14, Fur(-0.4f));
        GridSurf(m, 6, 12,
            [&](int i, int j) {
                float t = i / 6.0f, a = 2 * PI * j / 12;
                float r = (0.055f - 0.025f * t) * (i == 6 ? 0.4f : 1.0f);
                return Vector3{ 0.05f + 0.16f * t, -0.025f - 0.02f * t + std::cos(a) * r * 0.8f, std::sin(a) * r };
            },
            [&](int, int j) { return Fur(std::cos(2 * PI * j / 12)); }, [&](int i) { return Vector3{ 0.05f + 0.16f * i / 6.0f, -0.025f - 0.02f * i / 6.0f, 0 }; });
        Ellipsoid(m, { 0.215f, -0.03f, 0 }, { 0.022f, 0.018f, 0.022f }, { 30, 26, 26, 255 }, 6, 8);
        for (float z : { -0.07f, 0.07f }) Ellipsoid(m, { -0.02f, -0.045f, z }, { 0.06f, 0.05f, 0.03f }, Fur(-0.2f), 6, 8);   // cheek ruff
        Make(WM_HEAD, m); }
    {   MB m;                                                       // lower jaw with teeth
        GridSurf(m, 5, 10,
            [&](int i, int j) {
                float t = i / 5.0f, a = 2 * PI * j / 10, r = (0.035f - 0.015f * t) * (i == 5 ? 0.3f : 1.0f);
                return Vector3{ 0.03f + 0.15f * t, std::cos(a) * r * 0.5f, std::sin(a) * r };
            },
            [&](int, int) { return Fur(-0.6f); }, [&](int i) { return Vector3{ 0.03f + 0.15f * i / 5.0f, 0, 0 }; });
        for (int k = 0; k < 3; ++k) Ellipsoid(m, { 0.09f + k * 0.035f, 0.02f, 0 }, { 0.006f, 0.014f, 0.03f }, { 236, 230, 214, 255 }, 3, 6);
        Make(WM_JAW, m); }
    {   MB m; LimbMesh(m, 0.09f, 0.032f, 0.004f, Fur(0.8f), Fur(1.0f), 0, -1, BLANK, 0.45f); Make(WM_EAR, m); }
    { MB m; FurLimb(m, 0.2f, 0.05f, 0.034f, 0.25f); Make(WM_FUPPER, m); }
    { MB m; FurLimb(m, 0.2f, 0.03f, 0.024f, 0.05f); Make(WM_FLOWER, m); }
    { MB m; FurLimb(m, 0.19f, 0.07f, 0.04f, 0.3f); Make(WM_BUPPER, m); }
    { MB m; FurLimb(m, 0.24f, 0.032f, 0.022f, 0.1f); Make(WM_BLOWER, m); }
    {   MB m; Ellipsoid(m, { 0.025f, -0.012f, 0 }, { 0.045f, 0.022f, 0.035f }, Fur(0.2f), 6, 10);
        for (float z : { -0.02f, 0.0f, 0.02f }) Ellipsoid(m, { 0.07f, -0.02f, z }, { 0.006f, 0.006f, 0.005f }, { 40, 34, 30, 255 }, 3, 5);   // claws
        Make(WM_PAW, m); }
    {   MB m;                                                       // bushy tail with a dark tip, sways in the wind (vertex alpha)
        LimbMesh(m, 0.38f, 0.035f, 0.025f, Fur(0.5f), Shade(Fur(1.0f), 0.55f), 0.9f);
        for (size_t i = 3; i < m.c.size(); i += 4) m.c[i] = (unsigned char)std::clamp(255 + m.p[(i / 4) * 3 + 1] * 900, 120.0f, 255.0f);
        Make(WM_TAIL, m); }
    {   MB m;                                                       // spine spikes for evolved/corrupted forms
        for (int k = 0; k < 7; ++k) {
            float x = 0.3f - k * 0.1f, y = 0.595f + 0.05f * std::max(0.0f, x), s = 1.0f - std::fabs(k - 2.5f) * 0.12f;
            GridSurf(m, 4, 6,
                [&](int i, int j) { float t = i / 4.0f, a = 2 * PI * j / 6, r = 0.022f * s * (1 - t); return Vector3{ x - 0.03f * t + std::cos(a) * r, y + 0.11f * s * t, std::sin(a) * r }; },
                [&](int i, int) { return Mix(Color{ 200, 200, 210, 255 }, WHITE, i / 4.0f); }, [&](int i) { return Vector3{ x - 0.03f * i / 4.0f, y + 0.11f * s * i / 4.0f, 0 }; });
        }
        Make(WM_SPIKES, m); }
    {   MB m;                                                       // shaggy neck ruff
        for (int k = 0; k < 9; ++k) {
            float a = -1.3f + 2.6f * k / 8;
            Ellipsoid(m, { 0.33f - 0.03f * std::fabs(a), 0.55f + 0.06f * std::cos(a), 0.09f * std::sin(a) }, { 0.06f, 0.07f, 0.035f }, Fur(std::cos(a) * 0.6f), 5, 8);
        }
        Make(WM_RUFF, m); }
}

void Renderer::DrawWolfHD(const Game& g, const Enemy& e) {
    static const Color tintF[3] = { { 178, 168, 156, 255 }, { 112, 100, 128, 255 }, { 62, 50, 92, 255 } };
    static const Color eyeC[3] = { { 255, 214, 110, 255 }, { 255, 140, 50, 255 }, { 255, 50, 120, 255 } };
    const int f = e.form;
    const bool flash = e.hurtT > 0 || (e.ai == Enemy::Windup && std::fmod(g.time, 0.1f) < 0.05f);
    const Color tint = flash ? Color{ 255, 235, 235, 255 } : tintF[f];
    const float s = e.scale;
    Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    const bool wind = e.ai == Enemy::Windup, lunge = e.ai == Enemy::Lunge;
    float yaw = e.facing > 0 ? -12.0f : 192.0f;
    float pitch = lunge ? 10.0f : 0, crouch = wind ? -0.09f : 0;
    const bool moving = std::fabs(e.vel.x) > 20;
    float ph = g.time * (8 + std::fabs(e.vel.x) * 0.04f) + e.box.x * 0.05f;
    Matrix root = Mul(Mul(Mul(Rz(pitch), MatrixScale(s, s, s)), MatrixRotateY(yaw * DEG2RAD)), Tz(feet.x, feet.y, feet.z));
    auto P = [&](int id, const Matrix& m, Color c, float em = 0) { Part(wm[id], m, c, em); };
    float bob = moving ? std::fabs(std::sin(ph)) * 0.025f : std::sin(g.time * 2 + e.box.x) * 0.006f;
    Matrix body = Mul(Tz(0, crouch + bob, 0), root);
    P(WM_BODY, body, tint);
    P(WM_RUFF, body, tint);
    if (f >= 1) P(WM_SPIKES, body, f == 2 ? Color{ 170, 90, 255, 255 } : Shade(tint, 0.8f), f == 2 && !flash ? 1.2f : 0);
    // legs: shoulder/hip -> elbow/hock -> paw
    for (int i = 0; i < 4; ++i) {
        bool front = i < 2;
        float z = (i % 2) ? 0.075f : -0.075f;
        float a = (i == 0 || i == 3) ? ph : ph + PI;
        float up, lowRel;
        if (front) {
            up = moving ? 32 * std::sin(a) : 4;
            lowRel = -(moving ? 10 + 45 * std::max(0.0f, -std::sin(a + 0.7f)) : 4);
            if (wind) { up = 25; lowRel = -35; }
            if (lunge) { up = 60; lowRel = -10; }
        } else {
            up = moving ? 26 + 30 * std::sin(a) : 24;
            lowRel = -(moving ? 48 + 25 * std::max(0.0f, std::sin(a + 0.5f)) : 44);
            if (wind) { up = 48; lowRel = -78; }
            if (lunge) { up = -20; lowRel = -20; }
        }
        Vector3 j0 = front ? Vector3{ 0.24f, 0.45f, z } : Vector3{ -0.3f, 0.47f, z };
        float L0 = front ? 0.2f : 0.19f, L1 = front ? 0.2f : 0.24f;
        float lo = up + lowRel;
        Vector3 j1 = { j0.x + std::sin(up * DEG2RAD) * L0, j0.y - std::cos(up * DEG2RAD) * L0, z };
        Vector3 j2 = { j1.x + std::sin(lo * DEG2RAD) * L1, j1.y - std::cos(lo * DEG2RAD) * L1, z };
        Color lc = Shade(tint, (i % 2) ? 1.0f : 0.82f);
        P(front ? WM_FUPPER : WM_BUPPER, Mul(Mul(Rz(up), Tz(j0.x, j0.y, z)), body), lc);
        P(front ? WM_FLOWER : WM_BLOWER, Mul(Mul(Rz(lo), Tz(j1.x, j1.y, z)), body), lc);
        P(WM_PAW, Mul(Mul(Rz(moving ? -lo * 0.4f : 0), Tz(j2.x, j2.y, z)), body), lc);
    }
    // head, jaw, ears, eyes
    float headPitch = wind ? -18.0f : lunge ? 8.0f : (moving ? -6.0f : 3 * std::sin(g.time * 1.3f + e.box.x));
    Matrix head = Mul(Mul(Rz(headPitch), Tz(0.5f, 0.66f, 0)), body);
    P(WM_HEAD, head, tint);
    float jawOpen = wind ? 22.0f : lunge ? 32.0f : (moving ? 6.0f : 2.0f);
    P(WM_JAW, Mul(Mul(Rz(-jawOpen), Tz(0.0f, -0.055f, 0)), head), Shade(tint, 1.05f));
    for (float z : { -0.05f, 0.05f }) {
        float flick = std::sin(g.time * 3 + z * 40) * 4;
        P(WM_EAR, Mul(Mul(Mul(Rz(180 - 12 + flick), MatrixRotateX(z > 0 ? 0.25f : -0.25f)), Tz(-0.02f, 0.065f, z)), head), Shade(tint, 0.85f));
        Part(sphere, Mul(MatrixScale(0.026f, 0.022f, 0.022f), Mul(Tz(0.075f, 0.022f, z * 0.95f), head)), eyeC[f], 1.7f);
    }
    float wag = moving ? 18 * std::sin(g.time * 14) : 8 * std::sin(g.time * 4 + e.box.x);
    P(WM_TAIL, Mul(Mul(Mul(Rz(-115 + (wind ? 30 : 0) + (moving ? 15 : 0)), MatrixRotateX(wag * DEG2RAD)), Tz(-0.42f, 0.52f, 0)), body), tint);
    if (!shadowPass) {
        Vector3 c = Vector3Transform({ 0, 0.5f, 0 }, root);
        if (e.elite) glows.push_back({ c, 0.9f * s, { 255, 200, 60, (unsigned char)(50 + 25 * std::sin(g.time * 5)) } });
        if (f == 2) glows.push_back({ c, 0.7f * s, { 160, 60, 255, 40 } });
    }
}

void Renderer::DrawArrows(const Game& g) {
    for (size_t i = 0; i < g.arrows.size(); ++i) {                 // arrows: tip at the gameplay position, spinning in flight
        const Arrow& a = g.arrows[i];
        Vector3 p = W(a.pos.x, a.pos.y, 0.12f);
        float ang = std::atan2(-a.vel.y, a.vel.x);
        float spin = a.stuck ? 0.6f * (float)i : (2.0f - a.life) * 25.0f;
        Matrix m = Mul(Mul(Mul(Tz(-0.74f, 0, 0), MatrixRotateX(spin)), MatrixRotateZ(ang)), Tz(p.x, p.y, p.z));
        Part(pm[PM_ARROW], m, a.stuck && a.life < 1 ? Color{ 255, 255, 255, (unsigned char)(255 * a.life) } : WHITE, (!a.stuck && a.crit) ? 1.3f : 0);
        if (!shadowPass && !a.stuck) {
            Vector3 dir = { std::cos(ang), std::sin(ang), 0 }, up = { -dir.y * 0.02f, dir.x * 0.02f, 0 };
            Vector3 t0 = Vector3Subtract(p, Vector3Scale(dir, 0.7f)), t1 = Vector3Subtract(p, Vector3Scale(dir, 1.6f));
            Color tc = a.crit ? Color{ 255, 210, 90, 70 } : Color{ 220, 230, 255, 45 };
            trails.push_back({ Vector3Add(t0, up), Vector3Subtract(t0, up), t1, tc });
            trails.push_back({ Vector3Subtract(t0, up), Vector3Add(t0, up), t1, tc });
        }
    }
}

// ======================================================================== platforms: branch / treehouse ledge / shelf fungus
namespace {
void Moss(MB& mb, TreeMB& tm, Vector3 a, Vector3 b, float zc, int seed);
// Buttress roots that grow out of the trunk and dive into the soil: they start inside the trunk (no seam), taper to a
// point, follow the terrain under them and stop short of a drop, so none of them hang in the air.
static void Buttresses(TreeMB& tm, Color bark, float tx, float tz, float trunkR, float ground, int n, int seed,
                       const std::function<float(float)>& groundAt) {
    for (int i = 0; i < n; ++i) {
        float a = 6.2832f * (i + 0.35f * H(seed, i, 3)) / n;
        Vector3 d = { std::cos(a), 0, std::sin(a) * 0.85f };
        float reach = trunkR * (2.1f + 0.9f * H(seed, i, 4));
        const float g0 = groundAt(tx);
        for (float r = trunkR * 1.05f; r <= reach; r += 0.1f)       // stop before the ground falls away (step or pit edge)
            if (groundAt(tx + d.x * r) < g0 - 0.25f) { reach = std::max(trunkR * 1.15f, r - 0.15f); break; }
        const float rise = trunkR * (1.6f + 0.8f * H(seed, i, 5)), thick = trunkR * (0.42f + 0.12f * H(seed, i, 6));
        const float wob = (H(seed, i, 7) - 0.5f) * 0.5f;
        std::vector<Vector3> pts; std::vector<float> rad;
        const int K = 8;
        for (int k = 0; k <= K; ++k) {
            float u = (float)k / K;
            float dist = trunkR * 0.3f + (reach - trunkR * 0.3f) * std::pow(u, 0.75f);
            float ang = a + wob * u * u;
            Vector3 dd = { std::cos(ang), 0, std::sin(ang) * 0.85f };
            float x = tx + dd.x * dist;
            float gy = std::min(ground, groundAt(x));
            if (gy < -5) gy = ground;
            float y = gy + rise * std::pow(1.0f - u, 2.2f) - 0.08f - 0.3f * u * u;   // high on the trunk, sinking into the soil at the tip
            pts.push_back({ x, y, tz + dd.z * dist });
            rad.push_back(thick * std::pow(1.0f - u, 1.15f) + 0.025f);
        }
        Tube(tm.bark, pts, rad, 8, bark, 0.0f);
    }
}

void BuildPlatformRun(MB& mb, TreeMB& tm, const Palette& pal, int xa, int xb, float top, float groundA, float groundB, float rowBottom, int seed,
                      std::vector<Vector3>& glowsOut, const std::function<float(float, float)>& groundUnder) {
    (void)rowBottom;
    const float len = (float)(xb - xa), mid = (xa + xb) * 0.5f;
    float ground = std::min(groundA, groundB);
    if (ground < -5) ground = std::max(groundA, groundB);
    if (ground < -5) ground = top - 4;
    const float kind = H(seed, 7);
    const Color bark = Shade(pal.trunk, 1.1f);

    auto Trunk = [&](float tx, float tz, float r, float above) {
        std::vector<Vector3> pts; std::vector<float> rad;
        const float ground = groundUnder(tx, r * 1.3f);              // the ground right under this trunk (ravine floor over a pit)
        float y0 = ground - 0.4f, y1 = top + above;
        for (int i = 0; i <= 6; ++i) {
            float t = i / 6.0f;
            pts.push_back({ tx + std::sin(t * 2.5f + seed) * 0.12f, y0 + (y1 - y0) * t, tz + std::cos(t * 2 + seed) * 0.06f });
            rad.push_back(r * (1.25f - 0.55f * t) * (i == 0 ? 1.2f : 1.0f));
        }
        Vector3 last = pts.back();                                 // carry the trunk up into the crown and taper it to a point
        pts.push_back({ last.x + 0.06f, y1 + 0.75f, tz }); rad.push_back(r * 0.4f);
        pts.push_back({ last.x - 0.04f, y1 + 1.5f, tz - 0.05f }); rad.push_back(r * 0.06f);
        Tube(tm.bark, pts, rad, 10, bark, 0.0f);
        for (int k = 0; k < 3; ++k) {                              // forks spreading into the canopy
            Vector3 a = pts[5], dir = { (k - 1) * 1.0f + (H(seed, k, 31) - 0.5f) * 0.4f, 1.0f, (H(seed, k, 32) - 0.5f) * 0.8f };
            Vector3 m = { a.x + dir.x * 0.6f, a.y + 0.7f, a.z + dir.z * 0.4f }, e = { a.x + dir.x * 1.3f, a.y + 1.5f + 0.3f * H(seed, k, 33), a.z + dir.z * 0.8f };
            Tube(tm.bark, { a, m, e }, { r * 0.38f, r * 0.24f, r * 0.05f }, 7, bark, 0.0f, 200);
            LeafClump(tm.leaf, pal, e, 0.8f, 1.1f, 12, k % 2, e, 1.4f, seed + 10 + k, false);
        }
        LeafClump(tm.leaf, pal, { pts[5].x, pts[5].y + 0.35f, tz + 0.35f }, 1.1f, 1.1f, 14, 0, { pts[5].x, y1 + 0.6f, tz }, 2.0f, seed + 20, false);   // hide the fork
        Buttresses(tm, bark, tx, tz, r * 1.2f, ground, 5, seed, [&](float x) { return groundUnder(x, 0.02f); });
        Vector3 crown = { pts.back().x, y1 + 0.6f, tz };             // canopy over the platform
        LeafClump(tm.leaf, pal, crown, 1.5f, 1.4f, 30, H(seed, 5) < 0.5f ? 0 : 1, crown, 2.0f, seed, false);
        LeafClump(tm.leaf, pal, { crown.x + 1.2f, crown.y - 0.6f, crown.z + 0.3f }, 1.0f, 1.2f, 14, 1, crown, 2.0f, seed + 1, false);
        LeafClump(tm.leaf, pal, { crown.x - 1.2f, crown.y - 0.5f, crown.z - 0.2f }, 1.0f, 1.2f, 14, 0, crown, 2.0f, seed + 2, false);
    };

    if (kind < 0.34f) {                                            // ---- thick mossy branch from a tree beside the path
        float side = H(seed, 8) < 0.5f ? -1.0f : 1.0f;
        {                                                          // grow the tree from the side that has solid ground
            float gl = groundUnder(xa - 0.45f, 0.55f), gr = groundUnder(xb + 0.45f, 0.55f);
            if (side < 0 && gl < -5 && gr > -5) side = 1.0f;
            else if (side > 0 && gr < -5 && gl > -5) side = -1.0f;
        }
        const float tx = side < 0 ? xa - 0.45f : xb + 0.45f, tz = -1.3f, dir = -side;
        Trunk(tx, tz, 0.42f, 3.6f);
        const float far = side < 0 ? xb + 0.4f : xa - 0.4f;
        std::vector<Vector3> pts; std::vector<float> rad;
        auto R = [&](float t) { return 0.28f - 0.12f * t; };
        pts.push_back({ tx, top - 0.35f, tz }); rad.push_back(0.3f);
        const int n = 6;
        for (int i = 0; i <= n; ++i) {
            float t = (float)i / n;
            float x = tx + dir * 0.5f + (far - tx - dir * 0.5f) * t;
            pts.push_back({ x, top - R(t) + 0.02f * std::sin(t * 3), -0.75f + 0.45f * std::min(1.0f, t * 3) - 0.1f * t });
            rad.push_back(R(t));
        }
        Tube(tm.bark, pts, rad, 10, bark, 0.0f);
        for (int k = 0; k < 2; ++k) {                              // twigs + leaves at the tip
            Vector3 tip = pts.back();
            Vector3 e = { tip.x + dir * 0.7f, tip.y + 0.5f + 0.3f * k, tip.z - 0.4f + 0.8f * k };
            Tube(tm.bark, { tip, e }, { 0.08f, 0.03f }, 5, bark, 0.0f, 200);
            LeafClump(tm.leaf, pal, e, 0.45f, 0.8f, 10, 0, e, 0.6f, seed * 3 + k, false);
        }
        Moss(mb, tm, { pts[1].x, top - 0.03f, 0 }, { pts.back().x, top - 0.03f, 0 }, -0.36f, seed);   // irregular moss cushions, sprigs and hanging strands
        for (int i = 0; i < 6; ++i)
            if (H(seed, i, 11) < 0.5f) {
                float x = pts[1].x + (pts.back().x - pts[1].x) * H(seed, i, 12);
                Blade2(mb, { x, top - 0.3f, -0.25f }, -(0.25f + 0.55f * H(seed, i, 13)), 0.03f, 0.02f, Shade(pal.grass[2], 0.6f), Shade(pal.grass[1], 0.7f));
            }
    } else if (kind < 0.67f) {                                     // ---- treehouse ledge built around a trunk
        float tx = mid + (H(seed, 8) - 0.5f) * len * 0.4f;
        const float tz = -2.05f;
        for (float c = xa + 0.5f; c < xb && groundUnder(tx, 0.62f) < -5; c += 1.0f) if (groundUnder(c, 0.62f) > -5) tx = c;   // trunk on solid ground if any
        Trunk(tx, tz, 0.48f, 4.0f);
        const Color wood = pal.wood;
        for (int b = 0; b < 5; ++b) {                              // deck boards with gaps and uneven ends
            float z = -1.62f + b * 0.47f;
            float e0 = xa - 0.08f + 0.12f * H(seed, b, 13), e1 = xb + 0.08f - 0.12f * H(seed, b, 14);
            mb.BoxAt({ (e0 + e1) / 2, top - 0.055f + 0.008f * (H(seed, b, 15) - 0.5f), z }, { e1 - e0, 0.11f, 0.43f }, Shade(wood, 0.82f + 0.3f * H(seed, b, 16)));
            for (float nx : { e0 + 0.1f, e1 - 0.1f }) mb.BoxAt({ nx, top + 0.001f, z }, { 0.03f, 0.01f, 0.03f }, { 70, 70, 76, 255 });   // nails
        }
        for (float jz : { -1.35f, 0.45f }) mb.BoxAt({ mid, top - 0.2f, jz }, { len + 0.1f, 0.16f, 0.12f }, Shade(wood, 0.6f));   // joists
        for (float bx : { xa + 0.35f, xb - 0.35f }) {               // diagonal braces into the trunk
            Tube(tm.bark, { { bx, top - 0.22f, -0.6f }, { tx + (bx < tx ? -0.3f : 0.3f), top - 1.7f, tz + 0.3f } }, { 0.07f, 0.07f }, 6, Shade(wood, 0.75f), 0.0f);
        }
        int posts = std::max(2, (int)(len / 1.2f) + 1);              // rope railing along the back edge
        Vector3 prev{};
        for (int k = 0; k < posts; ++k) {
            float px = xa + 0.15f + (len - 0.3f) * k / (posts - 1);
            mb.BoxAt({ px, top + 0.33f, -1.78f }, { 0.08f, 0.66f, 0.08f }, Shade(wood, 0.7f));
            Vector3 cur = { px, top + 0.6f, -1.78f };
            if (k > 0) {
                Vector3 m = Vector3Lerp(prev, cur, 0.5f); m.y -= 0.1f;
                Tube(tm.bark, { prev, m, cur }, { 0.018f, 0.018f, 0.018f }, 5, { 196, 172, 124, 255 }, 0.0f);
            }
            prev = cur;
        }
        Vector3 lp = { tx + 0.55f, top + 1.1f, tz + 0.45f };        // lantern hanging from the trunk
        Tube(tm.bark, { { tx + 0.3f, top + 1.45f, tz + 0.3f }, { lp.x, lp.y + 0.12f, lp.z } }, { 0.02f, 0.02f }, 4, { 80, 70, 60, 255 }, 0.0f);
        mb.BoxAt({ lp.x, lp.y, lp.z }, { 0.14f, 0.2f, 0.14f }, { 255, 214, 120, 255 });
        mb.BoxAt({ lp.x, lp.y + 0.12f, lp.z }, { 0.18f, 0.04f, 0.18f }, { 60, 50, 44, 255 });
        mb.BoxAt({ lp.x, lp.y - 0.12f, lp.z }, { 0.16f, 0.04f, 0.16f }, { 60, 50, 44, 255 });
        glowsOut.push_back(lp);
    } else {                                                       // ---- giant shelf fungus growing from a great trunk
        float tx = mid;
        const float tz = -2.0f;
        for (float c = xa + 0.5f; c < xb && groundUnder(tx, 0.78f) < -5; c += 1.0f) if (groundUnder(c, 0.78f) > -5) tx = c;
        Trunk(tx, tz, 0.6f, 4.2f);
        auto Shelf = [&](float cx, float cy, float cz, float rx, float rz, int sd) {
            const int rows = 7, cols = 14;
            GridSurf(mb, rows, cols,
                [&](int i, int j) {
                    float a = -1.75f + 3.5f * j / (cols - 1);
                    float f, y;
                    if (i <= 3) { f = i / 3.0f; y = cy + 0.035f * (1 - f * f); }                  // gently domed top
                    else if (i == 4) { f = 1.0f; y = cy - 0.09f; }                                   // rounded rim
                    else { f = i == 5 ? 0.85f : 0.25f; y = cy - 0.17f + 0.05f * (i - 5); }           // underside back to the trunk
                    float wob = 1.0f + 0.06f * std::sin(a * 5 + sd);
                    return Vector3{ cx + std::sin(a) * rx * f * wob, y, cz + std::cos(a) * rz * f * wob };
                },
                [&](int i, int) {
                    if (i >= 5) return Color{ 228, 214, 190, 255 };                                // pale gills
                    float f = i / 3.0f;
                    Color band = Mix(Color{ 232, 206, 150, 255 }, Color{ 150, 92, 52, 255 }, 0.5f + 0.5f * std::sin(f * 17 + sd));
                    return i == 4 ? Color{ 240, 226, 190, 255 } : Mix(band, Color{ 120, 70, 40, 255 }, (1 - f) * 0.4f);
                },
                [&](int) { return Vector3{ cx, cy - 0.08f, cz }; });
        };
        Shelf(mid, top, tz + 0.15f, len * 0.5f + 0.25f, 2.75f, seed);
        glowsOut.push_back({ mid, top - 0.2f, 0.4f });
        glowsOut.push_back({ mid - len * 0.35f, top - 0.2f, -0.2f });
        glowsOut.push_back({ mid + len * 0.35f, top - 0.2f, -0.2f });
        Shelf(tx + 0.2f, top + 1.4f, tz + 0.3f, 0.75f, 0.9f, seed + 1);         // smaller shelves further up the trunk
        Shelf(tx - 0.3f, top + 2.5f, tz + 0.3f, 0.55f, 0.7f, seed + 2);
        if (ground < top - 2.2f) Shelf(tx + 0.1f, top - 1.6f, tz + 0.3f, 0.6f, 0.8f, seed + 3);
    }
}

// ======================================================================== climbing tree: giant trunk, zig-zag branches, nest on top
void BuildClimbTree(MB& mb, TreeMB& tm, const Palette& pal, const world::Level& L, const world::ClimbTree& t, std::vector<MB>& crumbOut) {
    const float hh = (float)L.h;
    const float tx = t.cx + 0.5f, tz = -1.75f, crownY = hh - t.topRow + 2.6f;
    auto GroundAt = [&](float x) { int c = (int)std::floor(x); return (c >= 0 && c < L.w && L.surf[c] >= 0) ? hh - L.surf[c] : -9.6f; };
    float ground = hh - t.groundRow;                                  // lowest ground under the trunk, so it never floats
    for (float x = tx - 0.9f; x <= tx + 0.9f; x += 0.3f) { float gq = GroundAt(x); if (gq > -5) ground = std::min(ground, gq); }
    const int seed = t.cx * 977;
    const Color bark = Shade(pal.trunk, 1.05f);
    {   // trunk: thick, slightly twisting, tapering
        std::vector<Vector3> pts; std::vector<float> rad;
        for (int i = 0; i <= 12; ++i) {
            float u = i / 12.0f;
            pts.push_back({ tx + std::sin(u * 3.1f + seed) * 0.22f, ground - 0.5f + (crownY - ground + 0.5f) * u, tz + std::cos(u * 2.3f + seed) * 0.12f });
            rad.push_back(0.85f * (1.0f - 0.5f * u) * (i == 0 ? 1.25f : 1.0f));
        }
        Vector3 last = pts.back();                                   // climbing tree: run on into the canopy and taper away
        pts.push_back({ last.x + 0.08f, crownY + 1.1f, tz - 0.1f }); rad.push_back(0.18f);
        pts.push_back({ last.x - 0.05f, crownY + 2.0f, tz - 0.2f }); rad.push_back(0.04f);
        Tube(tm.bark, pts, rad, 14, bark, 0.0f);
        for (int k = 0; k < 4; ++k) {                                 // big forks under the crown
            Vector3 a = { last.x, crownY - 0.6f, tz }, dir = { (k < 2 ? -1.0f : 1.0f) * (0.8f + 0.5f * H(seed, k, 41)), 1.0f, (H(seed, k, 42) - 0.5f) * 0.8f };
            Vector3 m = { a.x + dir.x * 0.8f, a.y + 0.8f, a.z + dir.z * 0.4f }, e = { a.x + dir.x * 1.8f, a.y + 1.7f + 0.4f * H(seed, k, 43), a.z + dir.z * 0.9f };
            Tube(tm.bark, { a, m, e }, { 0.26f, 0.16f, 0.04f }, 8, bark, 0.0f, 200);
            LeafClump(tm.leaf, pal, e, 1.1f, 1.3f, 16, k % 2, e, 1.8f, seed + 60 + k, false);
        }
        Buttresses(tm, bark, tx, tz, 0.95f, hh - t.groundRow, 7, seed, GroundAt);     // buttress roots
        for (int i = 0; i < 14; ++i) {                                // ivy creeping up the trunk (thin vines with small leaf clusters)
            float y0 = ground + 0.3f + (crownY - ground - 2.0f) * H(seed, i, 5), a0 = -1.1f + 2.2f * H(seed, i, 6);
            std::vector<Vector3> vp; std::vector<float> vr;
            for (int k = 0; k <= 4; ++k) {
                float a = a0 + 0.35f * std::sin(k * 1.3f + i), rr = 0.85f * (1.0f - 0.5f * (y0 + k * 0.4f - ground) / (crownY - ground)) + 0.03f;
                vp.push_back({ tx + std::sin(a) * rr, y0 + k * 0.4f, tz + std::cos(a) * rr }); vr.push_back(0.025f);
            }
            Tube(tm.bark, vp, vr, 4, Shade(pal.grass[2], 0.55f), 0.0f);
            if (H(seed, i, 7) < 0.6f) LeafClump(tm.leaf, pal, vp[2], 0.25f, 0.35f, 4, 0, vp[2], 0.3f, seed + 50 + i, false);
        }
        Vector3 crown = { tx, crownY, tz - 0.3f };                    // canopy (behind the top branch, so the nest stays visible)
        LeafClump(tm.leaf, pal, crown, 2.6f, 1.7f, 46, 1, crown, 3.2f, seed, false);
        LeafClump(tm.leaf, pal, { tx - 2.2f, crownY - 0.8f, tz - 0.6f }, 1.6f, 1.5f, 22, 0, crown, 3.2f, seed + 1, false);
        LeafClump(tm.leaf, pal, { tx + 2.2f, crownY - 0.6f, tz - 0.6f }, 1.6f, 1.5f, 22, 0, crown, 3.2f, seed + 2, false);
        LeafClump(tm.leaf, pal, { tx, crownY + 1.4f, tz - 0.8f }, 1.8f, 1.6f, 22, 1, crown, 3.2f, seed + 3, false);
    }
    // branches: every platform run between the ground and the top row next to the trunk
    for (int row = t.topRow; row < t.groundRow; ++row)
        for (int x = t.cx - 7; x <= t.cx + 7; ++x) {
            if (L.At(x, row) != world::Platform || L.At(x - 1, row) == world::Platform) continue;
            int xe = x;
            while (L.At(xe + 1, row) == world::Platform) ++xe;
            int ci = -1;
            for (size_t k = 0; k < L.crumbles.size(); ++k) if (L.crumbles[k].x0 == x && L.crumbles[k].row == row) ci = (int)k;
            const bool rotten = ci >= 0;
            MB& bm = rotten ? crumbOut[ci] : tm.bark;
            const float top = hh - row, side = x > t.cx ? 1.0f : -1.0f;
            const float far = side > 0 ? xe + 1.35f : x - 0.35f;
            const int bs = seed + row * 31;
            const Color bc = rotten ? Color{ 92, 78, 66, 255 } : bark;
            std::vector<Vector3> pts; std::vector<float> rad;
            pts.push_back({ tx + side * 0.35f, top - 0.55f, tz + 0.2f }); rad.push_back(0.34f);
            const int n = 7;
            for (int i = 0; i <= n; ++i) {
                float u = (float)i / n, r = 0.27f - 0.13f * u;
                float xx = tx + side * 0.75f + (far - tx - side * 0.75f) * u;
                pts.push_back({ xx, top - r + 0.03f * std::sin(u * 4 + bs), -1.2f + 0.85f * std::min(1.0f, u * 2.5f) });
                rad.push_back(r);
            }
            Tube(bm, pts, rad, 9, bc, 0.0f);
            Vector3 tip = pts.back();
            if (rotten) {                                              // dead twigs, a split in the wood, shelf of bracket fungus
                for (int k = 0; k < 3; ++k)
                    Tube(bm, { { tip.x - side * 0.3f * k, tip.y + 0.05f, tip.z }, { tip.x + side * (0.3f - 0.1f * k), tip.y + 0.45f + 0.15f * k, tip.z - 0.3f + 0.3f * k } }, { 0.05f, 0.015f }, 4, bc, 0.0f);
                Vector3 mid = pts[pts.size() / 2];
                bm.BoxAt({ mid.x, mid.y + 0.12f, mid.z + 0.05f }, { 0.5f, 0.025f, 0.05f }, { 40, 30, 24, 255 });
                bm.BoxAt({ mid.x - side * 0.3f, mid.y - 0.12f, mid.z + 0.18f }, { 0.3f, 0.05f, 0.2f }, { 200, 170, 120, 255 });
            } else {
                for (int k = 0; k < 2; ++k) {                          // twigs + leaves at the tip
                    Vector3 e = { tip.x + side * 0.6f, tip.y + 0.5f + 0.3f * k, tip.z - 0.5f + 0.9f * k };
                    Tube(tm.bark, { tip, e }, { 0.08f, 0.03f }, 5, bark, 0.0f, 200);
                    LeafClump(tm.leaf, pal, e, 0.5f, 0.85f, 12, k, e, 0.7f, bs + k, false);
                }
                Moss(mb, tm, { pts[2].x, top - 0.03f, 0 }, { tip.x, top - 0.03f, 0 }, -0.42f, bs);
            }
        }
    {   // nest on the top branch: rings of woven twigs
        Vector3 c = { t.cache.x / world::TILE, hh - t.topRow + 0.02f, -0.45f };
        for (int layer = 0; layer < 3; ++layer)
            for (int i = 0; i < 16; ++i) {
                float a0 = 6.2832f * (i + 0.3f * layer) / 16, a1 = a0 + 0.62f;
                float r = 0.42f + 0.08f * layer, y = c.y + 0.06f + 0.07f * layer;
                Tube(tm.bark, { { c.x + std::cos(a0) * r, y + 0.03f * H(i, layer, 20), c.z + std::sin(a0) * r * 0.75f },
                                { c.x + std::cos(a1) * r, y, c.z + std::sin(a1) * r * 0.75f } }, { 0.035f, 0.03f }, 4, Mix(bark, Color{ 170, 140, 90, 255 }, 0.4f * H(i, layer, 21)), 0.0f);
            }
        Ellipsoid(mb, { c.x, c.y + 0.07f, c.z }, { 0.4f, 0.05f, 0.3f }, { 92, 74, 50, 255 }, 4, 10);
    }
}

// ======================================================================== moss, mushrooms, rocks
// moss: irregular patches of tiny cushions along the top of a branch, a few sprigs, strands hanging underneath
void Moss(MB& mb, TreeMB& tm, Vector3 a, Vector3 b, float zc, int seed) {
    float len = std::fabs(b.x - a.x);
    int n = (int)(len * 70);
    for (int i = 0; i < n; ++i) {
        float u = H(seed, i, 1), x = a.x + (b.x - a.x) * u, y = a.y + (b.y - a.y) * u;
        float cover = VN(x * 2.6f, (float)(seed % 97), 77);
        if (cover < 0.38f) continue;
        float z = zc + (H(seed, i, 2) - 0.5f) * 0.36f * (0.5f + cover * 0.7f);
        float r = 0.02f + 0.03f * H(seed, i, 3), hh = r * (0.6f + 0.6f * H(seed, i, 4)) * (0.6f + cover);   // small domed cushions
        Color mc = Mix(Mix(Color{ 44, 64, 24, 255 }, Color{ 78, 104, 36, 255 }, H(seed, i, 5)), Color{ 112, 120, 52, 255 }, H(seed, i, 6) * 0.25f);
        Ellipsoid(mb, { x, y, z }, { r, hh, r }, mc, 3, 6, Shade(mc, 0.7f));
        if (H(seed, i, 7) < 0.16f) GrassTuft(tm.leaf, { x, y, z }, 0.05f + 0.05f * H(seed, i, 8), 0.09f, 7, { 76, 100, 44, 255 }, H(seed, i, 9) * 3);   // fuzzy sprigs
        if (H(seed, i, 10) < 0.03f)
            Blade2(mb, { x, y - 0.24f, z + 0.12f }, -(0.15f + 0.4f * H(seed, i, 11)), 0.02f, 0.012f, { 60, 82, 34, 255 }, { 110, 124, 56, 255 });
    }
}

// mushroom cap: domed (or conical) top, rounded rim, gills underneath back to the stem
void MushCap(MB& mb, Vector3 c, float R, float Hc, float stemR, Color top, Color gill, bool conical, int seed) {
    const int rows = 8, cols = 14;
    GridSurf(mb, rows, cols,
        [&](int i, int j) {
            float a = 6.2832f * j / cols, wob = 1.0f + 0.05f * std::sin(a * 3 + seed);
            float r, y;
            if (i <= 5) { float f = i / 5.0f; r = R * (conical ? f : std::sin(f * PI / 2)) * wob; y = conical ? Hc * std::pow(1 - f, 1.3f) : Hc * std::cos(f * PI / 2); }
            else if (i == 6) { r = R * 0.98f * wob; y = -0.1f * Hc; }
            else if (i == 7) { r = R * 0.55f; y = -0.16f * Hc; }
            else { r = stemR; y = -0.12f * Hc; }
            return Vector3{ c.x + std::cos(a) * r, c.y + y, c.z + std::sin(a) * r };
        },
        [&](int i, int) { return i <= 5 ? Mix(Shade(top, 0.82f), top, std::min(1.0f, i / 3.0f)) : gill; },
        [&](int) { return Vector3{ c.x, c.y - Hc * 0.3f, c.z }; });
}

// kinds: 0 fly agaric, 1 bolete, 2 cluster of slender caps, 3 chanterelle, 4 giant colourful
void BuildMushroom(MB& mb, Vector3 p, float s, int kind, int seed) {
    const Color cream = { 232, 222, 200, 255 };
    auto Stem = [&](Vector3 b, float h, float r0, float r1, Color c) {
        std::vector<Vector3> pts; std::vector<float> rad;
        for (int k = 0; k <= 4; ++k) { float t = k / 4.0f; pts.push_back({ b.x + 0.04f * h * std::sin(t * 2 + seed), b.y + h * t, b.z }); rad.push_back(r0 + (r1 - r0) * t); }
        Tube(mb, pts, rad, 8, c, 0.0f);
        return pts.back();
    };
    if (kind == 0) {                                         // fly agaric: red cap with white warts, skirt on the stem
        float h = 0.55f * s;
        Vector3 top = Stem(p, h, 0.09f * s, 0.06f * s, cream);
        Ellipsoid(mb, { p.x, p.y + 0.05f * s, p.z }, { 0.12f * s, 0.07f * s, 0.12f * s }, cream, 5, 8);
        Ellipsoid(mb, { top.x, top.y - 0.14f * s, top.z }, { 0.1f * s, 0.025f * s, 0.1f * s }, { 240, 234, 220, 255 }, 3, 10);
        Color red = H(seed, 1) < 0.7f ? Color{ 205, 40, 34, 255 } : Color{ 232, 120, 30, 255 };
        MushCap(mb, top, 0.3f * s, 0.18f * s, 0.06f * s, red, { 236, 226, 200, 255 }, false, seed);
        for (int k = 0; k < 9; ++k) {
            float a = H(seed, k, 2) * 6.28f, f = 0.2f + 0.65f * H(seed, k, 3);
            float r = 0.3f * s * std::sin(f * PI / 2), y = 0.18f * s * std::cos(f * PI / 2);
            Ellipsoid(mb, { top.x + std::cos(a) * r, top.y + y + 0.006f * s, top.z + std::sin(a) * r }, { 0.03f * s, 0.012f * s, 0.03f * s }, { 248, 246, 236, 255 }, 3, 6);
        }
    } else if (kind == 1) {                                  // bolete: fat stem, thick brown bun cap
        float h = 0.32f * s;
        Vector3 top = Stem(p, h, 0.12f * s, 0.1f * s, { 214, 196, 160, 255 });
        Ellipsoid(mb, { p.x, p.y + 0.1f * s, p.z }, { 0.14f * s, 0.12f * s, 0.14f * s }, { 214, 196, 160, 255 }, 5, 8);
        Color br = Mix(Color{ 120, 70, 36, 255 }, Color{ 160, 104, 52, 255 }, H(seed, 4));
        MushCap(mb, top, 0.28f * s, 0.2f * s, 0.09f * s, br, { 210, 190, 90, 255 }, false, seed);
    } else if (kind == 2) {                                  // cluster of slender pale bonnets
        int n = 3 + (int)(H(seed, 5) * 4);
        for (int k = 0; k < n; ++k) {
            Vector3 b = { p.x + (H(seed, k, 6) - 0.5f) * 0.3f * s, p.y, p.z + (H(seed, k, 7) - 0.5f) * 0.3f * s };
            float h = (0.25f + 0.35f * H(seed, k, 8)) * s;
            Vector3 top = Stem(b, h, 0.025f * s, 0.018f * s, { 226, 214, 188, 255 });
            MushCap(mb, top, (0.06f + 0.04f * H(seed, k, 9)) * s, 0.09f * s, 0.018f * s, Mix(Color{ 196, 160, 110, 255 }, Color{ 230, 214, 180, 255 }, H(seed, k, 10)),
                    { 220, 206, 180, 255 }, true, seed + k);
        }
    } else if (kind == 3) {                                  // chanterelles: golden funnels with wavy rims
        int n = 2 + (int)(H(seed, 11) * 3);
        for (int k = 0; k < n; ++k) {
            Vector3 b = { p.x + (H(seed, k, 12) - 0.5f) * 0.3f * s, p.y, p.z + (H(seed, k, 13) - 0.5f) * 0.3f * s };
            float h = (0.12f + 0.1f * H(seed, k, 14)) * s;
            Color gold = Mix(Color{ 238, 170, 40, 255 }, Color{ 250, 200, 80, 255 }, H(seed, k, 15));
            Vector3 top = Stem(b, h, 0.03f * s, 0.06f * s, gold);
            MushCap(mb, { top.x, top.y + 0.04f * s, top.z }, 0.11f * s, -0.04f * s, 0.05f * s, gold, Shade(gold, 0.85f), false, seed + k);   // inverted dome = funnel
        }
    } else {                                                 // giant colourful toadstool with spots, sometimes a smaller sibling
        const Color vivid[6] = { { 150, 70, 200, 255 }, { 220, 60, 140, 255 }, { 40, 170, 170, 255 }, { 240, 130, 30, 255 }, { 70, 110, 220, 255 }, { 230, 200, 40, 255 } };
        Color cap = vivid[(int)(H(seed, 16) * 6) % 6];
        for (int k = 0; k < (H(seed, 17) < 0.5f ? 2 : 1); ++k) {
            float ks = k ? 0.55f : 1.0f;
            Vector3 b = { p.x + k * 0.45f * s, p.y, p.z + k * 0.2f * s };
            float h = 0.75f * s * ks;
            Vector3 top = Stem(b, h, 0.13f * s * ks, 0.09f * s * ks, cream);
            MushCap(mb, top, 0.45f * s * ks, 0.26f * s * ks, 0.09f * s * ks, cap, Shade(cap, 1.35f), false, seed + k);
            for (int q = 0; q < 12; ++q) {
                float a = H(seed, q + k * 20, 18) * 6.28f, f = 0.15f + 0.7f * H(seed, q + k * 20, 19);
                float r = 0.45f * s * ks * std::sin(f * PI / 2), y = 0.26f * s * ks * std::cos(f * PI / 2);
                Ellipsoid(mb, { top.x + std::cos(a) * r, top.y + y + 0.006f * s, top.z + std::sin(a) * r }, { 0.04f * s * ks, 0.012f * s, 0.04f * s * ks }, { 250, 248, 236, 255 }, 3, 6);
            }
        }
    }
}

// rocks: boulders, flat slabs, stone clusters and standing stones in several stone types, with moss and lichen
void BuildRock(MB& mb, TreeMB& tm, const Palette& pal, Vector3 p, float s, int seed) {
    const Color stones[5] = { { 150, 148, 140, 255 }, { 172, 150, 120, 255 }, { 92, 92, 98, 255 }, { 122, 130, 140, 255 }, { 140, 132, 118, 255 } };
    Color base = Mix(stones[(int)(H(seed, 1) * 5) % 5], pal.rock, 0.3f);
    float kind = H(seed, 2);
    auto Rock = [&](Vector3 c, Vector3 r, int sd) {
        mb.Blob(c, r, Shade(base, 0.9f + 0.2f * H(sd, 3)), 255, sd, 7, 12);
        if (H(sd, 4) < 0.75f)                                 // moss cushion on the top
            Ellipsoid(mb, { c.x + (H(sd, 5) - 0.5f) * r.x * 0.4f, c.y + r.y * 0.78f, c.z }, { r.x * (0.45f + 0.3f * H(sd, 6)), r.y * 0.22f, r.z * (0.45f + 0.3f * H(sd, 7)) },
                      Mix(Color{ 70, 100, 36, 255 }, Color{ 118, 140, 56, 255 }, H(sd, 8)), 4, 8);
        for (int k = 0; k < 4; ++k)                           // lichen spots on the front
            if (H(sd, k, 9) < 0.6f)
                Ellipsoid(mb, { c.x + (H(sd, k, 10) - 0.5f) * r.x * 1.2f, c.y + (H(sd, k, 11) - 0.3f) * r.y * 0.9f, c.z + r.z * 0.92f },
                          { r.x * 0.12f, r.y * 0.1f, 0.01f }, H(sd, k, 12) < 0.5f ? Color{ 200, 196, 150, 255 } : Color{ 170, 180, 120, 255 }, 3, 6);
    };
    if (kind < 0.4f) {                                       // boulder with a couple of smaller stones
        Rock({ p.x, p.y + 0.3f * s, p.z }, { 0.55f * s, 0.45f * s, 0.5f * s }, seed);
        for (int k = 0; k < 2; ++k) if (H(seed, k, 13) < 0.7f)
            Rock({ p.x + (k ? 1 : -1) * 0.55f * s, p.y + 0.1f * s, p.z + 0.2f * s }, { 0.2f * s, 0.16f * s, 0.18f * s }, seed + 7 + k);
    } else if (kind < 0.65f) {                               // flat slabs
        Rock({ p.x, p.y + 0.1f * s, p.z }, { 0.8f * s, 0.2f * s, 0.55f * s }, seed);
        Rock({ p.x + 0.3f * s, p.y + 0.28f * s, p.z - 0.1f * s }, { 0.45f * s, 0.14f * s, 0.35f * s }, seed + 3);
    } else if (kind < 0.85f) {                               // cluster of stones
        int n = 3 + (int)(H(seed, 14) * 3);
        for (int k = 0; k < n; ++k) {
            float r = (0.14f + 0.16f * H(seed, k, 15)) * s;
            Rock({ p.x + (H(seed, k, 16) - 0.5f) * 1.0f * s, p.y + r * 0.6f, p.z + (H(seed, k, 17) - 0.5f) * 0.6f * s }, { r * 1.2f, r, r }, seed + 11 + k);
        }
    } else {                                                 // standing stone
        Rock({ p.x, p.y + 0.6f * s, p.z }, { 0.28f * s, 0.7f * s, 0.26f * s }, seed);
        Rock({ p.x + 0.35f * s, p.y + 0.08f * s, p.z + 0.1f * s }, { 0.16f * s, 0.12f * s, 0.14f * s }, seed + 5);
    }
    for (int k = 0; k < 4; ++k)                               // grass growing around the base
        GrassTuft(tm.leaf, { p.x + (H(seed, k, 18) - 0.5f) * 1.2f * s, p.y, p.z + 0.35f * s * (H(seed, k, 19) - 0.3f) }, 0.15f + 0.15f * H(seed, k, 20), 0.3f, 2,
                  Shade(pal.grass[1], 1.3f), H(seed, k, 21) * 3);
}

// The remains of a fallen adventurer: a weathered skeleton slumped on its side, rusted helm, a sword driven into the
// ground, a cracked shield and a torn cloak, moss creeping over the bones. p = ground point, dir = which way it lies.
void BuildRemains(MB& mb, Vector3 p, float dir, int seed) {
    const Color bone = { 222, 212, 186, 255 }, boneDark = { 170, 158, 130, 255 }, rust = { 112, 70, 44, 255 }, iron = { 120, 116, 110, 255 };
    const Color cloth = { 74, 52, 46, 255 }, leather = { 96, 66, 40, 255 }, moss = { 92, 124, 52, 255 };
    auto P = [&](float x, float y, float z) { return Vector3{ p.x + dir * x, p.y + y, p.z + z }; };
    auto Bone = [&](Vector3 a, Vector3 b, float r) { Tube(mb, { a, Vector3Lerp(a, b, 0.5f), b }, { r * 1.25f, r * 0.8f, r * 1.2f }, 6, bone, 0.0f); Ellipsoid(mb, a, { r * 1.5f, r * 1.5f, r * 1.5f }, bone, 4, 6); Ellipsoid(mb, b, { r * 1.4f, r * 1.4f, r * 1.4f }, bone, 4, 6); };
    // torn cloak spread under the body
    for (int i = 0; i < 5; ++i) {
        float x = -0.55f + 0.24f * i;
        Ellipsoid(mb, P(x, 0.01f, -0.05f + 0.1f * H(seed, i, 1)), { 0.16f, 0.012f, 0.22f + 0.06f * H(seed, i, 2) }, Shade(cloth, 0.8f + 0.3f * H(seed, i, 3)), 3, 8);
    }
    // skull, lolled to one side, jaw dropped, dark eye sockets
    Vector3 sk = P(0.62f, 0.12f, 0.06f);
    Ellipsoid(mb, sk, { 0.11f, 0.1f, 0.095f }, bone, 8, 10);
    Ellipsoid(mb, P(0.66f, 0.06f, 0.07f), { 0.07f, 0.04f, 0.07f }, boneDark, 5, 8);               // upper jaw
    Ellipsoid(mb, P(0.68f, 0.0f, 0.06f), { 0.06f, 0.025f, 0.06f }, boneDark, 4, 6);               // dropped mandible
    for (float z : { 0.03f, 0.1f }) Ellipsoid(mb, P(0.71f, 0.13f, z + 0.03f), { 0.028f, 0.03f, 0.022f }, { 30, 26, 22, 255 }, 4, 6);
    Ellipsoid(mb, P(0.5f, 0.17f, -0.05f), { 0.14f, 0.09f, 0.13f }, rust, 6, 10);                 // rusted helm, knocked off
    // spine and ribcage
    std::vector<Vector3> sp; std::vector<float> sr;
    for (int i = 0; i <= 6; ++i) { float u = i / 6.0f; sp.push_back(P(0.5f - 0.62f * u, 0.07f + 0.03f * std::sin(u * 3), 0.04f)); sr.push_back(0.022f); }
    Tube(mb, sp, sr, 6, boneDark, 0.0f);
    for (int i = 0; i < 6; ++i) {
        float x = 0.42f - 0.06f * i, h = 0.12f - 0.012f * i;
        for (float side : { -1.0f, 1.0f }) {
            if (H(seed, i, side > 0 ? 7 : 8) < 0.18f) continue;      // a few ribs are broken off
            Tube(mb, { P(x, 0.08f, 0.04f), P(x - 0.02f, 0.08f + h, 0.04f + side * 0.09f), P(x - 0.05f, 0.04f + h * 0.4f, 0.04f + side * 0.15f) },
                 { 0.012f, 0.011f, 0.008f }, 5, bone, 0.0f);
        }
    }
    Ellipsoid(mb, P(-0.15f, 0.07f, 0.04f), { 0.11f, 0.06f, 0.13f }, bone, 6, 8);                // pelvis
    // arms: one flung out toward the satchel, one across the chest
    Bone(P(0.42f, 0.1f, 0.18f), P(0.3f, 0.03f, 0.42f), 0.018f);
    Bone(P(0.3f, 0.03f, 0.42f), P(0.14f, 0.02f, 0.58f), 0.015f);
    for (int k = 0; k < 4; ++k) Bone(P(0.14f, 0.02f, 0.58f), P(0.09f - 0.02f * k, 0.01f, 0.62f + 0.03f * k), 0.006f);   // finger bones
    Bone(P(0.42f, 0.1f, -0.1f), P(0.3f, 0.16f, -0.02f), 0.018f);
    Bone(P(0.3f, 0.16f, -0.02f), P(0.22f, 0.12f, 0.12f), 0.015f);
    // legs: one straight, one bent up
    Bone(P(-0.2f, 0.06f, 0.12f), P(-0.6f, 0.04f, 0.18f), 0.024f);
    Bone(P(-0.6f, 0.04f, 0.18f), P(-0.98f, 0.03f, 0.2f), 0.02f);
    Bone(P(-0.2f, 0.06f, -0.04f), P(-0.45f, 0.26f, -0.1f), 0.024f);
    Bone(P(-0.45f, 0.26f, -0.1f), P(-0.78f, 0.03f, -0.12f), 0.02f);
    Ellipsoid(mb, P(-1.02f, 0.04f, 0.2f), { 0.08f, 0.05f, 0.05f }, leather, 4, 6);             // a rotted boot
    // the sword, driven into the ground at an angle; the shield, cracked, leaning on the hip
    Vector3 tip = P(-0.35f, -0.1f, -0.35f), hilt = P(-0.15f, 0.72f, -0.42f);
    Tube(mb, { tip, Vector3Lerp(tip, hilt, 0.5f), hilt }, { 0.004f, 0.022f, 0.026f }, 4, iron, 0.0f);
    Tube(mb, { Vector3Add(hilt, { -0.12f * dir, -0.01f, 0 }), Vector3Add(hilt, { 0.12f * dir, 0.01f, 0 }) }, { 0.018f, 0.018f }, 5, rust, 0.0f);   // crossguard
    Tube(mb, { hilt, Vector3Add(hilt, { 0.04f * dir, 0.16f, 0 }) }, { 0.016f, 0.014f }, 5, leather, 0.0f);
    Ellipsoid(mb, Vector3Add(hilt, { 0.05f * dir, 0.18f, 0 }), { 0.03f, 0.03f, 0.03f }, rust, 4, 6);
    Ellipsoid(mb, P(-0.4f, 0.2f, -0.26f), { 0.05f, 0.24f, 0.2f }, Shade(Color{ 110, 46, 40, 255 }, 0.8f), 6, 10);   // shield face (faded red)
    Ellipsoid(mb, P(-0.37f, 0.2f, -0.24f), { 0.03f, 0.05f, 0.05f }, iron, 4, 6);                                     // shield boss
    // moss and leaf litter creeping over the bones
    for (int i = 0; i < 9; ++i)
        Ellipsoid(mb, P(-0.9f + 1.6f * H(seed, i, 20), 0.05f + 0.04f * H(seed, i, 21), -0.15f + 0.4f * H(seed, i, 22)),
                  { 0.05f + 0.06f * H(seed, i, 23), 0.025f, 0.05f + 0.05f * H(seed, i, 24) }, Shade(moss, 0.8f + 0.4f * H(seed, i, 25)), 3, 6);
}

} // namespace

// ======================================================================== nest guardian: a hawk (body, head, hooked beak, two-part wings, fanned tail)
void Renderer::DrawBird(const Game& g, const Enemy& e) {
    Vector3 c = W(e.box.x + e.box.w / 2, e.box.y + e.box.h / 2, 0.15f);
    const bool hurt = e.hurtT > 0, frozen = e.freezeT > 0;
    const Color tint = hurt ? Color{ 255, 150, 150, 255 } : frozen ? Color{ 170, 210, 255, 255 } : WHITE;
    auto T = [&](Color k) { return Color{ (unsigned char)(k.r * tint.r / 255), (unsigned char)(k.g * tint.g / 255), (unsigned char)(k.b * tint.b / 255), 255 }; };
    const float t = g.time + e.orbitA;
    float flap = 0, sweep = 0, pitch = 0;
    if (frozen) flap = 0.1f;
    else if (e.bstate == 2) { flap = 0.15f; sweep = 0.9f; pitch = -std::atan2(-e.vel.y, std::fabs(e.vel.x) + 1) * 0.8f; }   // dive: wings tucked
    else if (e.bstate == 1) flap = 0.9f + 0.2f * std::sin(t * 14);                                                        // rear up, wings high
    else flap = 0.55f * std::sin(t * (e.bstate == 3 ? 11.0f : 7.0f)) + 0.1f;                                                 // flapping / gliding
    Matrix root = Mul(Mul(MatrixRotateZ(pitch), MatrixRotateY(e.facing > 0 ? 0 : PI)), Tz(c.x, c.y, c.z));
    auto P = [&](Model& m, Matrix local, Color col, float em = 0) { Part(m, Mul(local, root), T(col), em); };
    const Color brown = { 96, 66, 42, 255 }, dark = { 60, 42, 30, 255 }, cream = { 214, 196, 160, 255 }, rufous = { 168, 96, 52, 255 };
    P(sphere, Mul(MatrixScale(0.56f, 0.26f, 0.27f), Tz(0, 0, 0)), brown);                                 // body
    P(sphere, Mul(MatrixScale(0.42f, 0.2f, 0.22f), Tz(0.03f, -0.05f, 0)), cream);                           // streaked belly
    for (int k = 0; k < 4; ++k) P(cube, Mul(MatrixScale(0.03f, 0.012f, 0.18f), Tz(-0.08f + k * 0.06f, -0.13f, 0)), dark);
    P(sphere, Mul(MatrixScale(0.2f, 0.18f, 0.18f), Tz(0.31f, 0.08f, 0)), brown);                           // head
    P(sphere, Mul(MatrixScale(0.14f, 0.1f, 0.19f), Tz(0.33f, 0.04f, 0)), cream);                           // pale cheeks
    P(sphere, Mul(Mul(MatrixScale(0.13f, 0.05f, 0.05f), MatrixRotateZ(-0.35f)), Tz(0.43f, 0.06f, 0)), { 232, 190, 70, 255 });   // hooked beak
    P(sphere, Mul(MatrixScale(0.04f, 0.04f, 0.04f), Tz(0.47f, 0.03f, 0)), { 40, 34, 30, 255 });
    Color eyeC = e.bstate == 2 || e.bstate == 1 ? Color{ 255, 90, 40, 255 } : Color{ 255, 200, 60, 255 };
    for (int sd = -1; sd <= 1; sd += 2) P(sphere, Mul(MatrixScale(0.035f, 0.035f, 0.035f), Tz(0.39f, 0.11f, sd * 0.075f)), eyeC, 1.4f);
    P(cube, Mul(Mul(MatrixScale(0.3f, 0.025f, 0.2f), MatrixRotateZ(0.12f)), Tz(-0.4f, 0.02f, 0)), rufous);   // tail fan
    for (int k = -1; k <= 1; ++k) P(cube, Mul(Mul(MatrixScale(0.04f, 0.028f, 0.2f), MatrixRotateZ(0.12f)), Tz(-0.48f + k * 0.0f, 0.02f, k * 0.06f)), dark);
    for (int sd = -1; sd <= 1; sd += 2) {                                                                   // wings: inner + outer + primaries
        Matrix shoulder = Mul(Mul(MatrixRotateY(-sd * sweep), MatrixRotateX(-sd * flap)), Tz(0.03f, 0.08f, sd * 0.11f));
        P(cube, Mul(Mul(MatrixScale(0.28f, 0.03f, 0.38f), Tz(0, 0, sd * 0.19f)), shoulder), brown);
        P(cube, Mul(Mul(MatrixScale(0.1f, 0.035f, 0.38f), Tz(0.1f, 0.01f, sd * 0.19f)), shoulder), dark);          // leading edge
        Matrix elbow = Mul(Mul(MatrixRotateY(-sd * sweep * 0.6f), MatrixRotateX(-sd * flap * 0.7f)), Mul(Tz(0, 0, sd * 0.37f), shoulder));
        P(cube, Mul(Mul(MatrixScale(0.22f, 0.025f, 0.32f), Tz(0, 0, sd * 0.16f)), elbow), brown);
        for (int f = 0; f < 5; ++f)                                                                          // splayed primary feathers
            P(cube, Mul(Mul(Mul(MatrixScale(0.04f, 0.015f, 0.22f), MatrixRotateY(sd * (0.25f - f * 0.12f))), Tz(0.08f - f * 0.045f, 0, sd * 0.4f)), elbow), f % 2 ? dark : Shade(brown, 0.8f));
    }
}
