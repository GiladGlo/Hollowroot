#include "R3DInternal.h"
#include "ThroneMagic.h"

namespace {
Matrix StrokeMatrix(Vector3 a,Vector3 b,float width) {
    Vector3 d=Vector3Subtract(b,a);float length=std::max(.0001f,Vector3Length(d));
    Matrix r=QuaternionToMatrix(QuaternionFromVector3ToVector3({0,1,0},Vector3Scale(d,1/length)));
    Vector3 c=Vector3Lerp(a,b,.5f);
    return MatrixMultiply(MatrixMultiply(MatrixScale(width,length,width),r),MatrixTranslate(c.x,c.y,c.z));
}
}

void Renderer::BuildThroneSeal() {
    r3d::MB mesh;
    for(int band=0;band<2;++band)for(int i=0;i<96;++i) {
        if(i%16<2)continue;
        float a=i*2*PI/96,b=(i+1)*2*PI/96,r=band?2.72f:3.06f;
        mesh.BoxM(StrokeMatrix({r*std::cos(a),r*std::sin(a),0},{r*std::cos(b),r*std::sin(b),0},band?.013f:.018f),WHITE);
    }
    for(int i=0;i<18;++i) {
        float a=i*2*PI/18,r=2.88f;
        Vector3 p{r*std::cos(a),r*std::sin(a),0},q{(r+.12f)*std::cos(a+.02f),(r+.12f)*std::sin(a+.02f),0};
        Vector3 v{(r-.10f)*std::cos(a+.035f),(r-.10f)*std::sin(a+.035f),0};
        mesh.BoxM(StrokeMatrix(p,q,.014f),WHITE);mesh.BoxM(StrokeMatrix(p,v,.014f),WHITE);
    }
    throneSeal=LoadModelFromMesh(mesh.Build());
}

void Renderer::DrawThroneMagic(const Game& g) {
    if(shadowPass || !g.lvl.throneTerrace)return;
    using namespace r3d;
    const float floor=float(levelRows-20),time=g.time;
    const bool ward=g.throne.ward,rage=g.throne.phase==3;
    float strength=g.throne.won?.22f:1.f;
    Color blue=rage?Color{161,198,255,255}:Color{119,195,255,255};
    // Small luminous cores remain in the background's depth buffer, never on top of the actors.
    for(int i=0;i<4;++i) {
        Vector3 p=throne_magic::Orb(i,floor,time,throneWardBlend,rage);
        float size=.30f+.025f*std::sin(time*3+i);
        Matrix transform=MatrixMultiply(MatrixScale(size,size,size),MatrixTranslate(p.x,p.y,p.z));
        Part(sphere,transform,{213,239,255,255},(ward?2.f:1.5f)*strength);
        glows.push_back({p,.82f,{blue.r,blue.g,blue.b,U8(90*strength)}});
        glows.push_back({p,.25f,{195,233,255,U8(135*strength)}});
    }
    rlDrawRenderBatchActive();rlDisableDepthMask();BeginBlendMode(BLEND_ADDITIVE);
    for(int i=0;i<4;++i) {
        Vector3 p=throne_magic::Orb(i,floor,time,throneWardBlend,rage);
        float pulse=.84f+.16f*std::sin(time*2.2f+i);
        DrawBillboard(cam,glowTex,p,2.2f,{blue.r,blue.g,blue.b,U8(72*pulse*strength)});
        DrawBillboard(cam,glowTex,p,.85f,{blue.r,blue.g,blue.b,U8(175*strength)});
        DrawBillboard(cam,glowTex,p,.25f,{222,245,255,U8(230*strength)});
        for(int k=1;k<=9;++k) {
            Vector3 trail=throne_magic::Orb(i,floor,time-k*.085f,throneWardBlend,rage);
            DrawBillboard(cam,glowTex,trail,.17f-k*.009f,{blue.r,blue.g,blue.b,U8((105-k*9)*strength)});
        }
        // Broken coronas, rather than perfect neon rings, suggest old unstable enchantments.
        for(int k=0;k<20;++k)if((k+i)%6<3) {
            float a=k*2*PI/20+time*.7f,b=a+.13f;
            DrawLine3D({p.x+.23f*std::cos(a),p.y+.23f*std::sin(a),p.z},
                       {p.x+.23f*std::cos(b),p.y+.23f*std::sin(b),p.z},{159,218,255,U8(115*strength)});
        }
    }
    // A faint antique seal behind the shattered throne; it never occupies the fighting floor.
    Vector3 seal{43,floor+4.0f,-12.35f};
    float awaken=(ward?1.45f:.95f)*strength;
    DrawBillboard(cam,glowTex,seal,8.5f,{89,157,232,U8(15*awaken)});
    Matrix sealPose=MatrixMultiply(MatrixRotateZ(time*.018f),MatrixTranslate(seal.x,seal.y,seal.z));
    Part(throneSeal,sealPose,{103,170,224,255},awaken);
    if(rage)for(int i=0;i<6;++i) {
        float angle=i*PI/3+.16f,phase=.7f+.3f*std::sin(time*3+i);
        Vector3 last{seal.x+1.45f*std::cos(angle),seal.y+1.45f*std::sin(angle),seal.z+.025f};
        for(int k=0;k<5;++k) {
            float a=angle+.055f*(throne_magic::Hash(i,k)-.5f),r=1.65f+k*.32f;
            Vector3 p{seal.x+r*std::cos(a),seal.y+r*std::sin(a),last.z};
            Part(cube,StrokeMatrix(last,p,.015f),{255,143,58,255},1.35f*phase*strength);last=p;
        }
    }
    // Brief, irregular discharges join bronze fittings high on the rear pillars.
    const auto arc=throne_magic::SampleArc(time,g.throne.phase);
    if(arc.power>0 && !g.throne.won) {
        Vector3 start=throne_magic::Anchor(arc.from,floor),end=throne_magic::Anchor(arc.to,floor),last=start;
        for(int i=1;i<=20;++i) {
            float t=i/20.f;Vector3 p=Vector3Lerp(start,end,t);
            if(i<20) {
                p.y+=std::sin(t*PI)*(.3f+.55f*(throne_magic::Hash(i,arc.seed)-.5f));
                p.z+=(throne_magic::Hash(i,arc.seed,1)-.5f)*.22f;
            }
            DrawCylinderEx(last,p,.055f,.05f,5,{94,163,255,U8(90*arc.power)});
            Part(cube,StrokeMatrix(last,p,.045f),{164,217,255,255},2.5f*arc.power);
            if(i%6==0) {
                Vector3 fork=Vector3Add(p,{.38f,.22f*(throne_magic::Hash(i,77)-.5f),-.14f});
                DrawLine3D(p,fork,{147,205,255,U8(175*arc.power)});
            }
            last=p;
        }
        for(Vector3 p:{start,end})DrawBillboard(cam,glowTex,p,1.45f,{121,190,255,U8(115*arc.power)});
    }
    // Sparse particles drift only around the throne and its inscription.
    for(int i=0;i<22;++i) {
        float h=std::fmod(time*.24f+throne_magic::Hash(i,813)*4.5f,4.5f);
        Vector3 p{38+10*throne_magic::Hash(i,814)+.12f*std::sin(time+i),floor+1.4f+h,-11.6f};
        DrawBillboard(cam,glowTex,p,.045f+.025f*throne_magic::Hash(i,815),{139,194,243,U8(95*strength)});
    }
    rlDrawRenderBatchActive();EndBlendMode();rlEnableDepthMask();
}
