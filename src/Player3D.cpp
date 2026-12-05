#include "R3DInternal.h"

// Hollowroot - detailed 3D hero: smooth sculpted body parts, two-bone limbs, cloth cape (verlet).
// Included at the end of Render3D.cpp (shares its mesh helpers).


// Inventory equipment, built once and shared by both animated hero renderers.
namespace {
MB HelmetMesh(int tier) {
    MB m;
    const Color leather={107,61,34,255}, iron={117,133,145,255}, gold={203,153,65,255};
    Color shell=tier==0?leather:tier==1?iron:Color{77,91,107,255};
    Color trim=tier==0?Shade(leather,0.68f):tier==1?Shade(iron,1.23f):gold;
    Loft(m,{{0,.102f,.113f},{.012f,.104f,.115f},{.046f,.099f,.109f},
        {.082f,.080f,.088f},{.108f,.042f,.047f},{.115f,.007f,.009f}},
        [&](int row,float side){return row==0?trim:Shade(shell,0.93f+0.07f*side);},false,true);
    for(int side:{-1,1}) {
        Ellipsoid(m,{side*.090f,-.027f,-.001f},{.019f,tier==0?.050f:.061f,.062f},shell,7,12);
        for(int j=0;j<5;++j) {
            float a=(j+.5f)*PI/5;
            Ellipsoid(m,{side*.104f*std::sin(a),.009f,.116f*std::cos(a)},
                {.004f,.003f,.004f},tier==0?Color{195,150,91,255}:trim,4,6);
        }
    }
    if(tier==1) {
        Tube(m,{{0,.003f,-.112f},{0,.084f,-.087f},{0,.118f,0},{0,.084f,.087f},{0,.008f,.115f},{0,-.055f,.124f}},
            {.006f,.009f,.010f,.009f,.013f,.009f},8,trim,0);
    }
    if(tier==2) {
        // The gap between brow and faceplate is an open eye slit.
        Loft(m,{{-.117f,.062f,.084f},{-.092f,.084f,.118f},{-.043f,.103f,.137f},{-.017f,.105f,.132f}},
            [&](int row,float){return row==0||row==3?trim:shell;},true,false);
        m.BoxAt({0,-.030f,.137f},{.010f,.058f,.009f},trim);
        for(int k=0;k<6;++k) {
            float u=k/5.f;
            Ellipsoid(m,{0,.130f+.024f*std::sin(u*PI)-.053f*u,-.12f*u},
                {.023f-.008f*u,.048f-.012f*u,.041f},Shade(Color{174,39,40,255},1.f-.27f*u),7,10);
        }
    }
    return m;
}

MB SwordMesh(int tier) {
    MB m;
    const Color steel=tier==0?Color{153,158,155,255}:tier==1?Color{188,205,214,255}:Color{62,77,96,255};
    const Color guard=tier==0?Color{111,111,101,255}:Color{204,157,68,255};
    const float length=.57f+.10f*tier, width=.034f+.007f*tier;
    LimbMesh(m,.13f,.018f,.017f,{86,55,36,255},{59,42,33,255});
    for(int i=0;i<6;++i) m.Prism({0,-.014f-i*.021f,0},.019f,.019f,.005f,8,tier==1?guard:Color{105,77,56,255});
    Ellipsoid(m,{0,.021f,0},{.025f,.030f,.026f},guard,7,10);
    for(int side:{-1,1}) {
        Tube(m,{{0,-.14f,0},{0,-.142f,side*.058f},{0,-.14f-.020f*tier,side*(.085f+.017f*tier)}},
            {.023f,.016f,.009f},8,guard,0);
    }
    float sections[]={0,.10f,.74f,.88f,1};
    float widths[]={.77f,1,.81f,.62f,.012f};
    GridSurf(m,4,8,[&](int i,int j){
        const float z[]={0,.67f,1,.67f,0,-.67f,-1,-.67f};
        const float x[]={.73f,1,0,-1,-.73f,-1,0,1};
        return Vector3{x[j]*.011f*widths[i],-.15f-sections[i]*length,z[j]*width*widths[i]};
    },[&](int,int j){return Shade(steel,j==2||j==6?1.30f:.91f);},
    [&](int i){return Vector3{0,-.15f-sections[i]*length,0};});
    if(tier==2) {
        Ellipsoid(m,{0,-.143f,0},{.030f,.034f,.031f},{185,33,47,255},7,10);
        for(int side:{-1,1}) for(int k=0;k<4;++k) {
            float y=-.25f-.085f*k;
            Tube(m,{{side*.012f,y,-.014f},{side*.012f,y-.025f,.009f},{side*.012f,y-.042f,0}},
                {.0035f,.004f,.003f},5,{76,223,235,255},0);
        }
    }
    return m;
}

MB BowMesh(int tier) {
    MB m;
    Color wood=tier==0?Color{183,133,74,255}:tier==1?Color{111,70,43,255}:Color{71,54,45,255};
    for(int side:{-1,1}) {
        const float y[]={0,.087f,.19f,.29f,.365f,.42f};
        const float x[]={0,.009f,.011f,-.021f,-.069f-.019f*tier,-.09f};
        const float radius[]={.020f,.018f,.018f+.003f*tier,.014f+.003f*tier,.010f,.005f};
        std::vector<Vector3> limb;
        for(int j=0;j<6;++j) limb.push_back({x[j],side*y[j],0});
        Tube(m,limb,std::vector<float>(radius,radius+6),10,wood,0);
        if(tier==2) Tube(m,{limb[4],limb[5]},{.012f,.006f},8,{220,205,164,255},0);
        if(tier) for(int j:{1,3}){
            Vector3 at=limb[j],end=Vector3Lerp(at,limb[j+1],.15f);
            Tube(m,{at,end},{radius[j]+.003f,radius[j]+.003f},8,
                tier==1?Color{139,149,148,255}:Color{211,165,71,255},0);
        }
    }
    for(int i=0;i<7;++i) m.Prism({0,-.051f+i*.015f,0},.022f,.022f,.014f,10,
        tier==2?Color{67,97,66,255}:Color{115,78,47,255});
    return m;
}
}

// Painted garment patterns. U runs from the center front around either side;
// V runs from hem to collar (or sole to cuff). Both halves share the same map.
namespace {
float Fraction(float x) { return x-std::floor(x); }
Color ChestPattern(int tier,float u,float v,float grain) {
    Color c;
    if (tier==0) {
        float slash=std::fabs(Fraction(u*6+v*5)-.5f);
        float back=std::fabs(Fraction(u*6-v*5)-.5f);
        float pad=std::min(1.f,11.f*std::min(slash,back));
        c=Shade({147,89,44,255},(.66f+.36f*pad)*grain);
        if(u<.045f) c=Shade({94,56,32,255},grain);
        if(u<.065f && std::fabs(Fraction(v*6)-.5f)<.055f) c={191,150,80,255};
    } else if(tier==1) {
        float row=std::floor(v*34);
        float x=Fraction(u*22+.5f*std::fmod(row,2.f))-.5f;
        float y=Fraction(v*34)-.5f;
        float ring=std::hypot((x+y*.26f)*2.28f,y*1.85f);
        float wire=std::clamp(1.f-std::fabs(ring-.76f)*4.5f,0.f,1.f);
        c=Mix({54,60,61,255},{179,184,177,255},wire*(.72f-.38f*y));
        c=Shade(c,grain);
    } else {
        float row=std::floor(v*14);
        float x=Fraction(u*11+.5f*std::fmod(row,2.f))-.5f;
        float y=Fraction(v*14);
        float lip=Fraction(y-.72f*std::fabs(x));
        c=Shade({149,164,177,255},grain*(.58f+.43f*lip+.16f*(.5f-x)));
        if(lip>.89f)c={196,202,198,255};
        if(v>.85f-.10f*std::min(1.f,u*5)) c={46,62,88,255};
        float gem=u/.10f+std::fabs(v-.79f)/.086f;
        if(gem<1.18f)c=gem>1?Color{224,169,66,255}:Shade(Color{45,147,209,255},1.12f-.42f*gem);
    }
    if(v<.038f || v>.955f) c=Shade(tier==2?Color{201,154,68,255}:Color{91,59,39,255},grain);
    return c;
}
Color BootPattern(int tier,float u,float v,float grain) {
    const Color gold={206,159,70,255}, iron={146,160,166,255};
    float crease=.93f+.07f*std::cos(v*51+2.6f*std::sin(u*8));
    Color c=Shade(tier==0?Color{146,91,52,255}:Color{93,61,38,255},grain*crease);
    if(tier && v>.27f && u<.58f && v<.92f-.09f*u) {
        float edge=.55f-.12f*std::sin(v*PI);
        if(u<edge) c=Shade(tier==1?iron:Color{139,150,161,255},grain*(1.15f-.48f*u));
        if(tier==2 && (std::fabs(u-edge)<.034f || u<.028f)) c=gold;
    }
    if(tier==2 && v<.27f && u<.60f) {
        float lip=Fraction((v+u*.04f)*17);
        c=lip>.80f?gold:Shade(iron,.78f+.22f*lip);
    }
    for(float band:{.34f,.66f,.88f}){
        float dist=std::fabs(v-band-.022f*u);
        if(dist<(tier?.027f:.014f)) {
            c=Shade(tier==2?gold:Color{74,47,29,255},grain);
            if(tier && std::fabs(u-.46f)<.071f && (dist>.015f || std::fabs(u-.46f)>.045f))c=gold;
        }
    }
    if(v>.94f)c=Shade(tier==2?gold:Color{99,63,39,255},grain);
    if(v<.032f)c={59,45,34,255};
    return c;
}
MB ShoulderPlate() {
    MB m;
    for(int i=0;i<3;++i) {
        float y=.063f-.036f*i,r=1.f-.08f*i;
        Ellipsoid(m,{0,y,0},{.132f*r,.064f,.138f*r},{176,121,48,255},7,14,{97,73,42,255});
        Ellipsoid(m,{0,y+.012f,-.002f},{.127f*r,.065f,.134f*r},{218,173,81,255},7,14,{159,110,45,255});
    }
    return m;
}
}

void Renderer::BuildWearableTextures() {
    constexpr int size=256;
    for(int tier=0;tier<3;++tier) {
        Image image=GenImageColor(size*2,size,WHITE);
        auto* pixels=static_cast<Color*>(image.data);
        for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
            float u=x/(size-1.f),v=y/(size-1.f),grain=.93f+.14f*H(x,y,817);
            pixels[y*size*2+x]=ChestPattern(tier,u,v,grain);
            pixels[y*size*2+x+size]=BootPattern(tier,u,v,grain);
        }
        wearableTextures[tier]=LoadTextureFromImage(image);
        UnloadImage(image);
        GenTextureMipmaps(&wearableTextures[tier]);
        SetTextureFilter(wearableTextures[tier],TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(wearableTextures[tier],TEXTURE_WRAP_CLAMP);
    }
}

void Renderer::BuildPlayerModel() {
    BuildWearableTextures();
    pm.assign(PM_COUNT, Model{});
    auto Make = [&](int id, MB& m) { pm[id] = LoadModelFromMesh(m.Build()); };
    MB shoulder=ShoulderPlate();
    Make(PM_GOLD_SHOULDER,shoulder);
    auto MakeWorn=[&](int id,MB& m,bool boot,float bottom,float span) {
        m.t.clear();
        for (size_t i=0;i<m.p.size()/3;++i) {
            float u=std::atan2(std::fabs(m.p[i*3+2]),m.p[i*3])/PI;
            float v=std::clamp((m.p[i*3+1]-bottom)/span,0.f,1.f);
            m.t.push_back(((boot?256.f:0.f)+.5f+255*u)/512);
            m.t.push_back((.5f+255*v)/256);
            for(int channel=0;channel<3;++channel) m.c[4*i+channel]=255;
        }
        Make(id,m);
    };
    { MB m; LimbMesh(m, 0.25f, 0.068f, 0.052f, kPants, Shade(kPants, 0.9f), 0.12f); Make(PM_THIGH, m); }
    { MB m; LimbMesh(m, 0.24f, 0.05f, 0.043f, kPants, kPants, 0.15f, 0.42f, kBoot); Make(PM_SHIN, m); MakeWorn(PM_WORN_SHIN,m,true,-.31f,.31f); }
    {   MB m;                                                   // boot: rounded foot + folded cuff
        Ellipsoid(m, { 0.035f, -0.025f, 0 }, { 0.1f, 0.05f, 0.052f }, kBoot, 8, 14, Shade(kBoot, 0.7f));
        Ellipsoid(m, { -0.005f, 0.05f, 0 }, { 0.058f, 0.03f, 0.058f }, Shade(kBoot, 1.2f), 6, 12);
        Make(PM_BOOT, m); MakeWorn(PM_WORN_BOOT,m,true,-.075f,.47f); }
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
        Make(PM_TORSO, m); MakeWorn(PM_WORN_TORSO,m,false,-.10f,.52f); }
    {   MB m;                                                   // tunic skirt below the belt
        std::vector<Ring> rings = { { 0.07f, 0.1f, 0.147f }, { 0.0f, 0.112f, 0.155f }, { -0.07f, 0.125f, 0.165f }, { -0.11f, 0.13f, 0.17f } };
        Loft(m, rings, [&](int i, float) { return i == 3 ? Shade(kTunic, 0.7f) : Shade(kTunic, 0.95f); }, false, false);
        Make(PM_SKIRT, m); MakeWorn(PM_WORN_SKIRT,m,false,-.11f,.52f); }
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

    for (int tier=0;tier<3;++tier) {
        MB helmet=HelmetMesh(tier), sword=SwordMesh(tier), bow=BowMesh(tier);
        Make(PM_HELM_0+tier,helmet);
        Make(PM_SWORD_0+tier,sword);
        Make(PM_BOW_0+tier,bow);
    }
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
    const auto& helmet=p.gear[items::SL_HELM];
    const auto& blade=p.gear[items::SL_SWORD];
    const auto& bowItem=p.gear[items::SL_BOW];
    const int swordMesh=blade.Empty()?PM_SWORD:PM_SWORD_0+blade.ArtTier();
    const int bowMesh=bowItem.Empty()?PM_BOW:PM_BOW_0+bowItem.ArtTier();
    const float bowSize=bowItem.Empty()?1.f:.90f+.10f*bowItem.ArtTier();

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
    const auto& armor=p.gear[items::SL_ARMOR];
    const auto& boots=p.gear[items::SL_BOOTS];
    auto Wear=[&](int basic,int fitted,const items::Item& item,const Matrix& frame) {
        if (item.Empty() || !wearableTextures[item.ArtTier()].id) { Part(pm[basic],frame,tint); return; }
        auto& tex=pm[fitted].materials[0].maps[MATERIAL_MAP_DIFFUSE].texture;
        Texture2D original=tex;
        tex=wearableTextures[item.ArtTier()];
        Part(pm[fitted],frame,tint);
        tex=original;
    };
    auto P = [&](int id, const Matrix& m, float em = 0) { Part(pm[id], m, tint, em); };
    const float Lt = 0.25f, Ls = 0.24f, Lu = 0.2f, Lf = 0.19f;
    Matrix hips = Mul(Tz(0, hipY, 0), root);
    for (int l = 0; l < 2; ++l) {                                    // legs: hip -> knee -> ankle
        float z = l == 0 ? 0.085f : -0.085f;
        float a = thigh[l], s = thigh[l] - knee[l];
        Vector3 kneeP = { std::sin(a * DEG2RAD) * Lt, -std::cos(a * DEG2RAD) * Lt, z };
        Vector3 ankle = { kneeP.x + std::sin(s * DEG2RAD) * Ls, kneeP.y - std::cos(s * DEG2RAD) * Ls, z };
        P(PM_THIGH, Mul(Mul(Rz(a), Tz(0, 0, z)), hips));
        Wear(PM_SHIN, PM_WORN_SHIN, boots, Mul(Mul(Rz(s), Tz(kneeP.x, kneeP.y, z)), hips));
        float footA = rolling ? s : -s * 0.55f + (moving ? 6 * std::sin(ph + l * PI) : 0);
        Wear(PM_BOOT, PM_WORN_BOOT, boots, Mul(Mul(Rz(footA), Tz(ankle.x, ankle.y, z)), hips));
    }
    Matrix torso = Mul(Mul(Mul(MatrixRotateY(twist * DEG2RAD), Rz(-lean)), Tz(0, hipY, 0)), root);
    Wear(PM_TORSO, PM_WORN_TORSO, armor, torso);
    Wear(PM_SKIRT, PM_WORN_SKIRT, armor, Mul(Tz(0, 0, 0), Mul(Rz(-lean * 0.3f), hips)));
    Matrix head = Mul(Mul(Rz(headTilt + lean * 0.4f), Tz(0.005f, 0.56f, 0)), torso);
    P(PM_HEAD, head);
    if (helmet.Empty()) P(PM_HAIR, head);
    else P(PM_HELM_0+helmet.ArtTier(),Mul(Mul(MatrixRotateY(PI/2),Tz(0,.019f,0)),head));
    P(PM_QUIVER, Mul(Mul(Rz(-28), Tz(-0.12f, 0.36f, -0.05f)), torso));
    Vector3 bowGrip{}, drawGrip{};
    for (int s = 0; s < 2; ++s) {                                    // arms: shoulder -> elbow -> wrist
        float z = s == 1 ? 0.19f : -0.19f;
        float a = arm[s], f = arm[s] + elbow[s];
        Vector3 sh = { 0, 0.325f, z };
        Vector3 el = { sh.x + std::sin(a * DEG2RAD) * Lu, sh.y - std::cos(a * DEG2RAD) * Lu, z };
        Vector3 wr = { el.x + std::sin(f * DEG2RAD) * Lf, el.y - std::cos(f * DEG2RAD) * Lf, z };
        if (!armor.Empty() && armor.ArtTier()==2)
            P(PM_GOLD_SHOULDER,Mul(MatrixScale(.66f,.66f,.66f),Mul(Mul(Rz(a),Tz(sh.x,sh.y,z)),torso)));
        P(PM_UPPER, Mul(Mul(Rz(a), Tz(sh.x, sh.y, z)), torso));
        P(PM_FORE, Mul(Mul(Rz(f), Tz(el.x, el.y, z)), torso));
        P(PM_HAND, Mul(Mul(Rz(f), Tz(wr.x, wr.y, z)), torso));
        Vector3 grip = { wr.x + std::sin(f * DEG2RAD) * 0.035f, wr.y - std::cos(f * DEG2RAD) * 0.035f, z + (s ? 0.015f : -0.015f) };
        if (s == 1) {
            if (bowK > 0.3f) P(swordMesh, Mul(Mul(Rz(-24), Tz(-0.06f, 0.06f, 0.175f)), torso));    // sword at the hip while shooting
            else P(swordMesh, Mul(Mul(Rz(f + bladeRel), Tz(grip.x, grip.y, grip.z)), torso), attacking && !hurt ? 1.15f : 0);
        }
        if (s == 0) bowGrip = grip; else drawGrip = grip;
    }
    // bow: limbs flex with the draw; string runs to the drawing hand, then twangs after release; nocked arrow while drawing
    if (bow && bowK > 0.05f) {
        const float bend = 1.0f + 0.75f * pull;
        Matrix bm = Mul(Mul(MatrixScale(bend*bowSize, bowSize, bowSize), Tz(bowGrip.x + 0.02f, bowGrip.y, bowGrip.z)), torso);
        P(bowMesh, bm);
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
namespace r3d {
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
        if (a.fire && !shadowPass && (!a.stuck || a.life > 3.0f)) {        // fire arrow: burning head, embers in its wake (stuck ones burn out)
            const float k = a.stuck ? (a.life - 3.0f) / 3.0f : 1.0f;
            glows.push_back({ p, 0.45f, { 255, 130, 40, (unsigned char)(90 * k) } });
            if (FR(0, 1) < frameDt * 50 * k) SpawnFlame(p, { FR(-0.2f, 0.2f), FR(0.3f, 0.8f), 0 }, FR(0.15f, 0.3f), FR(0.1f, 0.16f), 0);
            if (!a.stuck && FR(0, 1) < frameDt * 25) SpawnFlame(p, { FR(-0.3f, 0.3f), FR(-0.2f, 0.4f), 0 }, FR(0.3f, 0.5f), FR(0.03f, 0.05f), 3, { 255, 180, 70, 255 });
        }
        if (!shadowPass && !a.stuck) {
            Vector3 dir = { std::cos(ang), std::sin(ang), 0 }, up = { -dir.y * 0.02f, dir.x * 0.02f, 0 };
            Vector3 t0 = Vector3Subtract(p, Vector3Scale(dir, 0.7f)), t1 = Vector3Subtract(p, Vector3Scale(dir, 1.6f));
            Color tc = a.fire ? Color{ 255, 140, 40, 120 } : a.crit ? Color{ 255, 210, 90, 70 } : Color{ 220, 230, 255, 45 };
            trails.push_back({ Vector3Add(t0, up), Vector3Subtract(t0, up), t1, tc });
            trails.push_back({ Vector3Subtract(t0, up), Vector3Add(t0, up), t1, tc });
        }
    }
}
