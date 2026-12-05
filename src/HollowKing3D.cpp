#include "R3DInternal.h"
#include "ThroneMagic.h"
#include "ThroneGeometry.h"

namespace {
Matrix At(Vector3 p,Vector3 s,const Matrix& root,Vector3 r={}) {
    return MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(s.x,s.y,s.z),MatrixRotateXYZ(r)),MatrixTranslate(p.x,p.y,p.z)),root);
}
Matrix Link(Vector3 a,Vector3 b,float w,float d,const Matrix& root) {
    Vector3 v=Vector3Subtract(b,a);float length=std::max(.001f,Vector3Length(v));
    Matrix r=QuaternionToMatrix(QuaternionFromVector3ToVector3({0,1,0},Vector3Scale(v,1/length)));
    Vector3 c=Vector3Lerp(a,b,.5f);
    return MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(w,length,d),r),MatrixTranslate(c.x,c.y,c.z)),root);
}
constexpr Color Bronze{148,113,66,255},Stone{186,184,168,255},Dark{53,58,66,255},Ember{255,125,38,255},Blue{40,62,87,255};
}

void Renderer::DrawThroneTerrace(const Game& g) {
    using namespace r3d;
    const float floor=float(levelRows-20);
    auto Box=[&](Vector3 p,Vector3 s,Color c,Vector3 r=Vector3{}){Part(guardianStone,At(p,s,MatrixIdentity(),r),c);};
    MaterialMap diffuse=cube.materials[0].maps[MATERIAL_MAP_DIFFUSE],normal=cube.materials[0].maps[MATERIAL_MAP_NORMAL];
    cube.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=ruinsEnemyTextures[0][0];
    cube.materials[0].maps[MATERIAL_MAP_NORMAL].texture=ruinsEnemyTextures[0][1];
    // Individual weathered floor slabs share the same support state as collision.
    for(int x=3;x<=72;++x) {
        bool gone=g.lvl.surf[x]<0;float drop=gone?3.f+g.throne.clock*.1f:0;
        if(gone && g.throne.phase<3)continue;
        Box({x+.5f,floor-.55f-drop,-1.2f},{1.03f,1.1f,6.1f},Shade(Stone,.55f+.11f*H(x,8)),{0,.02f*std::sin(float(x)),0});
        if(!gone)for(int z=-3;z<=1;++z) {
            if(!shadowPass){float detail=2,gloss=1.1f,water=1;SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&gloss,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locRoadWater,&water,SHADER_UNIFORM_FLOAT);}
            Part(cube,At({x+.5f,floor+throne_geometry::TileTop-throne_geometry::TileThickness*.5f,float(z)},
                {.975f,throne_geometry::TileThickness,.97f},MatrixIdentity()),Shade(Stone,.75f+.17f*H(x,z)));
            if(!shadowPass){float zero=0;SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locRoadWater,&zero,SHADER_UNIFORM_FLOAT);}
        }
        if(x%3==0)Box({x+.5f,floor-2.2f-drop,-2},{.8f,3.5f,3.8f},Shade(Stone,.4f),{0,0,.1f});
    }
    // Static ashlar piers are baked once; only their material uniforms change between passes.
    throneMasonry.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=ruinsEnemyTextures[0][0];
    throneMasonry.materials[0].maps[MATERIAL_MAP_NORMAL].texture=ruinsEnemyTextures[0][1];
    if(!shadowPass){float detail=2,gloss=.13f;SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&gloss,SHADER_UNIFORM_FLOAT);}
    Part(throneMasonry,MatrixTranslate(0,floor,0),WHITE);
    DrawThroneRuneStones(g);
    if(!shadowPass){float zero=0;SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);}
    if(g.throne.active || g.throne.won)for(int i=0;i<7;++i)Part(cube,At({11.5f,floor+1.8f,-.5f+i*.28f},{.13f,3.6f,.1f},MatrixIdentity()),Bronze);
    // Broken pillars at the back never obstruct the 2D combat lane.
    for(int i=0;i<12;++i) {
        float x=15.f+i*5.f,h=3.8f+3.6f*H(i,64);
        if(i>=4 && i<=7) {
            Vector3 p=throne_magic::Anchor(i,floor);
            Part(cube,Link(Vector3Add(p,{0,-.20f,0}),Vector3Add(p,{0,.06f,0}),.10f,.10f,MatrixIdentity()),Bronze);
            for(int side:{-1,1})Part(cube,Link(Vector3Add(p,{0,-.11f,0}),Vector3Add(p,{side*.18f,.13f,0}),.055f,.055f,MatrixIdentity()),Bronze);
            Part(sphere,At(p,{.13f,.16f,.13f},MatrixIdentity()),{142,200,245,255},.45f);
        }
        if(i%2==0)Part(kingModels[12],At({x+.45f,floor+h-.3f,-6.82f},{1.5f,1.25f,1},MatrixIdentity(),{std::sin(g.time*3+i)*.13f,PI*.5f,-.1f}),WHITE);
    }
    // The shattered throne on a stepped dais, behind the lane.
    for(int s=0;s<4;++s)Part(cube,At({43,floor+.2f+s*.23f,-10-s*.7f},{8-s*.75f,.4f,4},MatrixIdentity()),Shade(Stone,.6f));
    Box({43,floor+1.5f,-12},{3.1f,1.2f,2.4f},Bronze);
    Box({42.5f,floor+3.5f,-13},{2,4.1f,.6f},Stone,{0,0,.12f});Box({44,floor+2.8f,-13},{1.1f,2.6f,.7f},Bronze,{0,0,-.25f});
    for(int side:{-1,1})Box({43+side*1.45f,floor+2.1f,-11.7f},{.5f,1.8f,2},Stone);
    // Distant storm citadel silhouettes and drifting cloud banks over sheer drops.
    for(int i=0;i<20;++i) {
        float x=-25+i*6.7f,h=2+H(i,82)*6;
        Part(cube,At({x,floor-5+h*.5f,-36-H(i,63)*15},{3.7f,h,3},MatrixIdentity()),{51,64,82,255});
        for(int j=0;j<3;++j)Part(cube,At({x-1.4f+j*1.4f,floor-4.7f+h,-36-H(i,63)*15},{.7f,.8f,3},MatrixIdentity()),{70,79,96,255});
    }
    if(!shadowPass) {
        rlDisableDepthMask();
        for(int i=0;i<15;++i)DrawBillboard(cam,glowTex,{cam.target.x-35+i*5.f,floor-3.8f+std::sin(g.time*.2f+i)*.5f,-14.f+float(i%3)*3},16,{116,137,164,80});
        rlDrawRenderBatchActive();rlEnableDepthMask();
    }
    cube.materials[0].maps[MATERIAL_MAP_DIFFUSE]=diffuse;cube.materials[0].maps[MATERIAL_MAP_NORMAL]=normal;
}

void Renderer::DrawThroneSignals(const Game& g) {
    const float floor=float(levelRows-20);
    // Visible wind-driven foreground rain, in addition to the summit's distant rain layer.
    for(int i=0;i<340;++i) {
        float y=cam.target.y+7-std::fmod(r3d::H(i,511)*15+g.time*(16+5*r3d::H(i,512)),15.f);
        float x=cam.target.x-15+30*r3d::H(i,513)+(cam.target.y+7-y)*.42f;
        float z=1.7f+2.7f*r3d::H(i,516);
        DrawLine3D({x,y,z},{x-.38f,y+.8f,z},{171,199,236,115});
    }
    rlDisableDepthMask();BeginBlendMode(BLEND_ADDITIVE);
    for(const auto& m:g.throne.marks) {
        Vector3 p{m.x/32,floor+.13f,.1f};
        if(!m.struck) {
            float pulse=.65f+.35f*std::sin(g.time*19);
            DrawCircle3D(p,.78f,{1,0,0},90,{255,150,61,255});
            DrawCircle3D(p,.6f,{1,0,0},90,{194,219,255,230});
            DrawBillboard(cam,glowTex,p,1.7f,{255,158,75,(unsigned char)(120*pulse)});
            DrawLine3D(Vector3Add(p,{-.6f,.05f,0}),Vector3Add(p,{.6f,.05f,0}),{255,211,147,255});
        } else {
            Vector3 last=p;
            for(int i=1;i<=15;++i) {
                Vector3 next{p.x+.23f*std::sin(i*12.3f+m.x),floor+i*.8f,p.z};
                DrawCylinderEx(last,next,.045f,.04f,5,{193,222,255,255});last=next;
            }
            DrawBillboard(cam,glowTex,p,4,{164,204,255,220});
        }
    }
    if(g.throne.phase==3 && g.throne.edge<3)for(float x:{12.f+g.throne.edge,72.f-g.throne.edge}) {
        DrawLine3D({x,floor+.15f,1.5f},{x+1,floor+.15f,1.5f},{255,159,62,255});
        DrawBillboard(cam,glowTex,{x+.5f,floor,-.5f},2,{255,155,65,105});
    }
    EndBlendMode();rlDrawRenderBatchActive();rlEnableDepthMask();
}
