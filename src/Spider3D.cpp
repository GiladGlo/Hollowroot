// Hollowroot - natural eight-legged cave spiders, smooth meshes and baked colour patterns.
#include "R3DInternal.h"

namespace {
struct SpiderPalette { Color shell, jewel, band, pale; };
constexpr SpiderPalette palettes[3] = {
    { { 84, 58, 40, 255 }, { 77, 107, 88, 255 }, { 160, 117, 70, 255 }, { 199, 172, 127, 255 } },
    { { 38, 46, 57, 255 }, { 66, 103, 123, 255 }, { 143, 111, 72, 255 }, { 187, 181, 162, 255 } },
    { { 60, 39, 47, 255 }, { 109, 70, 85, 255 }, { 163, 104, 83, 255 }, { 192, 158, 141, 255 } }
};
float Noise3(Vector3 p) {
    const int x = (int)std::floor(p.x), y = (int)std::floor(p.y), z = (int)std::floor(p.z);
    auto smooth = [](float q) { return q * q * (3 - 2 * q); };
    const float u = smooth(p.x - x), v = smooth(p.y - y), w = smooth(p.z - z);
    auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
    return lerp(lerp(lerp(H(x,y,z),H(x+1,y,z),u),lerp(H(x,y+1,z),H(x+1,y+1,z),u),v),
                lerp(lerp(H(x,y,z+1),H(x+1,y,z+1),u),lerp(H(x,y+1,z+1),H(x+1,y+1,z+1),u),v),w);
}
// Curved tapered bristles, with a darker root and a pale fine tip; two crossed ribbons avoid edge-on disappearance.
void Bristle(MB& mb, Vector3 at, Vector3 direction, float length, float width, float bend, Color root, Color tip, float axialWidth = 1.0f) {
    const Vector3 n = Vector3Normalize(direction);
    const Vector3 tangent = Vector3Normalize(Vector3CrossProduct(n, { 0.15f, 1, 0.3f }));
    const Vector3 bitangent = Vector3Normalize(Vector3CrossProduct(n, tangent));
    const Vector3 mid = Vector3Add(Vector3Add(at, Vector3Scale(n, length * 0.55f)), Vector3Scale(tangent, bend * 0.25f));
    const Vector3 end = Vector3Add(Vector3Add(at, Vector3Scale(n, length)), Vector3Scale(tangent, bend));
    for (Vector3 axis : { tangent, bitangent }) {
        axis.y *= axialWidth;
        Vector3 a = Vector3Add(at, Vector3Scale(axis, width)), b = Vector3Subtract(at, Vector3Scale(axis, width));
        Vector3 c = Vector3Add(mid, Vector3Scale(axis, width * 0.40f)), d = Vector3Subtract(mid, Vector3Scale(axis, width * 0.40f));
        const Color half = Mix(root, tip, 0.55f);
        QuadC(mb, a, b, d, c, root, root, half, half); QuadC(mb, b, a, c, d, root, root, half, half);
        TriC(mb, c, d, end, half, half, tip); TriC(mb, d, c, end, half, half, tip);
    }
}
}

void Renderer::BuildSpiderModels() {
    locSurfaceDetail = GetShaderLocation(lit, "surfaceDetail");
    locSurfaceFur = GetShaderLocation(lit, "surfaceFur");
    lit.locs[SHADER_LOC_MAP_NORMAL] = GetShaderLocation(lit, "texture2");
    constexpr int width = 1024, height = 512;
    for (int form = 0; form < 3; ++form) for (int body = 0; body < 2; ++body) {
        const SpiderPalette& p = palettes[form];
        Color* pixels = (Color*)MemAlloc(width * height * sizeof(Color));
        Color* normals = (Color*)MemAlloc(width * height * sizeof(Color));
        std::vector<float> relief((size_t)width * height), rough((size_t)width * height);
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
            const float u = (x + 0.5f) / width, v = (y + 0.5f) / height;
            // raylib's sphere UVs use Z as the polar axis; sample in 3D to keep the painted detail continuous.
            const Vector3 q = { std::cos(v * 2 * PI) * std::sin(u * PI), std::sin(v * 2 * PI) * std::sin(u * PI), std::cos(u * PI) };
            const float macro = Noise3(Vector3Add(Vector3Scale(q, 9), { 31.0f * form, 9, (float)body * 17 }));
            const float fine = Noise3(Vector3Scale(q, 100)), pores = Noise3(Vector3Scale(q, 260));
            const float dorsal = std::clamp((q.y + 0.1f) * 2.0f, 0.0f, 1.0f);
            Color c = Mix(p.shell, p.jewel, dorsal * (body == 0 ? 0.55f : 0.30f));
            const float wave = std::sin(q.x * (body == 0 ? 18 : 9) + std::fabs(q.z) * 5 + (macro - 0.5f) * 3.4f);
            const float mark = std::clamp((wave - 0.15f) * 1.6f, 0.0f, 1.0f) * dorsal;
            c = Mix(c, p.band, mark * (body == 0 ? 0.67f : 0.30f));
            // Broken cream hairs and freckles break up markings instead of a clean painted stripe.
            if (pores > 0.64f && fine > 0.48f) c = Mix(c, p.pale, 0.38f);
            const float striae = 0.5f + 0.5f * std::sin(q.x * 440 + q.z * 63 + macro * 14);
            c = Shade(c, (0.70f + 0.30f * macro + 0.16f * fine) * (q.y < -0.2f ? 0.65f : 1.0f));
            c = Shade(c, 0.92f + 0.08f * striae);
            const size_t i = (size_t)y * width + x;
            pixels[i] = c;
            relief[i] = 0.45f * fine + 0.28f * pores + 0.12f * striae + 0.10f * macro;
            rough[i] = std::clamp(0.57f + 0.22f * fine + 0.12f * (1 - mark), 0.0f, 1.0f);
        }
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x) {
            auto h = [&](int a, int b) { return relief[(size_t)((b + height) % height) * width + std::clamp(a, 0, width - 1)]; };
            const Vector3 n = Vector3Normalize({ (h(x-1,y)-h(x+1,y))*1.2f, (h(x,y-1)-h(x,y+1))*1.2f, 1 });
            normals[(size_t)y * width + x] = { U8((n.x * 0.5f + 0.5f) * 255), U8((n.y * 0.5f + 0.5f) * 255), U8((n.z * 0.5f + 0.5f) * 255), U8(rough[(size_t)y * width + x] * 255) };
        }
        Image albedo = { pixels, width, height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        Image detail = { normals, width, height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        spiderSkin[form][body] = LoadTextureFromImage(albedo); spiderDetail[form][body] = LoadTextureFromImage(detail);
        UnloadImage(albedo); UnloadImage(detail);
        for (Texture2D* t : { &spiderSkin[form][body], &spiderDetail[form][body] }) { GenTextureMipmaps(t); SetTextureFilter(*t, TEXTURE_FILTER_ANISOTROPIC_4X); SetTextureWrap(*t, TEXTURE_WRAP_REPEAT); }
        Model model = LoadModelFromMesh(GenMeshSphere(0.5f, 40, 64));
        model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = spiderSkin[form][body];
        model.materials[0].maps[MATERIAL_MAP_NORMAL].texture = spiderDetail[form][body];
        (body == 0 ? spiderAbdomen[form] : spiderCarapace[form]) = model;
    }
    spiderOrb = LoadModelFromMesh(GenMeshSphere(0.5f, 16, 24));
    {   // A textured tapered limb, smooth normals and longitudinal grain.
        Image image = GenImageColor(256, 512, WHITE);
        Color* pixels = (Color*)image.data;
        for (int y = 0; y < 512; ++y) for (int x = 0; x < 256; ++x) {
            const float grain = 0.70f + 0.24f * H(x/2, y/3, 5) + 0.06f * std::sin(x * 0.43f + y * 0.07f);
            pixels[y*256+x] = Shade(WHITE, grain);
        }
        spiderLegSkin = LoadTextureFromImage(image); UnloadImage(image); GenTextureMipmaps(&spiderLegSkin); SetTextureFilter(spiderLegSkin, TEXTURE_FILTER_TRILINEAR);
        MB mb;
        for (int k = 0; k < 20; ++k) {
            const float a = k * 2 * PI / 20, b = (k + 1) * 2 * PI / 20;
            mb.Quad({ std::cos(a), 0, std::sin(a) }, { 0.45f*std::cos(a), 1, 0.45f*std::sin(a) }, { 0.45f*std::cos(b), 1, 0.45f*std::sin(b) }, { std::cos(b), 0, std::sin(b) }, WHITE);
        }
        for (size_t i = 0; i < mb.p.size(); i += 3) {
            const Vector3 n = Vector3Normalize({ mb.p[i], 0.40f, mb.p[i+2] });
            mb.n[i]=n.x; mb.n[i+1]=n.y; mb.n[i+2]=n.z;
            mb.t.push_back(std::atan2(mb.p[i+2], mb.p[i])/(2*PI)+0.5f); mb.t.push_back(mb.p[i+1]);
        }
        spiderLeg = LoadModelFromMesh(mb.Build()); spiderLeg.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = spiderLegSkin;
    }
    {   // Dense short coat plus longer guard hairs: visible on the silhouette at gameplay scale.
        MB mb;
        for (int k = 0; k < 2300; ++k) {
            const float y = -0.35f + H(k,3)*1.35f, angle = H(k,7)*2*PI;
            const float r = std::sqrt(std::max(0.0f,1-y*y));
            const Vector3 n = { r*std::cos(angle), y, r*std::sin(angle) };
            const Vector3 at = Vector3Scale(n, 0.501f);
            if (n.x > 0.60f && n.y < 0.45f) continue; // keep the face and neck clear
            const bool guard = k % 6 == 0;
            const float length = guard ? 0.08f+H(k,11)*0.05f : 0.035f+H(k,11)*0.035f;
            Bristle(mb, at, Vector3Add(n, { -0.18f,0.06f,0 }), length, guard ? 0.0029f : 0.0021f, -0.025f*H(k,19), { 61,54,47,255 }, { 173,161,139,255 });
        }
        spiderFuzz = LoadModelFromMesh(mb.Build());
    }
    {   // Reused along each articulated limb; long sensory hairs project beyond the short coat.
        MB mb;
        for (int k=0;k<180;++k) {
            const float y=0.06f+0.87f*H(k,31), angle=2*PI*H(k,37), radius=1-0.55f*y;
            const Vector3 n={std::cos(angle),0.0f,std::sin(angle)};
            Bristle(mb,{radius*n.x,y,radius*n.z},n, k%7==0 ? 1.3f : 0.35f+0.40f*H(k,41),0.028f,-0.04f,{61,54,46,255},{177,163,137,255},0.25f);
        }
        spiderLegFuzz=LoadModelFromMesh(mb.Build());
    }
}

void Renderer::DrawSpider(const Game& g, const Enemy& e, CreatureAnim& s, float sink, float deadT) {
    const bool ruins=world::Ruins(g.depth);
    if(ruins&&!shadowPass){float fill=0.19f;SetShaderValue(lit,locEnemyFill,&fill,SHADER_UNIFORM_FLOAT);}
    const int form = std::clamp(e.form, 0, 2);
    const SpiderPalette& p = palettes[form];
    const bool dead = deadT >= 0, held = e.freezeT > 0 || e.stunT > 0;
    const bool flash = e.hurtT > 0;
    const Color tint = flash ? Color{ 255, 180, 170, 255 } : e.freezeT > 0 ? Color{ 170, 220, 255, 255 } : WHITE;
    auto Colour = [&](Color c) { return flash ? Mix(c, tint, 0.70f) : e.freezeT > 0 ? Mix(c, tint, 0.65f) : c; };
    auto Detail = [&](float value) { if (!shadowPass) SetShaderValue(lit, locSurfaceDetail, &value, SHADER_UNIFORM_FLOAT); };
    auto Fur = [&](float value) { if (!shadowPass) SetShaderValue(lit, locSurfaceFur, &value, SHADER_UNIFORM_FLOAT); };
    auto Gloss = [&](float value) { if (!shadowPass) SetShaderValue(lit, locSurfaceGloss, &value, SHADER_UNIFORM_FLOAT); };
    const float sc = e.scale;
    const float curl = dead ? std::clamp(deadT * 3.0f, 0.0f, 1.0f) : 0;
    const float rear = !dead && e.ai == Enemy::Windup ? std::clamp(s.t * 3.0f, 0.0f, 1.0f) : 0;
    const float pitch = rear * 0.30f - (!dead && e.ai == Enemy::Lunge ? 0.13f : 0);
    const Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    Matrix pose = MatrixMultiply(MatrixMultiply(MatrixTranslate(0, -0.28f, 0), MatrixRotateX(curl * PI)), MatrixTranslate(0, 0.28f + std::sin(curl * PI) * 0.18f, 0));
    pose = MatrixMultiply(pose, MatrixRotateZ(pitch));
    const Matrix root = MatrixMultiply(MatrixMultiply(MatrixMultiply(pose, MatrixScale(sc, sc, sc)), MatrixRotateY(e.facing > 0 ? -0.24f : PI + 0.24f)), MatrixTranslate(feet.x, feet.y - sink, feet.z));
    auto Ell = [&](Model& model, Vector3 c, Vector3 r, Color col, Vector3 rot = { 0, 0, 0 }) {
        const Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(2 * r.x, 2 * r.y, 2 * r.z), MatrixRotateXYZ(rot)), MatrixTranslate(c.x, c.y, c.z)), root);
        Part(model, m, col);
    };
    auto Limb = [&](Vector3 a, Vector3 b, float radius, Color col) {
        const Vector3 d = Vector3Subtract(b, a); const float len = Vector3Length(d);
        if (len < 0.0001f) return;
        const Matrix r = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 0, 1, 0 }, Vector3Scale(d, 1.0f / len)));
        const Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(radius, len, radius), r), MatrixTranslate(a.x, a.y, a.z)), root);
        Part(spiderLeg, m, Colour(col));
        if (!shadowPass && radius > 0.009f) {
            Gloss(0); Fur(0.75f); Part(spiderLegFuzz, m, Colour(Mix(p.pale, WHITE, 0.20f))); Fur(0); Gloss(0.12f);
        }
    };
    const float breath = dead || held ? 1.0f : 1 + 0.012f * std::sin(g.time * 2.2f + e.uid);
    const float bodyBob = !dead && s.cur == 1 ? 0.008f * std::sin(s.t * 20) : 0;
    const Vector3 abdomen = { -0.25f, 0.38f + bodyBob, 0 };
    Gloss(ruins?0.10f:0.26f); Detail(1);
    Ell(spiderAbdomen[form], abdomen, { 0.40f * breath, 0.28f * breath, 0.31f }, tint, { 0, 0, -0.07f });
    if(ruins)Gloss(0.38f);
    Ell(spiderCarapace[form], { 0.25f, 0.30f + bodyBob, 0 }, { 0.285f, 0.205f, 0.235f }, tint);
    Detail(0); Gloss(0); Fur(0.85f);
    if (!shadowPass) Ell(spiderFuzz, abdomen, { (ruins?0.394f:0.40f) * breath, (ruins?0.274f:0.28f) * breath, ruins?0.304f:0.31f }, Colour(ruins?Mix(p.shell,p.pale,0.43f):Mix(p.pale,WHITE,0.35f)), { 0, 0, -0.07f });
    if (!shadowPass) Ell(spiderFuzz, { 0.25f, 0.30f + bodyBob, 0 }, { 0.285f, 0.205f, 0.235f }, Colour(ruins?Mix(p.shell,p.pale,0.43f):Mix(p.pale,WHITE,0.35f)));
    Fur(0);
    // Two small spinnerets; no tail or antennae.
    for (int side : { -1, 1 }) Ell(spiderOrb, { -0.64f, 0.28f, side * 0.055f }, { 0.045f, 0.035f, 0.035f }, Colour(Shade(p.shell, 0.6f)));
    Gloss(0.12f);
    const float phase = s.t * 10.0f;
    const float gait = !dead && !held && s.cur == 1 ? std::min(1.0f, std::fabs(e.vel.x) / 90.0f) : 0;
    const float spread[4] = { 0.44f, 0.21f, -0.22f, -0.47f };
    const float reach[4] = { 0.68f, 0.29f, -0.38f, -0.78f };
    for (int sd : { -1, 1 }) for (int k = 0; k < 4; ++k) {
        const float side = (float)sd, ph = phase + k * PI * 0.75f + (sd > 0 ? PI : 0);
        const float stride = 0.10f * gait * std::sin(ph), lift = 0.10f * gait * std::max(0.0f, std::cos(ph));
        const float hipX = 0.36f - k * 0.10f;
        const Vector3 hip = { hipX, 0.29f + bodyBob, side * 0.14f };
        Vector3 knee = { hipX + spread[k] * (1 - curl * 0.7f), 0.51f + 0.04f * (k == 1 || k == 2) + lift * 0.25f, side * (0.46f - 0.20f * curl) };
        Vector3 ankle = { hipX + reach[k] * (1 - curl * 0.8f) + stride, 0.18f + lift + 0.27f * curl, side * (0.75f - 0.56f * curl) };
        Vector3 foot = { ankle.x + (k < 2 ? 0.07f : -0.07f), 0.018f + lift + 0.45f * curl, side * (0.86f - 0.73f * curl) };
        if (k == 0) { knee.y += rear * 0.14f; ankle.y += rear * 0.30f; foot.y += rear * 0.42f; }
        const float radius = (ruins?0.041f:0.044f) - k * 0.002f;
        if(ruins) {
            Ell(spiderOrb,hip,{radius*1.6f,radius*1.2f,radius*1.2f},Colour(Shade(p.shell,0.74f)));
            Ell(spiderOrb,Vector3Lerp(hip,knee,0.25f),{radius*1.5f,radius*1.1f,radius},Colour(p.shell));
        }
        Limb(hip, knee, radius, p.shell);
        const Vector3 bandStart = Vector3Lerp(knee, ankle, 0.66f);
        Limb(knee, bandStart, radius * 0.82f, Mix(p.shell, p.jewel, 0.36f));
        Limb(bandStart, ankle, radius * 0.50f, Mix(p.shell, p.band, 0.48f));
        Limb(ankle, foot, radius * 0.42f, Shade(p.shell, 0.6f));
        Ell(spiderOrb, knee, { radius * 0.68f, radius * 0.68f, radius * 0.68f }, Colour(Mix(p.shell, p.band, 0.35f)));

    }
    // Paired pedipalps and curved chelicerae sit below a compact eight-eye cluster.
    for (int sd : { -1, 1 }) {
        const float side = (float)sd;
        const Vector3 palpA = { 0.46f, 0.23f, side * 0.15f }, palpB = { 0.57f, 0.18f, side * 0.20f }, palpC = { 0.64f, 0.13f + rear * 0.04f, side * 0.12f };
        Limb(palpA, palpB, 0.028f, Mix(p.shell, p.band, 0.35f)); Limb(palpB, palpC, 0.020f, p.shell);
        Ell(spiderOrb, { 0.48f, 0.22f, side * 0.065f }, { 0.072f, 0.070f, 0.048f }, Colour(p.shell));
        Limb({ 0.52f, 0.20f, side * 0.065f }, { 0.56f, 0.12f, side * 0.055f }, 0.022f, { 49, 35, 27, 255 });
        Limb({ 0.56f, 0.12f, side * 0.055f }, { 0.53f, 0.085f, side * 0.025f }, 0.012f, { 25, 23, 22, 255 });
        const Vector3 eyes[4] = { { 0.506f, 0.349f, side * 0.072f }, { 0.473f, 0.385f, side * 0.133f }, { 0.409f, 0.401f, side * 0.17f }, { 0.432f, 0.311f, side * 0.208f } };
        Gloss(0.85f);
        for (int k = 0; k < 4; ++k) {
            const float r = k == 0 ? 0.033f : 0.020f;
            Ell(spiderOrb, eyes[k], { r * 1.22f, r * 1.12f, r * 1.22f }, Colour(Mix(p.shell, p.band, 0.25f)));
            const Vector3 eye = Vector3Add(eyes[k], { 0.008f, 0.006f, side * 0.008f });
            Ell(spiderOrb, eye, { r, r, r }, { 11, 20, 21, 255 });
        }
        Gloss(0.12f);
    }
    if(ruins) {
        // Two hard curved fangs emerge from the softer hairy mouthparts.
        for(int side:{-1,1}) {
            Matrix m=MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(0.034f,0.095f,0.032f),MatrixRotateZ(PI-0.35f)),MatrixTranslate(0.55f,0.12f,side*0.06f)),root);
            Part(ruinsEnemyMesh[5],m,{37,31,23,255});
        }
        if(!shadowPass){float zero=0;SetShaderValue(lit,locEnemyFill,&zero,SHADER_UNIFORM_FLOAT);}
    }
    Gloss(0); // Other creatures keep their existing matte lighting.
    if (!shadowPass && !dead && e.elite) glows.push_back({ Vector3Transform({ 0, 0.35f, 0 }, root), 0.7f * sc, { 255, 190, 70, 45 } });
}
