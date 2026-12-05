#include "R3DInternal.h"

namespace {
using namespace r3d;
using Polygon=std::vector<Vector2>;
constexpr Color Limestone{163,163,159,255},Mortar{48,52,58,255},Bronze{137,106,66,255};

Polygon Octagon(float r) {
    float a=r*.41421356f;
    return {{-a,-r},{a,-r},{r,-a},{r,a},{a,r},{-a,r},{-r,a},{-r,-a}};
}

// Bevel every edge of a convex ashlar block. Seeded chips alter the bevel, never its load-bearing silhouette.
void Ashlar(MB& mesh,Polygon outline,Vector3 origin,float bottom,float top,Color color,int seed,float bevel=.026f,float yaw=0) {
    Vector2 center{};for(auto p:outline){center.x+=p.x;center.y+=p.y;}center.x/=outline.size();center.y/=outline.size();
    std::vector<Vector3> rings[4];
    float cs=std::cos(yaw),sn=std::sin(yaw);
    for(int layer=0;layer<4;++layer)for(size_t i=0;i<outline.size();++i) {
        float edge=layer==0||layer==3?1.f-.065f-.035f*H(seed,int(i),31):1.f;
        float x=center.x+(outline[i].x-center.x)*edge,z=center.y+(outline[i].y-center.y)*edge;
        float y=layer==0?bottom:layer==1?bottom+bevel:layer==2?top-bevel:top;
        if(layer==3)y-=H(seed,int(i),32)>.73f?.018f*H(seed,int(i),33):0;
        rings[layer].push_back({origin.x+x*cs-z*sn,origin.y+y,origin.z+x*sn+z*cs});
    }
    for(size_t i=0;i<outline.size();++i) {
        size_t j=(i+1)%outline.size();Color side=Shade(color,.92f+.09f*H(seed,int(i),34));
        for(int layer=0;layer<3;++layer)mesh.Quad(rings[layer][i],rings[layer+1][i],rings[layer+1][j],rings[layer][j],layer==1?side:Shade(side,1.07f));
    }
    Vector3 low{origin.x+center.x*cs-center.y*sn,origin.y+bottom,origin.z+center.x*sn+center.y*cs};
    Vector3 high=low;high.y=origin.y+top;
    for(size_t i=0;i<outline.size();++i){size_t j=(i+1)%outline.size();mesh.Tri(low,rings[0][i],rings[0][j],Shade(color,.65f));mesh.Tri(high,rings[3][j],rings[3][i],Shade(color,1.03f));}
}

void Band(MB& mesh,Vector3 center,float y,float radius,int seed) {
    auto rim=Octagon(radius);
    for(int i=0;i<8;++i){int j=(i+1)%8;Vector3 a{center.x+rim[i].x,y-.045f,center.z+rim[i].y},b{center.x+rim[j].x,y-.045f,center.z+rim[j].y};
        mesh.Quad(a,Vector3Add(a,{0,.09f,0}),Vector3Add(b,{0,.09f,0}),b,Shade(Bronze,.83f+.15f*H(seed,i)));
    }
}

bool RuneRow(int index,int row,int rows) {
    return (index==3 || index==5 || index==7) && (row==3 || (rows>=11 && row==7));
}

void Pier(MB& mesh,std::vector<Vector4>& runeStones,Vector3 center,float height,int index,bool fixture) {
    // Three broad, independently cut foundation courses anchor the pier visually.
    Ashlar(mesh,Octagon(.99f),center,0,.20f,Shade(Limestone,.83f),index*100+1,.035f);
    Ashlar(mesh,Octagon(.86f),center,.23f,.40f,Shade(Limestone,.94f),index*100+2,.025f);
    Ashlar(mesh,Octagon(.72f),center,.43f,.60f,Limestone,index*100+3,.025f);
    int rows=std::max(6,int((height-.74f)/.44f));float step=(height-.74f)/rows;
    for(int row=0;row<rows;++row) {
        float bottom=.615f+row*step;
        if(RuneRow(index,row,rows))runeStones.push_back({center.x,bottom+(step-.038f)*.5f,center.z,step-.085f});
        else mesh.Prism(Vector3Add(center,{0,bottom-.01f,0}),.55f,.55f,step-.018f,8,Mortar);
    }
    Polygon rim=Octagon(.59f);
    for(int row=0;row<rows;++row)for(int block=0;block<4;++block) {
        if(RuneRow(index,row,rows))continue;
        if(!fixture && index%3==0 && row==rows-1 && block==2)continue;
        int start=(block*2+(row%2))%8,seed=index*1031+row*37+block*7;
        Polygon wedge{{0,0},rim[start],rim[(start+1)%8],rim[(start+2)%8]};
        Vector2 c{};for(auto p:wedge){c.x+=p.x*.25f;c.y+=p.y*.25f;}
        // Recessed radial joints alternate by half a block on every course.
        for(auto& p:wedge){p.x=c.x+(p.x-c.x)*.94f;p.y=c.y+(p.y-c.y)*.94f;}
        float taper=1.f-.055f*row/std::max(1,rows-1);
        for(auto& p:wedge){p.x*=taper;p.y*=taper;}
        float bottom=.615f+row*step,top=bottom+step-.038f;
        Color cstone=Shade(Limestone,.81f+.20f*H(seed,81));
        // Darker lower courses and narrow streaks below the capitals suggest years of storm runoff.
        cstone=Shade(cstone,row<2?.85f:1.f);
        if(block==1 && row>rows/2)cstone=Mix(cstone,Color{98,106,110,255},.12f);
        Vector3 offset=center;
        if(row>=rows-2){offset.x+=(H(seed,85)-.5f)*.026f;offset.z+=(H(seed,86)-.5f)*.026f;}
        if(!fixture && row==rows-1)top+=.08f*(H(seed,87)-.4f);
        Ashlar(mesh,wedge,offset,bottom,top,cstone,seed,.024f);
    }
    if(fixture || index%3!=0) {
        Ashlar(mesh,Octagon(.68f),center,height-.11f,height+.025f,Shade(Limestone,.90f),index*100+8,.020f);
        Ashlar(mesh,Octagon(.77f),center,height+.055f,height+.20f,Limestone,index*100+9,.025f);
    } else {
        // A shattered capital leaves a few loose, displaced pieces rather than a smooth cap.
        for(int k=0;k<2;++k){Vector3 p=Vector3Add(center,{(k-.5f)*.45f,0,.12f});
            Ashlar(mesh,Octagon(.27f),p,height-.09f,height+.12f+.07f*H(index,k),Shade(Limestone,.86f),index*100+k+10,.025f,(H(index,k)-.5f)*.25f);}
    }
    if(fixture)Band(mesh,center,height-.38f,.595f,index);
    for(int k=0;k<3;++k) {
        float a=H(index,k,94)*2*PI;Vector3 p=Vector3Add(center,{std::cos(a)*(1.05f+.35f*H(index,k,95)),0,std::sin(a)*.75f});
        Polygon broken{{-.24f,-.18f},{.18f,-.22f},{.29f,.08f},{.05f,.22f},{-.23f,.11f}};
        Ashlar(mesh,broken,p,.015f,.18f+.10f*H(index,k,96),Shade(Limestone,.76f),index*20+k,.025f,a);
    }
}

float DistanceToLine(Vector2 p,Vector2 a,Vector2 b) {
    Vector2 d{b.x-a.x,b.y-a.y};float t=std::clamp(((p.x-a.x)*d.x+(p.y-a.y)*d.y)/(d.x*d.x+d.y*d.y),0.f,1.f);
    return std::hypot(p.x-a.x-d.x*t,p.y-a.y-d.y*t);
}

float ChevronDistance(float s,float t) {
    const Vector2 path[][3]={{{-.34f,0},{0,.28f},{.34f,0}},{{-.27f,-.28f},{0,-.065f},{.27f,-.28f}}};
    float distance=1;
    for(const auto& v:path)for(int k=0;k<2;++k)distance=std::min(distance,DistanceToLine({s,t},v[k],v[k+1]));
    return distance;
}

void MeshVertex(MB& mesh,Vector3 p,Vector3 n,Color c) {
    mesh.p.insert(mesh.p.end(),{p.x,p.y,p.z});mesh.n.insert(mesh.n.end(),{n.x,n.y,n.z});
    mesh.c.insert(mesh.c.end(),{c.r,c.g,c.b,255});
}

Matrix Stroke(Vector3 a,Vector3 b,float width) {
    Vector3 d=Vector3Subtract(b,a);float length=std::max(.0001f,Vector3Length(d));
    Matrix r=QuaternionToMatrix(QuaternionFromVector3ToVector3({0,1,0},Vector3Scale(d,1/length)));
    Vector3 c=Vector3Lerp(a,b,.5f);return MatrixMultiply(MatrixMultiply(MatrixScale(width,length,width),r),MatrixTranslate(c.x,c.y,c.z));
}

void RuneStone(MB& stone,MB& glow) {
    auto rim=Octagon(.535f);
    for(int side=0;side<8;++side) {
        Vector2 a=rim[side],b=rim[(side+1)%8];Vector3 normal=Vector3Normalize({b.y-a.y,0,a.x-b.x});
        auto Point=[&](float s,float t) {
            float edge=std::clamp((std::fabs(t)-.40f)/.10f,0.f,1.f),scale=1-.045f*edge;
            Vector3 p{(a.x+(b.x-a.x)*(s+.5f))*scale,t,(a.y+(b.y-a.y)*(s+.5f))*scale};
            float depth=.021f*std::clamp((.060f-ChevronDistance(s,t))/.032f,0.f,1.f);
            return Vector3Subtract(p,Vector3Scale(normal,depth));
        };
        auto Emit=[&](float s,float t) {
            Vector3 p=Point(s,t),ds=Vector3Subtract(Point(s+.001f,t),Point(s-.001f,t));
            Vector3 dt=Vector3Subtract(Point(s,t+.001f),Point(s,t-.001f));
            float d=ChevronDistance(s,t);
            Color c=d<.026f?Color{41,58,67,255}:d<.06f?Color{181,180,168,255}:Limestone;
            MeshVertex(stone,p,Vector3Normalize(Vector3CrossProduct(dt,ds)),c);
        };
        for(int row=0;row<28;++row)for(int col=0;col<32;++col) {
            float s=col/32.f-.5f,u=(col+1)/32.f-.5f,t=row/28.f-.5f,v=(row+1)/28.f-.5f;
            Emit(s,t);Emit(s,v);Emit(u,v);Emit(s,t);Emit(u,v);Emit(u,t);
        }
        const Vector2 path[][3]={{{-.34f,0},{0,.28f},{.34f,0}},{{-.27f,-.28f},{0,-.065f},{.27f,-.28f}}};
        auto Groove=[&](Vector2 v){return Vector3{a.x+(b.x-a.x)*(v.x+.5f)-normal.x*.012f,v.y,a.y+(b.y-a.y)*(v.x+.5f)-normal.z*.012f};};
        for(const auto& v:path)for(int k=0;k<2;++k)glow.BoxM(Stroke(Groove(v[k]),Groove(v[k+1]),.010f),WHITE);
    }
    for(int end:{-1,1})for(int i=0;i<8;++i) {
        auto a=rim[i],b=rim[(i+1)%8];Vector3 p{a.x*.955f,end*.5f,a.y*.955f},q{b.x*.955f,end*.5f,b.y*.955f};
        if(end<0)std::swap(p,q);stone.Tri({0,end*.5f,0},q,p,Shade(Limestone,.85f));
    }
}
}

void Renderer::BuildThroneMasonry() {
    r3d::MB mesh;
    throneRuneStones.clear();
    for(int i=0;i<12;++i)Pier(mesh,throneRuneStones,{15.f+i*5.f,0,-7.5f},3.8f+3.6f*r3d::H(i,64),i,i>=4&&i<=7);
    Pier(mesh,throneRuneStones,{11,0,-4.6f},6,12,false);Pier(mesh,throneRuneStones,{13,0,-4.6f},6,13,false);
    throneMasonry=LoadModelFromMesh(mesh.Build());
    r3d::MB stone,glow;RuneStone(stone,glow);
    throneRuneStone=LoadModelFromMesh(stone.Build());throneChevronGlow=LoadModelFromMesh(glow.Build());
}

void Renderer::DrawThroneRuneStones(const Game& g) {
    using namespace r3d;
    throneRuneStone.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=ruinsEnemyTextures[0][0];
    throneRuneStone.materials[0].maps[MATERIAL_MAP_NORMAL].texture=ruinsEnemyTextures[0][1];
    for(const auto& stone:throneRuneStones) {
        float phase=H(int(stone.x),int(stone.y*100),991)*2*PI;
        float yaw=g.time*(.16f+.055f*H(int(stone.x),17))+phase;
        Matrix pose=MatrixMultiply(MatrixMultiply(MatrixScale(.96f,stone.w,.96f),MatrixRotateY(yaw)),MatrixTranslate(stone.x,levelRows-20+stone.y,stone.z));
        if(!shadowPass){float detail=2,gloss=.10f;SetShaderValue(lit,locSurfaceDetail,&detail,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&gloss,SHADER_UNIFORM_FLOAT);}
        Part(throneRuneStone,pose,WHITE);
        if(!shadowPass) {
            float zero=0;SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);
            float pulse=.85f+.15f*std::sin(g.time*2.1f+phase);
            Color c=g.throne.phase==3?Color{231,160,83,255}:Color{102,187,248,255};
            float power=(g.throne.ward?1.8f:1.25f)*pulse*(g.throne.won?.25f:1.f);
            Part(throneChevronGlow,pose,c,power);
            glows.push_back({{stone.x,levelRows-20+stone.y,stone.z+.48f},.38f,{c.r,c.g,c.b,34}});
        }
    }
    if(!shadowPass){float zero=0;SetShaderValue(lit,locSurfaceDetail,&zero,SHADER_UNIFORM_FLOAT);SetShaderValue(lit,locSurfaceGloss,&zero,SHADER_UNIFORM_FLOAT);}
}
