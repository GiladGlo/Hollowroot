// Purpose-shaped armour, closed crown and bevelled sword, rather than scaled box primitives.
#include "R3DInternal.h"

namespace {
using namespace r3d;
constexpr Color Pale{178,174,158,255}, Bronze{157,120,69,255}, Ink{31,43,62,255};
void Tube(MB& m,Vector3 a,Vector3 b,float radius,Color color);

void Vertex(MB& m,Vector3 p,Vector3 n,Vector2 uv,Color c) {
    m.p.insert(m.p.end(),{p.x,p.y,p.z});m.n.insert(m.n.end(),{n.x,n.y,n.z});
    m.t.insert(m.t.end(),{uv.x,uv.y});m.c.insert(m.c.end(),{c.r,c.g,c.b,255});
}
// Each surface supplies the silhouette; numerical derivatives give genuinely smooth normals.
Model Sculpt(int type) {
    auto Shape=[&](float u,float a) {
        float ca=std::cos(a),sa=std::sin(a),y=u-.5f,rx=.5f,rz=.5f,cx=0;
        if(type==0) { // tapered overlapping vambrace / cuisse
            float cap=.72f+.28f*std::pow(std::max(0.f,std::sin(PI*u)),.35f);
            rx=(.38f+.10f*u)*cap;rz=(.40f+.10f*u)*cap;
        } else if(type==6) { // a waisted cuirass with broad ribs and a central breast ridge
            rx=.32f+.18f*std::sin(PI*u*.9f);rz=.33f+.17f*std::sin(PI*u*.86f);
            cx=.035f*std::sin(u*PI);if(ca>0)rx+=.025f*std::pow(ca,12.f);
        } else if(type==7) { // domed pauldron, flared lower lip, softly rounded crown
            float dome=std::sqrt(std::max(.008f,1-std::pow((u-.23f)/.82f,2.f)));
            rx=.5f*dome;rz=.5f*dome;
            y=(u-.5f)*.85f+.035f*std::cos(a*3)*(1-u)*(1-u);
        } else if(type==9) { // long greave with sharp shin ridge and shaped calf
            rx=.31f+.15f*std::sin(PI*u*.8f);rz=.28f+.20f*u;
            if(ca>0)rx+=.09f*std::pow(ca,8.f);
        } else if(type==10) { // gauntlet shell, flattened palm and rounded knuckle line
            rx=.43f;rz=.36f+.12f*std::sin(PI*u);
        }
        float wear=.00025f*std::sin(a*17+u*29)*std::sin(a*11-u*19);
        return Vector3{cx+ca*(rx+wear),y,sa*(rz+wear)};
    };
    MB m;constexpr int rings=24,sides=40;
    auto Emit=[&](float u,float a) {
        Vector3 p=Shape(u,a),du=Vector3Subtract(Shape(std::min(1.f,u+.001f),a),Shape(std::max(0.f,u-.001f),a));
        Vector3 da=Vector3Subtract(Shape(u,a+.001f),Shape(u,a-.001f));
        Vector3 normal=Vector3Normalize(Vector3CrossProduct(du,da));
        Color c=type==0 || type==10?WHITE:Color{220,205,180,255};
        if(type!=0 && type!=10 && (u<.045f || u>.96f))c={219,169,101,255};
        if(type==7 && u<.09f)c={219,169,101,255};
        // Broad brush variation, not a grid of random face colours.
        c=Shade(c,.97f+.012f*std::sin(u*17+std::sin(a*5))+.008f*std::sin(a*11-u*8));
        Vertex(m,p,normal,{a/(2*PI),u},c);
    };
    for(int r=0;r<rings;++r)for(int i=0;i<sides;++i) {
        float u=float(r)/rings,v=float(r+1)/rings,a=i*2*PI/sides,b=(i+1)*2*PI/sides;
        Emit(u,a);Emit(v,a);Emit(v,b);Emit(u,a);Emit(v,b);Emit(u,b);
    }
    for(int end=0;end<2;++end)for(int i=0;i<sides;++i) {
        float a=i*2*PI/sides,b=(i+1)*2*PI/sides;
        Vector3 p=Shape(float(end),a),q=Shape(float(end),b),c{0,p.y,0};
        if(end==0)std::swap(p,q);
        m.Tri(c,q,p,type==0?WHITE:Bronze);
    }
    if(type==7) {
        auto Surface=[&](float u,float a){Vector3 p=Shape(u,a);p.x+=std::cos(a)*.009f;p.z+=std::sin(a)*.009f;return p;};
        // Bronze edging and branching royal filigree are part of the curved shoulder shell.
        for(int i=0;i<56;++i)Tube(m,Surface(.045f,i*2*PI/56),Surface(.045f,(i+1)*2*PI/56),.016f,Bronze);
        for(int face:{-1,1})for(int k=0;k<5;++k) {
            float u=.16f+k*.105f,a=face*PI*.5f;
            Tube(m,Surface(u,a),Surface(u+.11f,a),.012f,Bronze);
            for(int side:{-1,1})Tube(m,Surface(u,a),Surface(u+.12f,a+side*(.22f+.04f*k)),.008f,Bronze);
        }
    }
    m.t.resize(m.p.size()/3*2,0);
    return LoadModelFromMesh(m.Build());
}

void Tube(MB& m,Vector3 a,Vector3 b,float radius,Color color) {
    Vector3 axis=Vector3Normalize(Vector3Subtract(b,a));
    Vector3 x=Vector3Normalize(Vector3CrossProduct(axis,std::fabs(axis.y)>.95f?Vector3{1,0,0}:Vector3{0,1,0}));
    Vector3 z=Vector3CrossProduct(axis,x);
    for(int i=0;i<8;++i) {
        float p=i*PI/4,q=(i+1)*PI/4;
        Vector3 n=Vector3Scale(Vector3Add(Vector3Scale(x,std::cos(p)),Vector3Scale(z,std::sin(p))),radius);
        Vector3 o=Vector3Scale(Vector3Add(Vector3Scale(x,std::cos(q)),Vector3Scale(z,std::sin(q))),radius);
        m.Quad(Vector3Add(a,n),Vector3Add(a,o),Vector3Add(b,o),Vector3Add(b,n),color);
    }
}

Model Sabaton() {
    MB m;
    // Longitudinal sections describe a real heel, raised instep, broad ball and short tapered toe.
    constexpr float widths[]={.145f,.205f,.235f,.22f,.20f,.13f};
    constexpr float heights[]={.21f,.325f,.30f,.225f,.17f,.145f};
    auto Profile=[](float u,const float* values) {
        float t=std::clamp(u,0.f,1.f)*5;int i=std::min(4,int(t));float f=t-i;f=f*f*(3-2*f);
        return values[i]+(values[i+1]-values[i])*f;
    };
    auto P=[&](float u,float a) {
        float sa=std::sin(a),y=.045f;
        if(sa>=0)y+=(Profile(u,heights)-.045f)*std::pow(std::max(0.f,sa),.62f);
        else y+=.045f*sa;
        // Close the toe as a rounded, solid nose instead of leaving a circular end cap.
        float t=std::clamp((u-.88f)/.12f,0.f,1.f),nose=std::sqrt(std::max(.0002f,1-t*t));
        y=.065f+(y-.065f)*nose;
        return Vector3{-.27f+.94f*u,y,Profile(u,widths)*std::cos(a)*nose};
    };
    auto Emit=[&](float u,float a) {
        Vector3 p=P(u,a),du=Vector3Subtract(P(std::min(1.f,u+.0005f),a),P(std::max(0.f,u-.0005f),a));
        Vector3 da=Vector3Subtract(P(u,a+.0005f),P(u,a-.0005f));
        Vector3 n=Vector3Normalize(Vector3CrossProduct(du,da));
        Color c=p.y<.055f?Color{94,81,63,255}:Color{183,163,129,255};
        Vertex(m,p,n,{u,a/(2*PI)},c);
    };
    for(int r=0;r<40;++r)for(int i=0;i<48;++i) {
        float u=r/40.f,v=(r+1)/40.f,a=i*2*PI/48,b=(i+1)*2*PI/48;
        Emit(u,a);Emit(v,a);Emit(v,b);Emit(u,a);Emit(v,b);Emit(u,b);
    }
    for(int end=0;end<2;++end)for(int i=0;i<48;++i) {
        Vector3 a=P(float(end),i*2*PI/48),b=P(float(end),(i+1)*2*PI/48),c{a.x,.07f,0};
        if(end==0)std::swap(a,b);m.Tri(c,b,a,end?Color{219,169,101,255}:Color{118,92,58,255});
    }
    m.t.resize(m.p.size()/3*2,0);
    // Four separate curved upper lames overlap towards the toe, with rolled bronze lips.
    constexpr float begin[]={.12f,.32f,.52f,.73f},finish[]={.38f,.59f,.79f,1.f};
    for(int plate=0;plate<4;++plate) {
        auto Shell=[&](float t,float a) {
            float u=begin[plate]+(finish[plate]-begin[plate])*t;Vector3 p=P(u,a);
            p.y+=(.014f+.018f*(1-t))*std::pow(std::max(0.f,std::sin(a)),.5f);
            p.z*=1.025f;return p;
        };
        auto E=[&](float t,float a) {
            Vector3 p=Shell(t,a),dt=Vector3Subtract(Shell(t+.0005f,a),Shell(t-.0005f,a));
            Vector3 da=Vector3Subtract(Shell(t,a+.0005f),Shell(t,a-.0005f));
            Color c=t>.92f?Color{231,178,99,255}:Color{220,205,180,255};
            Vertex(m,p,Vector3Normalize(Vector3CrossProduct(dt,da)),{p.x+.27f,a/PI},c);
        };
        for(int r=0;r<8;++r)for(int i=0;i<32;++i) {
            float u=r/8.f,v=(r+1)/8.f,a=i*PI/32,b=(i+1)*PI/32;
            E(u,a);E(v,a);E(v,b);E(u,a);E(v,b);E(u,b);
        }
        float lip=plate==3?.65f:1.f;
        for(int i=0;i<32;++i) {
            Tube(m,Shell(lip-.045f,i*PI/32),Shell(lip-.045f,(i+1)*PI/32),.010f,{88,65,36,255});
            Tube(m,Shell(lip,i*PI/32),Shell(lip,(i+1)*PI/32),.0105f,{226,173,94,255});
        }
        // A small central ridge and swept engraving make each plate read as forged armour.
        Tube(m,Shell(.2f,PI*.5f),Shell(.86f,PI*.5f),.0055f,Bronze);
    }
    // A shaped heel cup rises behind the ankle; its front edge leaves the instep free to flex.
    auto Cuff=[](float a,float t) {
        float top=.32f-.075f*std::cos(a);
        return Vector3{-.08f+.18f*std::cos(a),.17f+(top-.17f)*t,.215f*std::sin(a)};
    };
    for(int i=0;i<56;++i) {
        float a=i*2*PI/56,b=(i+1)*2*PI/56;
        m.Quad(Cuff(a,0),Cuff(a,1),Cuff(b,1),Cuff(b,0),{210,191,158,255});
        Tube(m,Cuff(a,1),Cuff(b,1),.009f,{225,174,96,255});
    }
    // A continuous dark sole and a bright, thin welt keep the weight visibly planted on the floor.
    for(int side:{-1,1})for(int i=0;i<40;++i) {
        auto Edge=[&](float u){Vector3 p=P(u,side>0?0.f:PI);p.y=.048f;p.z*=1.015f;return p;};
        Tube(m,Edge(i/40.f),Edge((i+1)/40.f),.008f,{116,87,49,255});
    }
    m.t.resize(m.p.size()/3*2,0);
    return LoadModelFromMesh(m.Build());
}

Model LeafPlate() {
    MB m;
    auto P=[](float t,float v) {
        float width=.5f*(1-.65f*std::pow(t,3.f));
        return Vector3{.18f+.18f*std::cos(v*1.15f)+.07f*t,.5f-t-.18f*t*t*(1-v*v),v*width};
    };
    auto Emit=[&](float t,float v) {
        Vector3 p=P(t,v),a=Vector3Subtract(P(t+.001f,v),P(t-.001f,v)),b=Vector3Subtract(P(t,v+.001f),P(t,v-.001f));
        Vector3 n=Vector3Normalize(Vector3CrossProduct(b,a));
        Color c=(std::fabs(v)>.89f || t>.95f || t<.035f)?Bronze:Pale;
        c=Shade(c,.96f+.025f*std::cos(v*5+t*8));Vertex(m,p,n,{(v+1)*.5f,t},c);
    };
    for(int r=0;r<18;++r)for(int j=0;j<20;++j){float t=r/18.f,u=(r+1)/18.f,v=j/10.f-1,w=(j+1)/10.f-1;Emit(t,v);Emit(u,w);Emit(u,v);Emit(t,v);Emit(t,w);Emit(u,w);}
    for(int k=0;k<5;++k) {
        float t=.12f+k*.13f;Vector3 a=P(t,0),b=P(t+.14f,0);a.x+=.008f;b.x+=.008f;Tube(m,a,b,.011f,Bronze);
        for(int side:{-1,1}){Vector3 c=P(t+.13f,side*.3f);c.x+=.008f;Tube(m,a,c,.007f,Bronze);}
    }
    m.t.resize(m.p.size()/3*2,0);
    return LoadModelFromMesh(m.Build());
}

Model Helmet() {
    MB m;constexpr int rows=24,sides=72;
    auto Point=[](float u,float a,float inner=0.f){float r=.48f+.035f*std::cos(u*PI*2)-inner;return Vector3{r*std::cos(a),u-.5f,r*std::sin(a)};};
    for(int r=0;r<rows;++r)for(int i=0;i<sides;++i) {
        float u=r/float(rows),v=(r+1)/float(rows),a=-PI+i*2*PI/sides,b=a+2*PI/sides;
        float mid=(a+b)*.5f,y=(u+v)*.5f;
        bool opening=(std::fabs(mid)<.20f && y>.10f && y<.77f) || (std::fabs(mid)<.79f && y>.64f && y<.77f);
        if(opening)continue;
        Color c=(u<.055f || u>.945f)?Bronze:Pale;
        Vector3 p=Point(u,a),q=Point(v,a),s=Point(v,b),t=Point(u,b);
        m.Quad(p,q,s,t,c);
        // Give the face plates thickness around the open visor.
        for(auto edge: {std::pair{p,q},std::pair{s,t}})m.Quad(edge.first,edge.second,Vector3Scale(edge.second,.94f),Vector3Scale(edge.first,.94f),Bronze);
    }
    // Dark recessed interior catches only the ember slit, never a solid painted-on T.
    for(int i=0;i<40;++i) {float a=i*2*PI/40,b=(i+1)*2*PI/40;
        m.Quad(Point(.05f,a,.075f),Point(.91f,a,.075f),Point(.91f,b,.075f),Point(.05f,b,.075f),{12,16,23,255});}
    return LoadModelFromMesh(m.Build());
}

Model Crown(int half) {
    MB m;
    auto P=[](float a,float r,float y){return Vector3{r*std::cos(a),y,r*std::sin(a)};};
    for(int i=half*32;i<(half+1)*32;++i) {
        float a=i*2*PI/64,b=(i+1)*2*PI/64;
        float h=.17f+.006f*std::sin(i*9.f);
        m.Quad(P(a,.5f,0),P(a,.5f,h),P(b,.5f,h),P(b,.5f,0),Bronze);
        m.Quad(P(a,.43f,0),P(b,.43f,0),P(b,.43f,h),P(a,.43f,h),Shade(Bronze,.7f));
        m.Quad(P(a,.5f,h),P(a,.43f,h),P(b,.43f,h),P(b,.5f,h),Pale);
        for(float y:{.025f,.135f})Tube(m,P(a,.506f,y),P(b,.506f,y),.014f,Pale);
        if(i%8==3) {Vector3 c=P((a+b)*.5f,.51f,.08f);Tube(m,Vector3Add(c,{0,-.035f,0}),Vector3Add(c,{0,.035f,0}),.024f,Shade(Bronze,1.4f));}
    }
    for(int i=half*4;i<(half+1)*4;++i) {
        float a=(i+.5f)*PI/4;Vector3 tangent{-std::sin(a),0,std::cos(a)};
        const Vector2 shape[]={{-.095f,.145f},{-.12f,.29f},{-.045f,.36f},{0,i%2?.51f:.61f},{.045f,.36f},{.12f,.29f},{.095f,.145f}};
        Vector3 front[7],back[7];
        for(int k=0;k<7;++k){front[k]=Vector3Add(P(a,.50f,shape[k].y),Vector3Scale(tangent,shape[k].x));back[k]=Vector3Add(P(a,.435f,shape[k].y),Vector3Scale(tangent,shape[k].x));}
        Vector3 center=P(a,.515f,.29f);
        for(int k=0;k<6;++k){m.Tri(front[k],front[k+1],center,k%2?Bronze:Pale);m.Tri(back[k+1],back[k],P(a,.435f,.29f),Bronze);m.Quad(front[k],back[k],back[k+1],front[k+1],Bronze);}
        Tube(m,P(a,.52f,.19f),P(a,.52f,.36f),.015f,Bronze);
    }
    return LoadModelFromMesh(m.Build());
}

Model Sword(MB& blade,MB& runes) {
    MB m;
    const Vector2 profile[]={{.18f,.15f},{.36f,.205f},{1.7f,.235f},{2.13f,.17f},{2.55f,.001f}};
    for(int face:{-1,1})for(int r=0;r<4;++r)for(int band=0;band<4;++band) {
        const float cross[]={-1,-.72f,0,.72f,1};
        auto P=[&](int row,int col){float x=cross[col]*profile[row].y;float z=(col==0||col==4)?0:col==2?.065f:.028f;return Vector3{x,profile[row].x,z*face};};
        Vector3 a=P(r,band),b=P(r+1,band),c=P(r+1,band+1),d=P(r,band+1);
        if(face>0) {std::swap(a,d);std::swap(b,c);}
        blade.Quad(a,b,c,d,band==0||band==3?Color{225,235,245,255}:Color{170,189,210,255});
    }
    for(int face:{-1,1}) {
        auto P=[&](float x,float y){return Vector3{x,y,face*(.069f-.22f*std::fabs(x))};};
        const Color glow{255,157,66,255};
        Tube(runes,P(0,.35f),P(0,1.97f),.0065f,glow);
        for(int k=0;k<7;++k)for(int sign:{-1,1}) {
            float y=.44f+k*.2f,x=(.06f+.02f*std::sin(k*1.7f))*sign;
            Tube(runes,P(0,y),P(x,y+.12f),.0055f,glow);
            Tube(runes,P(x,y+.12f),P(x*1.5f,y+.19f),.004f,glow);
        }
    }
    for(int side:{-1,1}) {
        // Swept solid quillons, with bevelled faces and hooked leaf tips.
        for(int face:{-1,1})for(int r=0;r<20;++r)for(int j=0;j<4;++j) {
            auto P=[&](float t,float v){float y=.16f+.13f*std::sin(t*PI*.8f)-.09f*std::pow(t,5.f);
                return Vector3{side*.59f*t,y+v*.11f*(1-t*.68f),face*(.025f+.04f*(1-v*v))};};
            float t=r/20.f,u=(r+1)/20.f,v=j*.5f-1,w=(j+1)*.5f-1;
            Vector3 a=P(t,v),b=P(u,v),c=P(u,w),d=P(t,w);
            if(face*side<0){std::swap(a,d);std::swap(b,c);}m.Quad(a,b,c,d,j==0||j==3?Shade(Bronze,1.2f):Bronze);
        }
    }
    Tube(m,{0,-.43f,0},{0,.1f,0},.066f,Ink);
    for(int i=0;i<10;++i) {float a=i*2.3f,b=(i+1)*2.3f;Tube(m,{.068f*std::cos(a),-.4f+i*.047f,.068f*std::sin(a)},{.068f*std::cos(b),-.4f+(i+1)*.047f,.068f*std::sin(b)},.01f,Bronze);}
    m.Blob({0,-.48f,0},{.1f,.13f,.1f},Bronze,255,901,8,12);
    return LoadModelFromMesh(m.Build());
}

Vector3 ClothPoint(float t,float v,bool banner) {
    float z=(v-.5f)*(banner?1.1f:1.45f+.6f*t);
    float hem=.17f*std::sin(v*63)+.13f*std::sin(v*117+1.7f);
    return {-.16f-.55f*t+.09f*std::sin(v*PI*12)*(t*.7f+.3f),-2.5f*t+(t>.8f?(t-.8f)*5*hem:0),z};
}

Model Cloth(bool banner) {
    MB m;constexpr int rows=28,cols=36;
    auto Emit=[&](float t,float v,float side) {
        Vector3 p=ClothPoint(t,v,banner),dt=Vector3Subtract(ClothPoint(t+.001f,v,banner),ClothPoint(t-.001f,v,banner));
        Vector3 dv=Vector3Subtract(ClothPoint(t,v+.001f,banner),ClothPoint(t,v-.001f,banner));
        Vector3 n=Vector3Scale(Vector3Normalize(Vector3CrossProduct(dt,dv)),side);
        Vertex(m,p,n,{v,t},WHITE);
    };
    for(int row=0;row<rows;++row)for(int col=0;col<cols;++col) {
        int hem=25+int(1.6f*std::sin(col*1.3f)+std::sin(col*3.1f));
        if(row>hem || (row>21 && (col==4 || col==16 || col==29) && H(row/2,col)>.25f))continue;
        float t=row/float(rows),u=(row+1)/float(rows),v=col/float(cols),w=(col+1)/float(cols);
        Emit(t,v,1);Emit(u,v,1);Emit(u,w,1);Emit(t,v,1);Emit(u,w,1);Emit(t,w,1);
        Emit(t,v,-1);Emit(u,w,-1);Emit(u,v,-1);Emit(t,v,-1);Emit(t,w,-1);Emit(u,w,-1);
    }
    return LoadModelFromMesh(m.Build());
}
}

void Renderer::BuildHollowKing() {
    for(int type:{0,6,7,9,10})kingModels[type]=Sculpt(type);
    kingModels[11]=Sabaton();
    kingModels[1]=Helmet();kingModels[2]=Crown(0);kingModels[5]=Crown(1);
    MB blade,runes;kingModels[3]=Sword(blade,runes);
    kingSwordBlade=LoadModelFromMesh(blade.Build());kingSwordRunes=LoadModelFromMesh(runes.Build());
    kingModels[4]=Cloth(false);kingModels[8]=LeafPlate();kingModels[12]=Cloth(true);
    MB collar;
    for(int layer=0;layer<3;++layer)for(int i=0;i<56;++i) {
        float a=i*2*PI/56,b=(i+1)*2*PI/56;
        auto P=[&](float angle,float r){return Vector3{std::cos(angle)*r*.8f,-.03f*layer-.06f*std::cos(angle)+.02f*std::sin(angle*8),std::sin(angle)*r};};
        collar.Quad(P(a,.45f+layer*.045f),P(b,.45f+layer*.045f),Vector3Add(P(b,.55f+layer*.045f),{0,-.08f,0}),Vector3Add(P(a,.55f+layer*.045f),{0,-.08f,0}),Ink);
    }
    kingModels[13]=LoadModelFromMesh(collar.Build());
    // Fine gold branching embroidery sits in a painted, woven blue fabric texture.
    Image cloth=GenImageColor(512,512,WHITE);auto* pixels=static_cast<Color*>(cloth.data);
    for(int y=0;y<512;++y)for(int x=0;x<512;++x) {
        float u=x/512.f,v=y/512.f,grain=H(x,y,98),fold=.5f+.5f*std::sin(u*PI*13+v*.7f);
        pixels[y*512+x]=Shade(Ink,.76f+.30f*fold+.08f*grain);
    }
    auto Line=[&](int a,int b,int c,int d,int width){for(int i=-width;i<=width;++i)ImageDrawLine(&cloth,a+i,b,c+i,d,{140,112,70,255});};
    Line(256,400,256,105,2);
    for(int k=0;k<8;++k)for(int side:{-1,1}) {
        int y=370-k*30,reach=40+k*9;Line(256,y,256+side*reach,y-42,1);
        Line(256+side*reach,y-42,256+side*(reach+12),y-68,1);
        if(k%2==0)Line(256+side*(reach/2),y-23,256+side*(reach/2+18),y-58,0);
    }
    kingClothTex=LoadTextureFromImage(cloth);UnloadImage(cloth);GenTextureMipmaps(&kingClothTex);SetTextureFilter(kingClothTex,TEXTURE_FILTER_TRILINEAR);
    kingModels[4].materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=kingClothTex;
    kingModels[12].materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=kingClothTex;
    // Aged copper-tin bronze: brown oxidation, restrained verdigris and fresh metal in scratches.
    // Satin bronze keeps a clear metallic highlight; tarnished pockets remain rougher than exposed faces.
    Image metal=GenImageColor(512,512,WHITE),micro=GenImageColor(512,512,WHITE);
    auto* metalPixels=static_cast<Color*>(metal.data);auto* normalPixels=static_cast<Color*>(micro.data);
    auto Noise=[](float x,float y,int period,int seed) {
        int ix=int(std::floor(x)),iy=int(std::floor(y));float u=x-ix,v=y-iy;u=u*u*(3-2*u);v=v*v*(3-2*v);
        auto h=[&](int a,int b){return H((a+period)%period,(b+period)%period,seed);};
        float a=h(ix,iy),b=h(ix+1,iy),c=h(ix,iy+1),d=h(ix+1,iy+1);
        return a+(b-a)*u+(c-a)*v+(a-b-c+d)*u*v;
    };
    for(int y=0;y<512;++y)for(int x=0;x<512;++x) {
        float u=x/512.f,v=y/512.f,broad=Noise(u*9,v*9,9,761),fine=Noise(u*41,v*41,41,762);
        float oxidation=std::clamp((broad-.34f)*1.15f,0.f,.42f);
        float patina=std::clamp((Noise(u*15,v*15,15,763)-.59f)*4.f,0.f,.40f)*(.4f+.6f*fine);
        float pit=H(x/2,y/2,764)>.982f?1.f:0.f;
        Color c=Mix(Color{194,132,62,255},Color{114,78,41,255},oxidation);
        c=Mix(c,Color{52,85,66,255},patina);c=Shade(c,.91f+.12f*fine-.22f*pit);
        metalPixels[y*512+x]=c;
        normalPixels[y*512+x]={U8(128+(fine-.5f)*2),U8(128-pit*4),255,U8(108+64*oxidation+52*patina+20*pit)};
    }
    // Short irregular scored grooves and warm, newly exposed lips; no repeated brushed stripes.
    for(int line=0;line<540;++line) {
        float x=H(line,1,774)*512,y=H(line,2,774)*512,length=5+35*H(line,3,774);
        float angle=-.75f+2.1f*H(line,4,774),dx=std::cos(angle),dy=std::sin(angle);
        for(float t=0;t<length;t+=.55f) {
            int xx=int(x+dx*t)&511,yy=int(y+dy*t)&511,index=yy*512+xx;
            metalPixels[index]=Mix(metalPixels[index],Color{65,40,21,255},.62f);
            int lip=((yy+1)&511)*512+xx;
            metalPixels[lip]=Mix(metalPixels[lip],Color{221,156,75,255},.65f);
            normalPixels[index]={126,124,255,165};normalPixels[lip]={129,131,255,75};
        }
    }
    kingMetalTextures[0]=LoadTextureFromImage(metal);kingMetalTextures[1]=LoadTextureFromImage(micro);
    UnloadImage(metal);UnloadImage(micro);
    for(auto& texture:kingMetalTextures){GenTextureMipmaps(&texture);SetTextureFilter(texture,TEXTURE_FILTER_TRILINEAR);SetTextureWrap(texture,TEXTURE_WRAP_REPEAT);}
    BuildThroneStorm();
}
