#include "R3DInternal.h"

namespace {
Matrix At(Vector3 p,Vector3 size,const Matrix& root,Vector3 r={}) {
    return MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(size.x,size.y,size.z),MatrixRotateXYZ(r)),MatrixTranslate(p.x,p.y,p.z)),root);
}
Matrix Link(Vector3 a,Vector3 b,float w,float d,const Matrix& root) {
    Vector3 axis=Vector3Subtract(b,a);float len=std::max(.001f,Vector3Length(axis));
    Matrix r=QuaternionToMatrix(QuaternionFromVector3ToVector3({0,1,0},Vector3Scale(axis,1/len)));Vector3 p=Vector3Lerp(a,b,.5f);
    return MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(w,len,d),r),MatrixTranslate(p.x,p.y,p.z)),root);
}
constexpr Color Stone{191,187,172,255},Bronze{159,123,74,255},Dark{35,40,48,255},Ember{255,111,29,255};
Vector3 Cape(float t,float v,float time,bool rage) {
    t=std::max(0.f,t);
    float fold=.09f*std::sin(v*PI*12)*(t*.7f+.3f);
    float gust=.55f+.22f*std::sin(time*2.4f)+.18f*std::sin(time*4.1f+t*3-v*2);
    float x=-.16f-.55f*t+fold-(.6f*t+gust*std::pow(t,1.6f))*(rage?1.35f:1.f)-.22f*std::sin(t*PI);
    x-=.18f*std::sin(time*4+t*PI*2.7f-v*4)*std::pow(t,1.3f);
    float hem=.17f*std::sin(v*63)+.13f*std::sin(v*117+1.7f);
    float y=-2.5f*t+(t>.8f?(t-.8f)*5*hem:0)+.27f*t*t*std::sin(time*4+t*5+v*4);
    float z=(v-.5f)*(1.45f+.6f*t)+.14f*t*std::sin(time*4+t*4+v*2);
    return {x,y,z};
}
}

void Renderer::DrawHollowKing(const Game& g,const Enemy& e) {
    using namespace r3d;
    const bool rage=g.throne.phase==3;float detail=3,gloss=1.18f,fill=.06f;
    const int metalLoc=GetShaderLocation(lit,"surfaceMetal");
    if(!shadowPass){float metal=.90f;SetShaderValue(lit,metalLoc,&metal,SHADER_UNIFORM_FLOAT);}
    if(!shadowPass){SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&gloss,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&fill,SHADER_UNIFORM_FLOAT);}
    for(int id:{0,1,6,7,8,9,10,11}) {
        kingModels[id].materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=kingMetalTextures[0];
        kingModels[id].materials[0].maps[MATERIAL_MAP_NORMAL].texture=kingMetalTextures[1];
    }
    const Vector3 feet=W(e.box.x+e.box.w*.5f,e.box.y+e.box.h);
    Matrix root=MatrixMultiply(MatrixRotateY(e.kingMotion.yaw),MatrixTranslate(feet.x,feet.y,feet.z));
    float dying=std::clamp(g.throne.death/2.8f,0.f,1.f);
    const bool authored=kinganim::UsesAuthored(g.throne.death,g.throne.ward);
    const auto rig=kinganim::EncounterRig(e,g.throne.death,g.throne.ward,g.time);
    Matrix body=rig.body,bodyRoot=MatrixMultiply(body,root);
    auto B=[&](Vector3 p){return Vector3Transform(p,body);};
    Color tint=e.hurtT>0?Color{255,223,201,255}:WHITE;
    auto Plate=[&](int id,Vector3 p,Vector3 size,Color c=WHITE,Vector3 r=Vector3{}){Part(kingModels[id],At(p,size,bodyRoot,r),c);};
    auto Stroke=[&](Vector3 a,Vector3 b,float radius,Color c,float glow=0.f){Part(cube,Link(B(a),B(b),radius,radius,root),c,glow);};
    // All leg pieces share the solved joints. Boots own the ankle sockets.
    for(int side:{-1,1}) {
        int i=side>0?1:0;const auto hip=rig.hip[i],knee=rig.knee[i],ankle=rig.ankle[i];
        Part(kingModels[0],Link(hip,knee,.43f,.43f,root),Shade(Stone,.72f));
        Part(kingModels[8],Link(hip,knee,.57f,.53f,root),tint);
        Part(kingModels[9],Link(ankle,knee,.49f,.47f,root),tint);
        Part(kingModels[8],At(Vector3Add(knee,{.06f,0,0}),{.57f,.35f,.48f},root),tint);
        Part(kingModels[11],MatrixMultiply(rig.boot[i],root),tint);
        Plate(8,{-.025f,1.38f,side*.48f},{.60f,.38f,.65f},tint,{side*.16f,0,-.15f});
    }
    Plate(0,{-.02f,1.55f,0},{.75f,.42f,.90f},Dark);
    Plate(6,{0,2.08f,0},{1.1f,1.05f,1.38f},tint);
    Plate(0,{.01f,1.6f,0},{.84f,.115f,.96f},Bronze);
    // Engraving is projected onto the curved breastplate, following the reference's royal tree.
    auto Chest=[&](float y,float z) {
        float t=std::clamp((y-2.08f)/1.05f+.5f,.01f,.99f);
        float rx=.32f+.18f*std::sin(PI*t*.9f),rz=(.33f+.17f*std::sin(PI*t*.86f))*1.38f;
        float ca=std::sqrt(std::max(.01f,1-z*z/(rz*rz)));
        float x=(.035f*std::sin(t*PI)+rx*ca+.025f*std::pow(ca,13.f))*1.1f+.015f;
        return Vector3{x,y,z};
    };
    for(int i=0;i<7;++i){float y=1.76f+i*.098f;Stroke(Chest(y,0),Chest(y+.1f,0),.022f,Bronze);
        for(int s:{-1,1}){float z=s*(.10f+.022f*i);Stroke(Chest(y,0),Chest(y+.10f,z),.015f,Bronze);Stroke(Chest(y+.10f,z),Chest(y+.16f,z*1.2f),.009f,Bronze);}}
    for(int side:{-1,1}) {
        // Nested domed shells taper outwards into bronze-edged, scalloped lower lames.
        for(int layer=2;layer>=0;--layer)Plate(7,{-.015f,2.63f-layer*.14f,side*(.62f+layer*.065f)},
            {1.05f-layer*.09f,.69f-layer*.10f,.86f},tint,{side*.10f,0,-.04f});
        int i=side>0?1:0;const auto shoulder=rig.shoulder[i],elbow=rig.elbow[i],hand=rig.hand[i];
        Part(kingModels[0],Link(shoulder,elbow,.35f,.4f,root),Shade(Stone,.8f));
        Part(kingModels[8],At(elbow,{.48f,.35f,.45f},root),tint);
        Part(kingModels[0],Link(elbow,hand,.41f,.41f,root),Stone);
        float held=(authored?1.f:(i?1.f:e.kingMotion.pose.hands))*(1-rig.release);
        Matrix wrist=At(hand,{1,1,1},root);
        if(held>.95f)wrist=MatrixMultiply(MatrixMultiply(MatrixTranslate(0,i?-.10f:-.34f,0),rig.sword),root);
        Part(kingModels[10],At({0,0,0},{.27f,.23f,.27f},wrist),tint);
        for(int finger=0;finger<4;++finger)
            Part(kingModels[0],At({.07f,(finger-1.5f)*.047f,0},{.10f,.045f,.16f},wrist),Shade(Stone,.85f));
    }
    Plate(1,{0,2.99f,0},{.65f,.67f,.65f},tint);
    // A small glow sits deep inside the actual open visor.
    Part(sphere,At({.26f,3.07f,0},{.05f,.15f,.09f},bodyRoot),Ember,rage?2.4f:.65f);
    float split=rage?.10f:0;
    for(int half=0;half<2;++half)Plate(half?5:2,{(half?1.f:-1.f)*split,3.29f,(half?1.f:-1.f)*split},{.78f,.70f,.78f},WHITE,
        {half?-.2f*float(rage):.15f*float(rage),0,half?.18f*float(rage):-.18f*float(rage)});
    // Update both positions and normals: folds catch the cold rim light as the cape whips.
    auto& cape=kingModels[4].meshes[0];
    const Matrix inverseBody=MatrixInvert(body);
    for(int i=0;i<cape.vertexCount;++i) {
        float v=cape.texcoords[i*2],t=cape.texcoords[i*2+1];
        Vector3 p=Cape(t,v,g.time,rage),dt=Vector3Subtract(Cape(t+.001f,v,g.time,rage),Cape(t-.001f,v,g.time,rage));
        if(dying>0) {
            const Vector3 attach{-.27f,2.74f,0};Vector3 ground=Vector3Transform(Vector3Add(p,attach),body);
            ground.y+=(.045f-ground.y)*kinganim::Ease((g.throne.death-.65f)/1.4f)*kinganim::Ease(t);
            ground.y=std::max(.04f,ground.y);p=Vector3Subtract(Vector3Transform(ground,inverseBody),attach);
        }
        Vector3 dv=Vector3Subtract(Cape(t,v+.001f,g.time,rage),Cape(t,v-.001f,g.time,rage));
        Vector3 n=Vector3Scale(Vector3Normalize(Vector3CrossProduct(dt,dv)),(i/6)%2?-1.f:1.f);
        cape.vertices[i*3]=p.x;cape.vertices[i*3+1]=p.y;cape.vertices[i*3+2]=p.z;
        cape.normals[i*3]=n.x;cape.normals[i*3+1]=n.y;cape.normals[i*3+2]=n.z;
    }
    UpdateMeshBuffer(cape,0,cape.vertices,cape.vertexCount*3*sizeof(float),0);UpdateMeshBuffer(cape,2,cape.normals,cape.vertexCount*3*sizeof(float),0);
    if(!shadowPass){float zero=0;SetShaderValue(lit,metalLoc,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);}
    Plate(4,{-.27f,2.74f,0},{1,1,1});Plate(13,{0,2.71f,0},{1,1,1});
    Plate(0,{.38f,2.57f,.44f},{.10f,.22f,.22f},Bronze);
    Matrix swordRoot=MatrixMultiply(rig.sword,root);

    if(!shadowPass) {
        float polish=-1,shine=1.75f,metal=.65f;
        SetShaderValue(lit,locSurfaceDetail,&polish,SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit,locSurfaceGloss,&shine,SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit,metalLoc,&metal,SHADER_UNIFORM_FLOAT);
    }
    Part(kingSwordBlade,swordRoot,WHITE);
    if(!shadowPass) {
        float zero=0,shine=.65f;
        SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit,metalLoc,&zero,SHADER_UNIFORM_FLOAT);
        SetShaderValue(lit,locSurfaceGloss,&shine,SHADER_UNIFORM_FLOAT);
    }
    Part(kingModels[3],swordRoot,WHITE);
    if(!shadowPass) {
        float pulse=(rage?1.85f:1.30f)+.16f*std::sin(g.time*2.5f);
        Part(kingSwordRunes,swordRoot,WHITE,pulse*(1-.8f*dying));
        Vector3 centre=Vector3Transform({0,1.15f,0},swordRoot);
        glows.push_back({centre,.6f,{255,149,59,36}});
        if(dying<.1f && FR(0,1)<frameDt*2.5f) {
            Vector3 p=Vector3Transform({FR(-.06f,.06f),FR(.4f,2.f),.07f},swordRoot);
            SpawnFlame(p,{FR(-.1f,.1f),FR(.15f,.35f),.03f},.4f,.025f,2,{255,188,99,255});
        }
        float zero=0;SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);
    }
    // Branching corruption follows the breastplate rather than forming a floating grid.
    for(int branch=0;branch<3;++branch)for(int k=0;k<5;++k) {
        float y=1.85f+k*.105f,z=(branch-1)*.19f+.035f*std::sin(k*2.9f+branch);
        Vector3 a=Chest(y,z),b=Chest(y+.10f,z+.035f*std::sin(k*3.8f));a.x+=.008f;b.x+=.008f;
        Stroke(a,b,rage?.024f:.008f,Ember,rage?2.5f:.55f);
        if(k%2==0)Stroke(b,Chest(y+.17f,z+.08f),rage?.012f:.005f,Ember,rage?2.1f:.4f);
    }
    if(!shadowPass) {
        if(rage) {
            Vector3 p=Vector3Transform(B({0,3.49f,0}),root);glows.push_back({p,1.35f*(1-.8f*dying),{255,123,38,100}});
            if(FR(0,1)<frameDt*35*(1-dying))SpawnFlame(p,{FR(-.4f,.4f),FR(1.3f,2.8f),FR(-.25f,.25f)},FR(.3f,.6f),FR(.08f,.15f),0);
        }
        if(g.throne.ward)for(int band=0;band<3;++band)for(int i=0;i<16;++i) {
            float a=i*PI/8+g.time*.18f;Vector3 p=Vector3Transform({std::cos(a)*1.22f,.7f+band*.78f,std::sin(a)*1.05f},root);
            Part(guardianStone,At(p,{.36f,.22f,.12f},MatrixIdentity(),{0,PI*.5f-a,0}),{190,215,238,255},.7f);
        }
        float zero=0;SetShaderValue(lit,metalLoc,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locEnemyFill,&zero,SHADER_UNIFORM_FLOAT);
    }
}
