// Hollowroot - scaled reptile head and limbs, continuous tail, and spear-warrior posing.
#include "R3DInternal.h"

void Renderer::BuildLizardModels() {
    constexpr int w = 1024, h = 512;
    const Color hides[3] = { { 105, 124, 78, 255 }, { 85, 111, 118, 255 }, { 139, 97, 70, 255 } };
    const Color bellies[3] = { { 180, 169, 119, 255 }, { 167, 176, 163, 255 }, { 189, 157, 112, 255 } };
    for (int form = 0; form < 3; ++form)
        for (int belly = 0; belly < 2; ++belly) {
            Color* pixels = (Color*)MemAlloc(w * h * sizeof(Color));
            Color* normals = (Color*)MemAlloc(w * h * sizeof(Color));
            std::vector<float> height((size_t)w * h);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const float u = (x + 0.5f) / w, v = (y + 0.5f) / h;
                    const float sx = u * (belly ? 14 : 48), sy = v * (belly ? 24 : 28);
                    const int cx = (int)std::floor(sx), cy = (int)std::floor(sy);
                    float near1 = 100, near2 = 100, id = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) {
                            const int ix = cx + dx, iy = cy + dy;
                            const float px = ix + 0.5f + (iy & 1) * 0.38f + (H(ix, iy, 9) - 0.5f) * 0.28f;
                            const float py = iy + 0.5f + (H(ix, iy, 17) - 0.5f) * 0.24f;
                            const float d = (sx - px) * (sx - px) + (sy - py) * (sy - py);
                            if (d < near1) {
                                near2 = near1;
                                near1 = d;
                                id = H(ix, iy, 31 + form);
                            } else if (d < near2)
                                near2 = d;
                        }
                    const float gap = std::sqrt(near2) - std::sqrt(near1);
                    const float raised = std::clamp(gap * 10, 0.0f, 1.0f);
                    const float mottling = VN(u * 23, v * 19, form + 51), fine = H(x, y, 71);
                    Color c = belly ? bellies[form] : hides[form];
                    c = Shade(c, (0.62f + 0.26f * raised) * (0.84f + 0.23f * id) * (0.88f + 0.19f * mottling));
                    if (!belly && mottling < 0.34f) c = Mix(c, Color{ 48, 57, 35, 255 }, 0.28f);
                    if (!belly && id > 0.82f) c = Mix(c, bellies[form], 0.18f);
                    pixels[(size_t)y * w + x] = Shade(c, 0.93f + 0.07f * fine);
                    height[(size_t)y * w + x] = raised * 0.40f + fine * 0.04f + 0.06f * id;
                }
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    auto sample = [&](int a, int b) { return height[(size_t)((b + h) % h) * w + (a + w) % w]; };
                    const Vector3 n =
                        Vector3Normalize({ (sample(x - 1, y) - sample(x + 1, y)) * 1.8f, (sample(x, y - 1) - sample(x, y + 1)) * 1.8f, 1 });
                    normals[(size_t)y * w + x] = { U8((n.x * .5f + .5f) * 255), U8((n.y * .5f + .5f) * 255), U8((n.z * .5f + .5f) * 255),
                                                   195 };
                }
            Image colour = { pixels, w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 },
                  detail = { normals, w, h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
            lizardSkin[form][belly] = LoadTextureFromImage(colour);
            lizardDetail[form][belly] = LoadTextureFromImage(detail);
            UnloadImage(colour);
            UnloadImage(detail);
            for (Texture2D* t : { &lizardSkin[form][belly], &lizardDetail[form][belly] }) {
                GenTextureMipmaps(t);
                SetTextureFilter(*t, TEXTURE_FILTER_ANISOTROPIC_4X);
                SetTextureWrap(*t, TEXTURE_WRAP_REPEAT);
            }
            Model model = LoadModelFromMesh(GenMeshSphere(0.5f, 32, 48));
            model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = lizardSkin[form][belly];
            model.materials[0].maps[MATERIAL_MAP_NORMAL].texture = lizardDetail[form][belly];
            (belly ? lizardBelly[form] : lizardHide[form]) = model;
        }
    { // Smooth connected tube, updated in place for each pose rather than a chain of spheres.
        MB mb;
        constexpr int rings = 32, sides = 20;
        auto point = [](float u, float a) {
            const float r = 0.14f * std::pow(1 - u, 0.85f) + 0.004f;
            return Vector3{ r * std::cos(a), -0.52f * u + 0.10f * u * u + r * std::sin(a), -0.12f - 1.15f * u };
        };
        for (int i = 0; i < rings; ++i)
            for (int k = 0; k < sides; ++k) {
                const float u = i / (float)rings, v = (i + 1) / (float)rings, a = k * 2 * PI / sides, b = (k + 1) * 2 * PI / sides;
                mb.Quad(point(u, a), point(v, a), point(v, b), point(u, b), WHITE);
                const float uv[12] = { u, k / (float)sides, v, k / (float)sides,       v, (k + 1) / (float)sides,
                                       u, k / (float)sides, v, (k + 1) / (float)sides, u, (k + 1) / (float)sides };
                mb.t.insert(mb.t.end(), uv, uv + 12);
            }
        lizardTail = LoadModelFromMesh(mb.Build());
    }
    lizardTooth = LoadModelFromMesh(GenMeshCone(0.5f, 1, 12));

    // Monitor-lizard anatomy: one continuous angular skull and a tapered mandible, no separate oval bill.
    struct Section {
        float z, width, center, height;
    };
    const Section skull[] = { { -0.190f, 0.002f, 0.085f, 0.002f }, { -0.145f, 0.070f, 0.095f, 0.079f }, { -0.080f, 0.105f, 0.102f, 0.103f },
                              { -0.005f, 0.112f, 0.083f, 0.086f }, { 0.065f, 0.088f, 0.065f, 0.065f },  { 0.140f, 0.072f, 0.048f, 0.046f },
                              { 0.220f, 0.055f, 0.036f, 0.034f },  { 0.275f, 0.043f, 0.033f, 0.028f },  { 0.310f, 0.018f, 0.031f, 0.018f },
                              { 0.318f, 0.002f, 0.031f, 0.002f } };
    const Section jaw[] = { { -0.092f, 0.004f, -0.015f, 0.004f }, { -0.050f, 0.078f, -0.021f, 0.037f }, { 0.015f, 0.091f, -0.020f, 0.033f },
                            { 0.095f, 0.076f, -0.013f, 0.027f },  { 0.180f, 0.057f, -0.005f, 0.021f },  { 0.260f, 0.040f, 0.000f, 0.015f },
                            { 0.295f, 0.016f, 0.006f, 0.011f },   { 0.301f, 0.002f, 0.008f, 0.002f } };
    auto buildHead = [&](const Section* profile, int count) {
        MB mb;
        auto shape = [&](float u, float angle) {
            const float t = std::clamp(u, 0.0f, 1.0f) * (count - 1);
            const int i = std::min(count - 2, (int)t);
            const float blend = t - i;
            auto lerp = [&](float a, float b) { return a + (b - a) * blend; };
            const float x = std::cos(angle), y = std::sin(angle);
            return Vector3{ std::copysign(std::pow(std::fabs(x), 0.83f), x) * lerp(profile[i].width, profile[i + 1].width),
                            lerp(profile[i].center, profile[i + 1].center) +
                                std::copysign(std::pow(std::fabs(y), 0.87f), y) * lerp(profile[i].height, profile[i + 1].height),
                            lerp(profile[i].z, profile[i + 1].z) };
        };
        constexpr int rings = 64, sides = 40;
        for (int i = 0; i < rings; ++i)
            for (int k = 0; k < sides; ++k) {
                const float u = i / (float)rings, v = (i + 1) / (float)rings, a = k * 2 * PI / sides, b = (k + 1) * 2 * PI / sides;
                const size_t first = mb.p.size() / 3;
                mb.Quad(shape(u, a), shape(u, b), shape(v, b), shape(v, a), WHITE);
                const float uv[12] = { u, k / (float)sides, u, (k + 1) / (float)sides, v, (k + 1) / (float)sides,
                                       u, k / (float)sides, v, (k + 1) / (float)sides, v, k / (float)sides };
                mb.t.insert(mb.t.end(), uv, uv + 12);
                for (size_t j = first; j < mb.p.size() / 3; ++j) {
                    const float q = mb.t[j * 2], angle = mb.t[j * 2 + 1] * 2 * PI;
                    const Vector3 da = Vector3Subtract(shape(q, angle + 0.002f), shape(q, angle - 0.002f));
                    const Vector3 du = Vector3Subtract(shape(q + 0.001f, angle), shape(q - 0.001f, angle));
                    const Vector3 n = Vector3Normalize(Vector3CrossProduct(da, du));
                    mb.n[j * 3] = n.x;
                    mb.n[j * 3 + 1] = n.y;
                    mb.n[j * 3 + 2] = n.z;
                }
            }
        return LoadModelFromMesh(mb.Build());
    };
    for (int form = 0; form < 3; ++form) {
        lizardHead[form] = buildHead(skull, (int)(sizeof(skull) / sizeof(skull[0])));
        lizardJaw[form] = buildHead(jaw, (int)(sizeof(jaw) / sizeof(jaw[0])));
        for (Model* model : { &lizardHead[form], &lizardJaw[form] }) {
            model->materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = lizardSkin[form][0];
            model->materials[0].maps[MATERIAL_MAP_NORMAL].texture = lizardDetail[form][0];
        }
    }
}

void Renderer::DrawLizardRig(const Game& g, const Enemy& e, CreatureAnim& s, float sink) {
    const int form = std::clamp(e.form, 0, 2);
    const bool dead = s.cur == HeroAnimId("Death01"), flash = e.hurtT > 0;
    const Color tint = flash ? Color{ 255, 193, 178, 255 } : e.freezeT > 0 ? Color{ 170, 217, 255, 255 } : WHITE;
    const float sc = 0.98f * e.scale; // fourteen percent taller, a little broader across the torso
    const Vector3 feet = W(e.box.x + e.box.w / 2, e.box.y + e.box.h);
    const float yaw = ((e.facing > 0 ? -18.0f : 198.0f) + 90) * DEG2RAD;
    const Matrix root = MatrixMultiply(MatrixMultiply(MatrixScale(sc * 1.04f, sc, sc * 1.03f), MatrixRotateY(yaw)),
                                       MatrixTranslate(feet.x, feet.y - sink, feet.z));
    HumanPose(goblinH, s, dead ? 0.0f : 0.18f, world::Ruins(g.depth) ? 2 : 0);
    if (!world::Ruins(g.depth) && !goblinH.m.empty()) {
        Model& body = goblinH.m[0];
        int skinMaterial = -1;
        for (int i = 0; i < body.materialCount; ++i) {
            const Color c = body.materials[i].maps[MATERIAL_MAP_DIFFUSE].color;
            if (c.g > c.r * 1.15f && c.g > c.b * 1.15f) {
                skinMaterial = i;
                break;
            }
        }
        MaterialMap original{};
        if (skinMaterial >= 0) {
            MaterialMap& map = body.materials[skinMaterial].maps[MATERIAL_MAP_DIFFUSE];
            original = map;
            map.texture = lizardSkin[form][0];
            map.color = WHITE;
        }
        Part(body, root, flash ? tint : e.freezeT > 0 ? tint : Color{ 235, 240, 228, 255 });
        // The shared goblin model keeps its original materials after this lizard is drawn.
        if (skinMaterial >= 0) body.materials[skinMaterial].maps[MATERIAL_MAP_DIFFUSE] = original;
    }
    if (world::Ruins(g.depth)) DrawRuinsBody(true, root, tint, form);
    auto Material = [&](float detail, float gloss) {
        if (!shadowPass) {
            SetShaderValue(lit, locSurfaceDetail, &detail, SHADER_UNIFORM_FLOAT);
            SetShaderValue(lit, locSurfaceGloss, &gloss, SHADER_UNIFORM_FLOAT);
        }
    };
    auto Ell = [&](Model& model, Matrix parent, Vector3 at, Vector3 radius, Color c, Vector3 rot = Vector3{}) {
        const Matrix m =
            MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(radius.x * 2, radius.y * 2, radius.z * 2), MatrixRotateXYZ(rot)),
                                          MatrixTranslate(at.x, at.y, at.z)),
                           parent);
        Part(model, m, c);
    };
    auto Bone = [&](const char* name) {
        const int i = HeroBone(name);
        return i >= 0 ? MatrixMultiply(HMat(goblinH.world[i]), root) : root;
    };
    const int head = HeroBone("Head"), pel = HeroBone("pelvis"), spine = HeroBone("spine_03"), hand = HeroBone("hand_r");
    Material(1, 0.28f);
    if (head >= 0) {
        const Matrix hm = Bone("Head");
        Part(lizardHead[form], hm, tint);
        Part(lizardJaw[form], hm, tint);
        // Jaw hinge and restrained supraorbital ridges blend into the narrower skull.
        for (int sd : { -1, 1 }) {
            const float side = (float)sd;
            Ell(lizardHide[form], hm, { side * 0.087f, 0.030f, -0.007f }, { 0.035f, 0.057f, 0.063f }, tint, { 0, side * 0.2f, 0 });
            Ell(lizardHide[form], hm, { side * 0.087f, 0.142f, 0.003f }, { 0.041f, 0.018f, 0.055f }, tint, { 0, 0, side * 0.14f });
        }
        Material(0, 0.65f);
        for (int sd : { -1, 1 }) {
            const float side = (float)sd;
            Ell(spiderOrb, hm, { side * 0.108f, 0.124f, 0.011f }, { 0.014f, 0.013f, 0.020f }, { 157, 131, 53, 255 });
            Ell(spiderOrb, hm, { side * 0.120f, 0.124f, 0.015f }, { 0.003f, 0.011f, 0.007f }, { 12, 16, 10, 255 });
            Ell(spiderOrb, hm, { side * 0.043f, 0.055f, 0.257f }, { 0.009f, 0.005f, 0.011f }, { 31, 35, 24, 255 });
            // A slim mouth line follows the tapered jaw rather than a broad light-coloured lower bill.
            const Vector3 points[4] = { { side * 0.106f, 0.008f, 0.010f },
                                        { side * 0.078f, 0.009f, 0.100f },
                                        { side * 0.056f, 0.010f, 0.195f },
                                        { side * 0.032f, 0.013f, 0.278f } };
            for (int k = 0; k < 3; ++k) {
                const Vector3 d = Vector3Subtract(points[k + 1], points[k]), c = Vector3Lerp(points[k], points[k + 1], 0.5f);
                const Matrix r = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 0, 1, 0 }, Vector3Normalize(d)));
                const Matrix m = MatrixMultiply(
                    MatrixMultiply(MatrixMultiply(MatrixScale(0.004f, Vector3Length(d), 0.004f), r), MatrixTranslate(c.x, c.y, c.z)), hm);
                Part(spiderOrb, m, { 32, 37, 25, 255 });
            }
        }
        Material(1, 0.22f);
        Ell(lizardBelly[form], hm, { 0, -0.060f, -0.032f }, { 0.065f, 0.030f, 0.090f }, tint);
    }

    // Scaled neck and forearms retain the warrior's leather clothing and the original skeletal animations.
    Ell(lizardHide[form], Bone("neck_01"), { 0, 0.055f, 0 }, { 0.095f, 0.14f, 0.10f }, tint);
    for (const char* side : { "l", "r" }) {
        const std::string elbowName = std::string("lowerarm_") + side, handName = std::string("hand_") + side;
        const int a = HeroBone(elbowName.c_str()), b = HeroBone(handName.c_str());
        if (a < 0 || b < 0) continue;
        Vector3 from = goblinH.world[a].translation, to = goblinH.world[b].translation, d = Vector3Subtract(to, from);
        const float length = Vector3Length(d);
        if (length < 0.0001f) continue;
        const Matrix rotation = QuaternionToMatrix(QuaternionFromVector3ToVector3({ 0, 1, 0 }, Vector3Normalize(d)));
        const Vector3 mid = Vector3Lerp(from, to, 0.52f);
        Matrix m = MatrixMultiply(
            MatrixMultiply(MatrixMultiply(MatrixScale(0.115f, length * 0.92f, 0.125f), rotation), MatrixTranslate(mid.x, mid.y, mid.z)),
            root);
        if (!world::Ruins(g.depth)) Part(lizardHide[form], m, tint);
    }
    if (spine >= 0 && pel >= 0)
        for (int k = 0; k < 7; ++k) {
            Vector3 c = Vector3Lerp(goblinH.world[spine].translation, goblinH.world[pel].translation, k / 7.0f);
            c.z -= 0.145f;
            Ell(lizardHide[form], root, c, { 0.035f, 0.075f - k * 0.004f, 0.065f }, tint, { -0.48f, 0, 0 });
        }
    if (pel >= 0) {
        Mesh& mesh = lizardTail.meshes[0];
        const float sway = dead ? 0 : std::sin(g.time * 2.1f + e.uid) * (std::fabs(e.vel.x) > 10 ? 0.22f : 0.10f);
        for (int i = 0; i < mesh.vertexCount; ++i) {
            const float u = mesh.texcoords[i * 2], angle = mesh.texcoords[i * 2 + 1] * 2 * PI;
            const float radius = 0.14f * std::pow(1 - u, 0.85f) + 0.004f;
            mesh.vertices[i * 3] = std::cos(angle) * radius + sway * u * u;
            mesh.vertices[i * 3 + 1] = -0.52f * u + 0.10f * u * u + std::sin(angle) * radius;
            mesh.vertices[i * 3 + 2] = -0.12f - 1.15f * u;
            const float dr = -0.119f * std::pow(std::max(0.001f, 1 - u), -0.15f);
            const float slope = (dr + std::sin(angle) * (-0.52f + 0.20f * u) + std::cos(angle) * 2 * sway * u) / 1.15f;
            const Vector3 n = Vector3Normalize({ std::cos(angle), std::sin(angle), slope });
            mesh.normals[i * 3] = n.x;
            mesh.normals[i * 3 + 1] = n.y;
            mesh.normals[i * 3 + 2] = n.z;
        }
        UpdateMeshBuffer(mesh, 0, mesh.vertices, mesh.vertexCount * 3 * (int)sizeof(float), 0);
        UpdateMeshBuffer(mesh, 2, mesh.normals, mesh.vertexCount * 3 * (int)sizeof(float), 0);
        lizardTail.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = lizardSkin[form][0];
        lizardTail.materials[0].maps[MATERIAL_MAP_NORMAL].texture = lizardDetail[form][0];
        Part(lizardTail, Bone("pelvis"), tint);
    }
    if (world::Ruins(g.depth)) {
        Material(1, 0.16f);
        if (!shadowPass) {
            float fill = 0.10f;
            SetShaderValue(lit, locEnemyFill, &fill, SHADER_UNIFORM_FLOAT);
        }
        // Scaled wrists and palms grow into three long grasping digits, with curved horn claws.
        for (const char* side : { "l", "r" }) {
            std::string name = std::string("hand_") + side;
            if (HeroBone(name.c_str()) < 0) continue;
            Matrix hm = Bone(name.c_str());
            Ell(lizardHide[form], hm, { 0, 0.025f, 0.025f }, { 0.048f, 0.075f, 0.048f }, tint);
            for (int k = 0; k < 3; ++k) {
                float x = (k - 1) * 0.027f;
                Ell(lizardHide[form], hm, { x, 0.075f, 0.035f }, { 0.017f, 0.056f, 0.018f }, tint, { 0, 0, (k - 1) * 0.12f });
                Ell(lizardHide[form], hm, { x, 0.105f, 0.058f }, { 0.014f, 0.027f, 0.024f }, tint, { -0.55f, 0, 0 });
                Ell(ruinsEnemyMesh[5], hm, { x, 0.115f, 0.078f }, { 0.024f, 0.054f, 0.022f }, { 77, 71, 49, 255 }, { -0.8f, 0, 0 });
            }
            std::string foot = std::string("foot_") + side;
            if (HeroBone(foot.c_str()) >= 0) {
                Matrix fm = Bone(foot.c_str());
                Ell(lizardHide[form], fm, { 0, 0.01f, 0.09f }, { 0.065f, 0.07f, 0.16f }, tint);
                for (int k = 0; k < 3; ++k) {
                    float x = (k - 1) * 0.044f;
                    Ell(lizardHide[form], fm, { x, 0, 0.20f }, { 0.026f, 0.035f, 0.075f }, tint);
                    Ell(ruinsEnemyMesh[5], fm, { x, -0.005f, 0.26f }, { 0.032f, 0.105f, 0.032f }, { 79, 72, 47, 255 }, { PI / 2, 0, 0 });
                }
            }
        }
        // Throat folds, collar and shoulder straps bridge the reptile neck into fitted equipment.
        for (int k = 0; k < 5; ++k)
            Ell(lizardBelly[form], Bone("neck_01"), { 0, 0.015f + k * 0.034f, 0.078f }, { 0.076f, 0.022f, 0.028f }, tint);
        Material(0, 0);
        if (spine >= 0)
            for (int sd : { -1, 1 }) {
                Matrix cm = Bone("spine_03");
                Ell(ruinsEnemyMesh[0], cm, { sd * 0.14f, 0.03f, 0.04f }, { 0.09f, 0.055f, 0.20f }, { 73, 62, 43, 255 },
                    { 0, 0, -sd * 0.3f });
                for (int k = 0; k < 3; ++k)
                    Ell(spiderOrb, cm, { sd * 0.14f, -0.015f, 0.13f - k * 0.07f }, { 0.012f, 0.012f, 0.012f }, { 151, 127, 79, 255 });
            }
        if (!shadowPass) {
            float zero = 0;
            SetShaderValue(lit, locEnemyFill, &zero, SHADER_UNIFORM_FLOAT);
        }
    }
    Material(0, 0);
    if (!dead && sink == 0 && hand >= 0 && !(e.ai == Enemy::Recover && s.cur == HeroAnimId("Spell_Simple_Shoot"))) {
        const Vector3 hp = goblinH.world[hand].translation;
        Vector3 dir = e.ai == Enemy::Windup && e.bstate == 0                ? Vector3{ 0, 0.25f, 1 }
                      : e.bstate == 1 || s.cur == HeroAnimId("Punch_Cross") ? Vector3{ 0, -0.05f, 1 }
                                                                            : Vector3{ 0, 1, 0.5f };
        const Vector3 wd = Vector3Normalize(Vector3Subtract(Vector3Transform(Vector3Add(hp, dir), root), Vector3Transform(hp, root)));
        const Vector3 wb = Vector3Subtract(Vector3Transform(hp, root), Vector3Scale(wd, 0.55f * e.scale));
        DrawSpear(wb, wd, 1.55f * e.scale, { 103, 77, 49, 255 });
    }
    if (!shadowPass && !dead && e.elite) glows.push_back({ Vector3Transform({ 0, 0.8f, 0 }, root), 0.9f * e.scale, { 255, 200, 60, 55 } });
}
