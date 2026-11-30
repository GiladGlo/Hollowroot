#include "R3DInternal.h"

// Cave3D.inl - Crystal Caves dressing (region 1): rock ledges on stone pillars, stalactites and stalagmites, the cave
// ceiling and back wall, and glowing crystal clusters (drawn every frame with self-light, and lighting the scene).
// Included from Render3D.cpp (namespace-level helpers + Renderer members).

namespace r3d {
const Color CAVE_ROCK = { 70, 74, 86, 255 }, CAVE_ROCK_DARK = { 42, 45, 56, 255 }, CAVE_MOSS = { 60, 104, 98, 255 };
const Color CRYSTAL_COLS[4] = { { 90, 210, 255, 255 }, { 170, 110, 255, 255 }, { 110, 255, 200, 255 }, { 255, 130, 210, 255 } };

// a tapering, slightly kinked rock spike from `base` along `dir` (stalactite: dir down; stalagmite: up)
void Spike(MB& mb, Vector3 base, Vector3 dir, float len, float r, Color c, int seed) {
    std::vector<Vector3> pts; std::vector<float> rad;
    const int n = 5;
    for (int i = 0; i <= n; ++i) {
        float u = (float)i / n;
        Vector3 q = Vector3Add(base, Vector3Scale(dir, len * u));
        q.x += (H(seed, i, 1) - 0.5f) * r * 0.5f * u; q.z += (H(seed, i, 2) - 0.5f) * r * 0.5f * u;
        pts.push_back(q); rad.push_back(r * (1.0f - 0.93f * std::pow(u, 0.8f)) + 0.005f);
    }
    Tube(mb, pts, rad, 7, c, 0.0f);
}

// Weathered limestone shelves retain the exact tile span and walk height. Supports and chips are visual only.
void BuildCaveLedge(MB& mb, float xa, float xb, float top, int seed, const std::function<float(float, float)>& groundUnder,
                    std::vector<Renderer::CaveCrystal>& crystals) {
    const float len=xb-xa, center=(xa+xb)*0.5f;
    const float thickness=0.68f+0.27f*H(seed,81);
    const Color limestone={113,115,105,255}, shadowStone={72,77,73,255}, mineral={155,151,129,255}, moss={69,88,65,255};
    const int nx=std::max(8,(int)(len*5)),nz=12,layers=7;
    auto TopPoint=[&](int i,int j) {
        const float u=i/(float)nx,v=j/(float)nz;
        float x=xa+len*u;
        const float back=-2.20f-0.17f*std::sin(u*5+H(seed,82)*6);
        const float front=0.42f+0.17f*std::sin(u*7+H(seed,83)*6)+0.19f*VN(u*17,0,seed);
        const float z=back+(front-back)*v;
        // Keep the contact surface aligned with gameplay, including both ends of the platform.
        const float edge=std::clamp((std::fabs(z)-0.22f)*0.8f,0.0f,1.0f);
        if(i==0) x+=0.11f*edge; else if(i==nx) x-=0.09f*edge;
        const float y=top-0.008f-edge*(0.035f+0.105f*VN(x*4,z*4,seed+5));
        return Vector3{x,y,z};
    };
    auto StoneColour=[&](Vector3 q,float depth,bool horizontal) {
        const float broad=FBM(q.x*1.7f,q.z*2+q.y*0.35f,seed+4),grain=VN(q.x*15,q.z*17+q.y*13,seed+9);
        Color c=Mix(limestone,shadowStone,0.18f+depth*0.46f);
        c=Shade(c,0.86f+0.20f*broad+0.07f*grain);
        if(horizontal&&q.z<-0.45f&&broad>0.61f) c=Mix(c,moss,(broad-0.61f)*1.8f);
        return c;
    };
    for(int i=0;i<nx;++i) for(int j=0;j<nz;++j) {
        const Vector3 a=TopPoint(i,j),b=TopPoint(i+1,j),c=TopPoint(i+1,j+1),d=TopPoint(i,j+1);
        QuadC(mb,a,d,c,b,StoneColour(a,0,true),StoneColour(d,0,true),StoneColour(c,0,true),StoneColour(b,0,true));
    }
    std::vector<Vector3> rim;
    for(int i=0;i<=nx;++i) rim.push_back(TopPoint(i,nz));
    for(int j=nz-1;j>=0;--j) rim.push_back(TopPoint(nx,j));
    for(int i=nx-1;i>=0;--i) rim.push_back(TopPoint(i,0));
    for(int j=1;j<nz;++j) rim.push_back(TopPoint(0,j));
    auto LayerPoint=[&](int k,int layer) {
        const Vector3 q=rim[(size_t)k%rim.size()];
        const float u=layer/(float)layers;
        if(layer==0) return q;
        const float rough=VN(q.x*3+layer*0.61f,q.z*3,seed+19)-0.5f;
        // Erosion undercuts different strata by different amounts, rather than beveling a thin slab.
        const float retreat=0.10f*u+0.10f*u*u+(layer%2 ? 0.026f : -0.018f);
        return Vector3{center+(q.x-center)*(1-retreat)+rough*0.08f,
            top-thickness*u*(0.80f+0.27f*VN(q.x*1.2f,q.z,seed+12))+rough*0.055f,
            -0.92f+(q.z+0.92f)*(1-retreat)+rough*0.10f};
    };
    for(int layer=0;layer<layers;++layer) for(int k=0;k<(int)rim.size();++k) {
        const Vector3 a=LayerPoint(k,layer),b=LayerPoint(k,layer+1),c=LayerPoint(k+1,layer+1),d=LayerPoint(k+1,layer);
        const float depth=(layer+0.5f)/layers;
        auto col=[&](Vector3 q) {
            Color c=StoneColour(q,depth,false);
            return layer==1||layer==4 ? Mix(c,mineral,0.08f) : layer==2||layer==5 ? Shade(c,0.96f) : c;
        };
        QuadC(mb,a,b,c,d,col(a),col(b),col(c),col(d));
        // Thin pale calcite deposits in isolated places, following the rock surface.
        if(k<nx&&layer<layers-1&&H(seed,k,93)>0.88f) {
            const Vector3 l=Vector3Add(Vector3Lerp(a,d,0.45f),{0,0,0.003f}),r=Vector3Add(Vector3Lerp(a,d,0.58f),{0,0,0.003f});
            const Vector3 lb=Vector3Add(Vector3Lerp(b,c,0.38f),{0,0,0.003f}),rb=Vector3Add(Vector3Lerp(b,c,0.53f),{0,0,0.003f});
            QuadC(mb,l,lb,rb,r,Mix(col(a),mineral,0.40f),Mix(col(b),mineral,0.27f),Mix(col(c),mineral,0.27f),Mix(col(d),mineral,0.40f));
        }
    }
    const Vector3 underside={center,top-thickness*0.94f,-0.92f};
    for(int k=0;k<(int)rim.size();++k) mb.Tri(underside,LayerPoint(k+1,layers),LayerPoint(k,layers),Shade(shadowStone,0.88f));

    // Broad asymmetric buttress behind the walking plane: merges into the floor and rear rock mass.
    const float supportX=xa+len*(0.35f+0.25f*H(seed,94));
    const float shoulder=std::clamp(len*0.48f,1.10f,3.20f);
    const float ground=groundUnder(supportX,shoulder*1.55f);
    if(ground<top-0.60f) {
        const float height=top-ground;
        const int rows=std::clamp((int)(height*9),32,192),sides=96;
        auto Buttress=[&](float u,float angle) {
            // Several leaning ridges share one weathered rock mass. All angular noise is periodic at the seam.
            const float flare=0.82f+0.72f*std::pow(1-u,1.45f);
            const float wave=VN(std::cos(angle)*2.5f+u*0.8f,std::sin(angle)*2.5f+u*2.4f,seed+96);
            const float fold=0.10f*std::cos(angle*3+seed+u*1.9f)+0.055f*std::cos(angle*5-u*3+seed);
            const float bedding=0.018f*std::sin((ground+height*u)*10+std::sin(angle*2+seed));
            float crevices=0;
            for(int crack=0;crack<4;++crack) {
                const float centerAngle=0.30f+crack*0.95f+0.12f*std::sin(u*4+seed+crack);
                const float distance=std::atan2(std::sin(angle-centerAngle),std::cos(angle-centerAngle));
                crevices+=(0.055f+0.02f*H(seed,crack,121))*std::exp(-distance*distance/0.0035f);
            }
            const float ridge=0.83f+0.22f*wave+fold+bedding-crevices;
            const float rx=shoulder*flare,rz=1.85f+0.45f*(1-u);
            return Vector3{supportX+0.25f*(1-u)+0.14f*std::sin(u*4+seed)+std::cos(angle)*rx*ridge,
                ground-0.40f+(height+0.15f)*u+0.025f*std::sin(angle*3+seed),
                -2.72f-0.45f*(1-u)+std::sin(angle)*rz*ridge};
        };
        auto Normal=[&](float u,float angle) {
            const Vector3 vertical=Vector3Subtract(Buttress(std::min(1.0f,u+0.0005f),angle),Buttress(std::max(0.0f,u-0.0005f),angle));
            const Vector3 around=Vector3Subtract(Buttress(u,angle+0.001f),Buttress(u,angle-0.001f));
            return Vector3Normalize(Vector3CrossProduct(vertical,around));
        };
        auto SupportColour=[&](Vector3 q) {
            const float bend=VN(q.x*1.2f,q.z*1.2f,seed+130)*0.65f;
            const float strata=0.5f+0.5f*std::sin(q.y*8.5f+bend);
            const float seam=std::pow(0.5f+0.5f*std::sin(q.y*2.3f+bend),18.0f);
            Color c=Shade(StoneColour(q,0.32f,false),0.92f+0.065f*strata-0.065f*seam);
            if(q.y<ground+0.65f) c=Mix(c,moss,0.12f);
            return c;
        };
        for(int i=0;i<rows;++i) for(int k=0;k<sides;++k) {
            const float u=i/(float)rows,v=(i+1)/(float)rows,a=k*2*PI/sides,b=(k+1)*2*PI/sides;
            const Vector3 p0=Buttress(u,a),p1=Buttress(v,a),p2=Buttress(v,b),p3=Buttress(u,b);
            const size_t first=mb.p.size();
            QuadC(mb,p0,p1,p2,p3,SupportColour(p0),SupportColour(p1),SupportColour(p2),SupportColour(p3));
            // Analytic surface normals remove tessellation shading while retaining the carved crevices.
            const Vector3 normals[6]={Normal(u,a),Normal(v,a),Normal(v,b),Normal(u,a),Normal(v,b),Normal(u,b)};
            for(int j=0;j<6;++j) {mb.n[first+j*3]=normals[j].x;mb.n[first+j*3+1]=normals[j].y;mb.n[first+j*3+2]=normals[j].z;}
        }
        // Partly buried, worn boulders blend the foot into the floor, with smooth ellipsoidal normals.
        for(int k=0;k<7;++k) {
            const float x=supportX+(H(seed,k,99)-0.5f)*shoulder*2.1f,y=groundUnder(x,0.36f);
            const Vector3 at={x,y+0.06f,-1.82f+(H(seed,k,101)-0.5f)*0.7f};
            const Vector3 radius={0.35f+H(seed,k,102)*0.45f,0.22f+H(seed,k,103)*0.25f,0.40f+H(seed,k,104)*0.30f};
            const size_t first=mb.p.size();
            // Dense geometry gets a coherent worn shape, rather than independently jittered triangles.
            constexpr int lat=16,lon=32;
            auto point=[&](int i,int j) {
                const float u=i*PI/lat,a=j*2*PI/lon;
                const Vector3 d={std::sin(u)*std::cos(a),std::cos(u),std::sin(u)*std::sin(a)};
                const float wear=0.94f+0.10f*VN(d.x*2+d.y,d.z*2+d.y,seed+k);
                return Vector3{at.x+d.x*radius.x*wear,at.y+d.y*radius.y*wear,at.z+d.z*radius.z*wear};
            };
            for(int i=0;i<lat;++i) for(int j=0;j<lon;++j) {
                const Vector3 a=point(i,j),b=point(i+1,j),c=point(i+1,j+1),d=point(i,j+1);
                QuadC(mb,a,d,c,b,SupportColour(a),SupportColour(d),SupportColour(c),SupportColour(b));
            }
            for(size_t i=first;i<mb.p.size();i+=3) {
                const Vector3 n=Vector3Normalize({(mb.p[i]-at.x)/(radius.x*radius.x),(mb.p[i+1]-at.y)/(radius.y*radius.y),(mb.p[i+2]-at.z)/(radius.z*radius.z)});
                mb.n[i]=n.x;mb.n[i+1]=n.y;mb.n[i+2]=n.z;
            }
        }
    }
    for(int k=0;k<std::max(2,(int)(len*1.4f));++k) {
        const float u=0.10f+0.80f*H(seed,k,112),x=xa+len*u;
        const float z=0.15f+0.14f*H(seed,k,113);
        mb.Blob({x,top-thickness*0.50f,z-0.14f},{0.22f+0.17f*H(seed,k,114),0.20f+0.10f*H(seed,k,115),0.20f},
            Shade(limestone,0.77f+0.12f*H(seed,k,116)),255,seed+k*13,5,9);
    }
    // Fine hairline cracks across the flat cap, away from the platform's jump silhouette.
    for(int k=0;k<std::max(1,(int)len);++k) {
        const float x=xa+len*(0.15f+0.70f*H(seed,k,106));
        Vector3 prev={x,top-0.005f,-0.12f};
        for(int j=1;j<=4;++j) {
            Vector3 next={std::clamp(x+0.09f*j+(H(seed,k,j)-0.5f)*0.08f,xa+0.03f,xb-0.03f),top-0.005f,-0.12f+j*0.055f};
            const Vector3 delta={0.005f,0,0};
            mb.Quad(Vector3Subtract(prev,delta),Vector3Subtract(next,delta),Vector3Add(next,delta),Vector3Add(prev,delta),Shade(shadowStone,0.65f));
            prev=next;
        }
    }
    // Only occasional small mineral drips, rather than a fringe of identical spikes.
    for(int k=0;k<(int)len;++k) if(H(seed,k,107)<0.22f) {
        const float x=xa+len*(0.15f+0.70f*H(seed,k,108));
        Spike(mb,{x,top-thickness*0.75f,-0.40f},{0,-1,0},0.12f+0.23f*H(seed,k,109),0.045f,shadowStone,seed+k);
    }
    if (H(seed, 13) < 0.55f) {                                       // a crystal cluster at the back of the ledge
        Color c = CRYSTAL_COLS[(int)(H(seed, 14) * 4) % 4];
        float x = xa + len * (0.2f + 0.6f * H(seed, 15));
        for (int k = 0; k < 3 + (int)(H(seed, 16) * 3); ++k)
            crystals.push_back({ { x + (H(seed, k, 17) - 0.5f) * 0.5f, top - 0.05f, -1.35f + 0.3f * H(seed, k, 18) }, 0.25f + 0.35f * H(seed, k, 19), 0.06f + 0.04f * H(seed, k, 20),
                                 H(seed, k, 21) * 6.28f, (H(seed, k, 22) - 0.5f) * 0.7f, (H(seed, k, 23) - 0.5f) * 0.7f, c, k == 0 });
    }
}

void CrystalCluster(std::vector<Renderer::CaveCrystal>& out, Vector3 p, float s, int seed, bool light) {
    Color c = CRYSTAL_COLS[(int)(H(seed, 1) * 4) % 4];
    int n = 4 + (int)(H(seed, 2) * 5);
    for (int k = 0; k < n; ++k) {
        float big = k == 0 ? 1.0f : 0.45f + 0.5f * H(seed, k, 3);
        out.push_back({ { p.x + (H(seed, k, 4) - 0.5f) * 0.6f * s, p.y - 0.05f, p.z + (H(seed, k, 5) - 0.5f) * 0.45f * s }, (0.5f + 0.6f * big) * s, (0.09f + 0.06f * big) * s,
                        H(seed, k, 6) * 6.28f, (H(seed, k, 7) - 0.5f) * (k == 0 ? 0.2f : 0.9f), (H(seed, k, 8) - 0.5f) * (k == 0 ? 0.2f : 0.9f), c, light && k == 0 });
    }
}
// plank-and-rope bridge from xa to xb at walking height `top` (planks sag a hair; hand ropes sag more)
void Seg(MB& mb, Vector3 a, Vector3 b, float r, Color c, int sides = 5) {
    Vector3 d = Vector3Subtract(b, a);
    float len = Vector3Length(d);
    if (len < 1e-4f) return;
    Matrix m = MatrixMultiply(QuaternionToMatrix(QuaternionFromVector3ToVector3({ 0, 1, 0 }, Vector3Scale(d, 1.0f / len))), MatrixTranslate(a.x, a.y, a.z));
    PrismM(mb, m, r, r, len, sides, c);
}
void BuildBridge(MB& mb, float xa, float xb, float top, bool cave, int seed, std::vector<Vector3>& glowsOut) {
    const Color wood = cave ? Color{ 104, 84, 66, 255 } : Color{ 128, 98, 66, 255 }, rope = { 150, 128, 92, 255 }, post = { 92, 70, 52, 255 };
    const float x0 = xa - 0.45f, x1 = xb + 0.45f, L = x1 - x0, zr = 0.95f, zc = -0.15f;
    auto Sag = [&](float x, float amt) { float u = std::clamp((x - x0) / L, 0.0f, 1.0f); return amt * std::sin(u * PI); };
    for (float x = x0 + 0.15f; x < x1 - 0.1f; x += 0.3f) {                   // planks, slightly irregular, a few missing/broken
        int k = (int)((x - x0) * 10) + seed * 13;
        if (H(k, 1, 501) < 0.06f && x > xa + 0.5f && x < xb - 0.5f) continue;
        float w = 0.24f + 0.03f * H(k, 2, 502), len = 1.75f + 0.25f * H(k, 3, 503);
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixScale(w, 0.07f, len), MatrixRotateY((H(k, 4, 504) - 0.5f) * 0.12f)),
                                  MatrixTranslate(x, top - 0.04f - Sag(x, 0.06f), zc + (H(k, 5, 505) - 0.5f) * 0.12f));
        mb.BoxM(m, Shade(wood, 0.78f + 0.35f * H(k, 6, 506)));
    }
    for (int sd = -1; sd <= 1; sd += 2) {                                       // stringers under the planks
        const float z = zc + sd * 0.7f;
        for (int i = 0; i < 12; ++i) {
            float xa_ = x0 + L * i / 12, xb_ = x0 + L * (i + 1) / 12;
            Seg(mb, { xa_, top - 0.11f - Sag(xa_, 0.06f), z }, { xb_, top - 0.11f - Sag(xb_, 0.06f), z }, 0.035f, Shade(rope, 0.8f));
        }
        const float zp = zc + sd * zr;
        for (float px : { x0 + 0.05f, x1 - 0.05f }) {                           // posts at both banks
            Seg(mb, { px, top - 0.35f, zp }, { px, top + 1.05f, zp }, 0.07f, post, 6);
            if (cave) {
                Vector3 lp = { px, top + 1.12f, zp };
                mb.Blob(lp, { 0.09f, 0.11f, 0.09f }, { 110, 230, 255, 255 }, 255, seed + (int)(px * 10), 3, 5);   // glow-crystal lantern
                glowsOut.push_back(lp);
            } else mb.Blob({ px, top + 1.07f, zp }, { 0.09f, 0.05f, 0.09f }, Shade(post, 0.8f), 255, seed, 3, 5);
        }
        Vector3 prev{};                                                          // hand rope (sagging), with hangers down to the planks
        const int n = 16;
        for (int i = 0; i <= n; ++i) {
            float x = x0 + 0.05f + (L - 0.1f) * i / n;
            Vector3 p = { x, top + 0.98f - Sag(x, 0.38f), zp };
            if (i > 0) Seg(mb, prev, p, 0.022f, rope, 4);
            if (i > 0 && i < n && i % 2 == 0) Seg(mb, p, { x, top - 0.02f - Sag(x, 0.06f), zc + sd * 0.72f }, 0.012f, Shade(rope, 0.85f), 3);
            prev = p;
        }
    }
}
// The source of a lava flow: a rock outcrop at the back of the road with a dark tunnel the lava pours out of
// (xa..xb = the flow's columns in world units, y = lava surface on the road). DrawLava's path starts inside this tunnel.
void BuildLavaSource(MB& mb, float xa, float xb, float y, int seed) {
    const float l = xa - 0.02f, r = xb + 0.02f, fy = y + LAVA_MOUTH_Y, top = fy + LAVA_MOUTH_H, lip = LAVA_LIP_Z, back = -8.4f;
    const Color dark{ 12, 8, 7, 255 }, rock = Shade(CAVE_ROCK_DARK, 0.75f), heat{ 110, 48, 28, 255 };
    auto Q2 = [&](Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color ca, Color cb, Color cc, Color cd) {   // two-sided: visible from either side
        QuadC(mb, a, b, c, d, ca, cb, cc, cd); QuadC(mb, d, c, b, a, cd, cc, cb, ca);
    };
    // tunnel interior: glowing near the mouth, black deeper in
    Q2({ l, fy - 0.3f, back }, { r, fy - 0.3f, back }, { r, top + 0.2f, back }, { l, top + 0.2f, back }, dark, dark, dark, dark);
    Q2({ l, fy - 0.3f, lip }, { l, fy - 0.3f, back }, { l, top, back }, { l, top, lip }, heat, dark, dark, Shade(heat, 0.6f));
    Q2({ r, fy - 0.3f, back }, { r, fy - 0.3f, lip }, { r, top, lip }, { r, top, back }, dark, heat, Shade(heat, 0.6f), dark);
    Q2({ l, top, lip }, { l, top, back }, { r, top, back }, { r, top, lip }, Shade(heat, 0.5f), dark, dark, Shade(heat, 0.5f));
    Q2({ l, fy - 0.06f, lip }, { r, fy - 0.06f, lip }, { r, fy - 0.06f, back }, { l, fy - 0.06f, back }, heat, heat, dark, dark);
    // the rock face under the mouth (the lava pours over it)
    Q2({ l, y - 0.8f, lip }, { r, y - 0.8f, lip }, { r, fy - 0.06f, lip }, { l, fy - 0.06f, lip }, Shade(heat, 0.8f), Shade(heat, 0.8f), heat, heat);
    // jambs and lintel framing the mouth
    for (int side = 0; side < 2; ++side)
        for (float yy = y - 0.5f; yy < top + 0.3f; ) {                 // rough, uneven rock jambs (not masonry)
            int k = (int)(yy * 10);
            Vector3 rad = { 0.45f + 0.45f * H(seed, side, k), 0.35f + 0.45f * H(seed, k, 3 + side), 0.55f + 0.4f * H(seed, k, 5 + side) };
            float bx = side ? r + rad.x * 0.75f + 0.3f * (H(seed, k, 7) - 0.3f) : l - rad.x * 0.75f - 0.3f * (H(seed, k, 7) - 0.3f);
            mb.Blob({ bx, yy + rad.y * 0.6f, lip - 0.3f - 0.5f * H(seed, k, 8) }, rad, Mix(rock, heat, yy < fy ? 0.35f : 0.12f), 255, seed + side * 31 + k, 4, 7);
            yy += rad.y * (0.9f + 0.6f * H(seed, k, 9));
        }
    for (float x = l - 0.5f; x <= r + 0.5f; ) {                           // a rough lintel: boulders of mixed sizes, slightly sagging
        int k = (int)(x * 13);
        Vector3 rad = { 0.35f + 0.4f * H(seed, k, 11), 0.3f + 0.35f * H(seed, k, 12), 0.5f + 0.4f * H(seed, k, 13) };
        mb.Blob({ x + rad.x * 0.5f, top + rad.y * 0.75f + 0.25f * (H(seed, k, 14) - 0.5f), lip - 0.25f - 0.5f * H(seed, k, 15) }, rad, Mix(rock, heat, 0.12f + 0.12f * H(seed, k, 16)), 255, seed + k, 4, 7);
        x += rad.x * (1.1f + 0.5f * H(seed, k, 17));
    }
    for (int i = 0; i < 4; ++i)                                       // drips over the opening
        Spike(mb, { l + (r - l) * (0.15f + 0.7f * H(seed, i, 9)), top + 0.05f, lip + 0.05f }, { 0, -1, 0 }, 0.25f + 0.35f * H(seed, i, 10), 0.07f, Shade(rock, 0.8f), seed + i * 7);
    // the outcrop itself: big boulders behind and beside the mouth, sloping down into the cave floor at the sides
    const float w = r - l;
    for (int i = 0; i < 14; ++i) {
        float u = H(seed, i, 20), side = u < 0.5f ? -1.0f : 1.0f, out = std::fabs(u - 0.5f) * 2;   // 0 at the mouth .. 1 far out
        Vector3 rad = { 0.9f + 0.9f * H(seed, i, 21), 0.8f + 0.9f * H(seed, i, 22), 1.0f + 0.8f * H(seed, i, 23) };
        float bx = side < 0 ? l - 0.6f - rad.x * 0.5f - out * 2.2f : r + 0.6f + rad.x * 0.5f + out * 2.2f;
        float by = y + (top + 0.6f - y) * (1.0f - out * 0.75f) - rad.y * 0.4f;
        float bz = lip - 0.6f - rad.z * 0.6f - 1.6f * H(seed, i, 24);
        mb.Blob({ bx, by, bz }, rad, Shade(CAVE_ROCK_DARK, 0.6f + 0.3f * H(seed, i, 25)), 255, seed + 100 + i, 4, 8);
    }
    for (int i = 0; i < 6; ++i) {                                     // cap over the tunnel roof
        Vector3 rad = { 0.8f + 0.6f * H(seed, i, 30), 0.6f + 0.5f * H(seed, i, 31), 1.0f + 0.7f * H(seed, i, 32) };
        mb.Blob({ l - 0.4f + (w + 0.8f) * H(seed, i, 33), top + 0.5f + rad.y * 0.6f, lip - 0.9f - 2.2f * H(seed, i, 34) }, rad, Shade(CAVE_ROCK_DARK, 0.6f + 0.3f * H(seed, i, 35)), 255, seed + 200 + i, 4, 8);
    }
    for (int i = 0; i < 3; ++i)                                       // a stalagmite or two on the shoulders
        if (H(seed, i, 40) < 0.7f)
            Spike(mb, { (i % 2 ? r + 1.6f : l - 1.6f) + (H(seed, i, 41) - 0.5f), top - 0.4f, lip - 1.6f - H(seed, i, 42) }, { 0, 1, 0 }, 1.0f + 1.4f * H(seed, i, 43), 0.3f + 0.15f * H(seed, i, 44), Shade(CAVE_ROCK, 0.8f), seed + 300 + i);
}

} // namespace

// lava flows crossing the path: one continuous scrolling surface that pours out of the tunnel mouth behind the road,
// runs across it and rolls over the front edge down the cliff. Edges are darker crust; the texture stretches where the
// flow is steep, so the falls run faster than the flat stretch.
namespace {
struct LavaPt { float z, y, v, nz, ny, fall; };   // centre line in (z, y), texture distance, outward normal, 0..1 down the cliff
void LavaPath(float y, std::vector<LavaPt>& out) {
    std::vector<Vector2> p;
    const float fy = y + LAVA_MOUTH_Y, z0 = LAVA_LIP_Z - 0.1f, z1 = LAVA_LIP_Z + 1.05f, zf = ZF + 0.45f, rr = 0.4f;
    p.push_back({ -8.3f, fy }); p.push_back({ -6.6f, fy }); p.push_back({ z0 - 0.5f, fy });
    for (int i = 0; i <= 10; ++i) { float t = i / 10.0f, s = t * t * (3 - 2 * t); p.push_back({ z0 + (z1 - z0) * t, fy + (y - fy) * s }); }   // cascade over the mouth lip
    for (int i = 1; i <= 6; ++i) p.push_back({ z1 + (zf - rr - z1) * i / 6.0f, y });
    for (int i = 1; i <= 7; ++i) { float a = i / 7.0f * PI * 0.5f; p.push_back({ zf - rr + rr * std::sin(a), y - rr + rr * std::cos(a) }); }   // roll over the front edge
    for (int i = 1; i <= 8; ++i) { float d = 9.0f * i / 8.0f; p.push_back({ zf + 0.1f * std::min(1.0f, d), y - rr - d }); }
    out.clear();
    float v = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        Vector2 t = i + 1 < p.size() ? Vector2Subtract(p[i + 1], p[i]) : Vector2Subtract(p[i], p[i - 1]);
        if (i > 0 && i + 1 < p.size()) t = Vector2Subtract(p[i + 1], p[i - 1]);
        t = Vector2Normalize(t);
        if (i > 0) { Vector2 d = Vector2Subtract(p[i], p[i - 1]); float ds = Vector2Length(d), steep = std::fabs(d.y) / std::max(ds, 1e-4f); v += ds / (1.0f + 1.6f * steep); }
        out.push_back({ p[i].x, p[i].y, v, -t.y, t.x, std::clamp((y - rr - p[i].y) / 9.0f, 0.0f, 1.0f) });
    }
}
}

void Renderer::DrawLava(const Game& g) {
    if (lavaSpans.empty() || lavaTex.id == 0) return;
    const float cx = cam.target.x;
    static std::vector<LavaPt> path;
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    for (const auto& ls : lavaSpans) {
        if (ls.x1 < cx - 24 || ls.x0 > cx + 24) continue;
        const float y = ls.y + 0.02f * std::sin(g.time * 1.1f + ls.x0);
        LavaPath(y, path);
        const float xs[4] = { ls.x0 - 0.06f, ls.x0 + 0.38f, ls.x1 - 0.38f, ls.x1 + 0.06f };   // crust | hot core | crust
        for (int layer = 0; layer < 2; ++layer) {
            if (layer == 1) BeginBlendMode(BLEND_ADDITIVE);
            const float sp = layer ? 0.13f : 0.07f, rep = layer ? 0.55f : 0.33f, off = g.time * sp;
            rlSetTexture(lavaTex.id);
            rlBegin(RL_QUADS);
            for (size_t i = 0; i + 1 < path.size(); ++i)
                for (int c = 0; c < 3; ++c) {
                    const LavaPt* q[2] = { &path[i], &path[i + 1] };
                    for (int k : { 0, 1, 3, 2 }) {                       // (i,c) (i+1,c) (i+1,c+1) (i,c+1)
                        const LavaPt& P = *q[k == 1 || k == 3 ? 1 : 0];
                        const int col = c + (k >= 2 ? 1 : 0);
                        const bool edge = col == 0 || col == 3;
                        float wob = (P.fall < 0.01f && P.ny > 0.9f) ? 0.03f * std::sin(P.z * 1.7f + g.time * 2.0f) * (edge ? 0.3f : 1.0f) : 0.0f;
                        float lift = wob + (edge ? -0.015f : 0.02f) + layer * 0.008f;
                        unsigned char a = (unsigned char)((layer ? 120 : 255) * (1.0f - 0.6f * P.fall) * (layer && edge ? 0.35f : 1.0f));
                        if (edge) rlColor4ub(120, 70, 60, a); else rlColor4ub(255, 255, 255, a);
                        rlTexCoord2f(xs[col] * rep + layer * 0.37f, P.v * rep - off);
                        rlVertex3f(xs[col], P.y + P.ny * lift, P.z + P.nz * lift);
                    }
                }
            rlEnd();
            rlSetTexture(0);
            rlDrawRenderBatchActive();
            if (layer == 1) EndBlendMode();
        }
        const float mx = (ls.x0 + ls.x1) * 0.5f, w = ls.x1 - ls.x0, fy = ls.y + LAVA_MOUTH_Y;
        for (int k = 0; k < 4; ++k) glows.push_back({ { mx + w * 0.3f * std::sin(k * 1.9f), ls.y + 0.25f, -2.6f + 1.2f * k }, 1.1f, { 255, 110, 30, 60 } });
        glows.push_back({ { mx, fy + 0.7f, LAVA_LIP_Z - 0.3f }, 1.6f, { 255, 120, 40, 80 } });          // the glowing tunnel mouth
        glows.push_back({ { mx, ls.y + 0.3f, LAVA_LIP_Z + 1.2f }, 1.3f, { 255, 150, 60, 70 } });        // where the cascade lands
        if (FR(0, 1) < frameDt * 9) SpawnFlame({ FR(ls.x0, ls.x1), ls.y + 0.05f, FR(-3.6f, 0.8f) }, { FR(-0.1f, 0.1f), FR(0.6f, 1.3f), 0 }, FR(0.5f, 0.9f), FR(0.04f, 0.08f), 3, { 255, 170, 60, 255 });
        if (FR(0, 1) < frameDt * 6) SpawnFlame({ FR(ls.x0, ls.x1), ls.y + 0.15f, LAVA_LIP_Z + FR(0.9f, 1.4f) }, { FR(-0.4f, 0.4f), FR(1.0f, 2.0f), FR(0.0f, 0.5f) }, FR(0.4f, 0.8f), FR(0.04f, 0.07f), 3, { 255, 200, 90, 255 });   // splash sparks
        if (FR(0, 1) < frameDt * 3) SpawnFlame({ FR(ls.x0, ls.x1), ls.y + 0.2f, LAVA_LIP_Z + FR(0.8f, 1.5f) }, { 0, FR(0.4f, 0.7f), 0 }, FR(1.6f, 2.4f), FR(0.35f, 0.55f), 5, { 120, 110, 108, 255 });   // steam
        if (FR(0, 1) < frameDt * 2) SpawnFlame({ FR(ls.x0, ls.x1), ls.y - 2.5f, ZF + 0.9f }, { 0, FR(0.5f, 0.9f), 0.1f }, FR(1.8f, 2.6f), FR(0.4f, 0.6f), 5, { 110, 100, 98, 255 });          // steam rising from the fall
    }
    rlEnableBackfaceCulling();
}

void Renderer::DrawCaveCrystals(const Game& g) {
    const float cx = cam.target.x;
    for (const auto& cr : caveCrystals) {
        if (std::fabs(cr.p.x - cx) > 24) continue;
        Matrix m = MatrixMultiply(MatrixMultiply(MatrixMultiply(MatrixScale(cr.w, cr.h, cr.w), MatrixRotateY(cr.ry)), MatrixRotateXYZ({ cr.tx, 0, cr.tz })), MatrixTranslate(cr.p.x, cr.p.y, cr.p.z));
        Part(crystalM, m, Mix(cr.c, Color{ 255, 255, 255, 255 }, 0.25f), shadowPass ? 0.0f : 0.7f);
        if (!shadowPass) {
            float pulse = 0.8f + 0.2f * std::sin(g.time * 1.3f + cr.p.x * 3 + cr.p.z);
            glows.push_back({ { cr.p.x, cr.p.y + cr.h * 0.5f, cr.p.z }, cr.h * 0.9f + 0.2f, { cr.c.r, cr.c.g, cr.c.b, (unsigned char)(22 * pulse) } });
        }
    }
}

void Renderer::CaveLights(const Game& g) {                         // the brightest crystal clusters near the camera light the cave
    const float cx = cam.target.x;
    {                                                                    // the nearest light shaft and the river cast real light
        const Shaft* best = nullptr;
        for (const auto& s : caveShafts) if (std::fabs(s.p.x - cx) < 14 && (!best || std::fabs(s.p.x - cx) < std::fabs(best->p.x - cx))) best = &s;
        if (best) lights.push_back({ { best->p.x + 0.3f, best->p.y + 1.3f, best->p.z }, 6.5f, { 0.72f, 0.84f, 1.0f }, 1.5f * (0.85f + 0.15f * std::sin(g.time * 0.7f + best->ph)) });
        if (!riverY.empty()) lights.push_back({ { cx, riverY[std::clamp((int)cx, 0, (int)riverY.size() - 1)] + 0.9f, -12.5f }, 9.0f, { 0.3f, 0.85f, 0.9f }, 0.9f });
    }
    for (const auto& ls : lavaSpans) {                                   // lava flows light the cave orange
        if (std::fabs((ls.x0 + ls.x1) * 0.5f - cx) > 18 || lights.size() >= 11) continue;
        float fl = 0.9f + 0.1f * std::sin(g.time * 3.1f + ls.x0) + 0.05f * std::sin(g.time * 7.3f);
        lights.push_back({ { (ls.x0 + ls.x1) * 0.5f, ls.y + 0.7f, -0.6f }, 7.5f, { 1.0f, 0.42f, 0.12f }, 3.2f * fl });
        lights.push_back({ { (ls.x0 + ls.x1) * 0.5f, ls.y + LAVA_MOUTH_Y + 0.6f, LAVA_LIP_Z + 0.5f }, 6.0f, { 1.0f, 0.38f, 0.1f }, 2.4f * fl });
    }
    for (const auto& e : g.enemies)                                     // the golem's crystal core
        if (e.alive && e.kind == 4 && std::fabs(e.box.x / world::TILE - cx) < 20 && lights.size() < 12) {
            Vector3 c = W(e.box.x + e.box.w / 2, e.box.y + e.box.h * 0.45f, 0.6f);
            const float k = e.bt > 0 ? 2.2f : e.home ? 0.75f : 0.30f;
            const Vector3 tint[3] = { { 0.25f, 0.82f, 0.86f }, { 0.61f, 0.48f, 0.93f }, { 0.91f, 0.46f, 0.60f } };
            lights.push_back({ c, e.bt > 0 ? 6.0f : 3.5f, tint[std::clamp(e.form, 0, 2)], k });
        }
    std::vector<std::pair<float, const CaveCrystal*>> near;
    for (const auto& cr : caveCrystals) if (cr.light && std::fabs(cr.p.x - cx) < 16) near.push_back({ std::fabs(cr.p.x - cx), &cr });
    std::sort(near.begin(), near.end(), [](auto& a, auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < near.size() && lights.size() < 13; ++i) {
        const CaveCrystal& cr = *near[i].second;
        float pulse = 0.85f + 0.15f * std::sin(g.time * 1.3f + cr.p.x * 3 + cr.p.z);
        lights.push_back({ { cr.p.x, cr.p.y + 0.6f, cr.p.z + 0.5f }, 5.5f, { cr.c.r / 255.0f, cr.c.g / 255.0f, cr.c.b / 255.0f }, 1.6f * pulse });
    }
}

// Cave atmosphere (additive, no depth write): a shimmering teal glow on the underground river, pale light shafts
// falling from ceiling cracks (soft beams, a lit pool, drifting dust), and pulsing bioluminescent moss.
void Renderer::DrawCaveAtmos(const Game& g) {
    const float cx = cam.target.x, t = g.time;
    rlDrawRenderBatchActive();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    BeginBlendMode(BLEND_ADDITIVE);
    if (!riverY.empty()) {                                            // river: slow bands of light drifting downstream
        rlSetTexture(rlGetTextureIdDefault());
        rlBegin(RL_QUADS);
        const int x0 = std::max(0, (int)cx - 34), x1 = std::min((int)riverY.size() - 2, (int)cx + 34);
        auto A = [&](float x, float z) { return (unsigned char)std::clamp(40.0f + 32.0f * std::sin(x * 0.9f + z * 1.3f - t * 1.4f) * std::sin(x * 0.37f - t * 0.6f + z), 0.0f, 85.0f); };
        for (int x = x0; x <= x1; ++x)
            for (int k = 0; k < 4; ++k) {
                const float za = -10.9f - 0.8f * k, zb = za - 0.8f, xa = (float)x, xb = xa + 1, ya = riverY[x] + 0.02f, yb = riverY[x + 1] + 0.02f;
                rlColor4ub(60, 200, 210, A(xa, za)); rlVertex3f(xa, ya, za);
                rlColor4ub(60, 200, 210, A(xb, za)); rlVertex3f(xb, yb, za);
                rlColor4ub(60, 200, 210, A(xb, zb)); rlVertex3f(xb, yb, zb);
                rlColor4ub(60, 200, 210, A(xa, zb)); rlVertex3f(xa, ya, zb);
            }
        rlEnd();
        rlDrawRenderBatchActive();
    }
    for (const auto& s : caveShafts) {
        if (std::fabs(s.p.x - cx) > 26) continue;
        const float len = s.top - s.p.y, pulse = 0.85f + 0.15f * std::sin(t * 0.7f + s.ph);
        const Vector3 topC = { s.p.x + 0.7f, s.top, s.p.z - 0.3f };     // a slight slant
        rlSetTexture(rlGetTextureIdDefault());
        rlBegin(RL_QUADS);
        for (int pl = 0; pl < 3; ++pl) {                                // three crossed soft planes read as a volume from any angle
            const float ang = pl * PI / 3 + 0.3f, dx = std::cos(ang), dz = std::sin(ang);
            for (int r = 0; r < 5; ++r) {
                float u[2] = { r / 5.0f, (r + 1) / 5.0f };
                Vector3 c[2]; float w[2]; unsigned char a[2];
                for (int k = 0; k < 2; ++k) {
                    c[k] = Vector3Lerp(topC, s.p, u[k]);
                    w[k] = 0.35f + 1.0f * u[k];
                    a[k] = (unsigned char)(62 * pulse * std::min(1.0f, u[k] / 0.12f) * (1.0f - 0.5f * u[k]));
                }
                for (int side = -1; side <= 1; side += 2) {                // centre bright, edges fade to nothing
                    rlColor4ub(185, 210, 255, a[0]); rlVertex3f(c[0].x, c[0].y, c[0].z);
                    rlColor4ub(185, 210, 255, 0);    rlVertex3f(c[0].x + side * dx * w[0], c[0].y, c[0].z + side * dz * w[0]);
                    rlColor4ub(185, 210, 255, 0);    rlVertex3f(c[1].x + side * dx * w[1], c[1].y, c[1].z + side * dz * w[1]);
                    rlColor4ub(185, 210, 255, a[1]); rlVertex3f(c[1].x, c[1].y, c[1].z);
                }
            }
        }
        rlEnd();
        rlSetTexture(glowTex.id);                                      // the lit pool on the floor
        rlBegin(RL_QUADS);
        rlColor4ub(170, 200, 255, (unsigned char)(130 * pulse));
        const float R = 1.8f, py = s.p.y + 0.03f;
        rlTexCoord2f(0, 0); rlVertex3f(s.p.x - R, py, s.p.z - R * 0.7f);
        rlTexCoord2f(0, 1); rlVertex3f(s.p.x - R, py, s.p.z + R * 0.7f);
        rlTexCoord2f(1, 1); rlVertex3f(s.p.x + R, py, s.p.z + R * 0.7f);
        rlTexCoord2f(1, 0); rlVertex3f(s.p.x + R, py, s.p.z - R * 0.7f);
        rlEnd();
        rlSetTexture(0);
        rlDrawRenderBatchActive();
        for (int k = 0; k < 12; ++k) {                                 // dust drifting down through the beam
            const float ph = H(k, (int)(s.ph * 100)), u = std::fmod(ph + t * 0.025f * (0.6f + ph), 1.0f);
            Vector3 p = Vector3Lerp(topC, s.p, u);
            p.x += 0.45f * u * std::sin(t * 0.4f + k * 2.1f); p.z += 0.45f * u * std::cos(t * 0.33f + k * 1.7f);
            const float tw = 0.5f + 0.5f * std::sin(t * 2.3f + k * 3.1f);
            DrawBillboard(cam, glowTex, p, 0.07f, { 225, 235, 255, (unsigned char)(150 * tw * std::min(1.0f, u * 5) * pulse) });
        }
    }
    for (const auto& m : caveMoss) {                                   // bioluminescent moss: soft halo + bright core
        if (std::fabs(m.p.x - cx) > 30) continue;
        const float pu = 0.7f + 0.3f * std::sin(t * 0.9f + m.ph);
        Color halo = m.c; halo.a = (unsigned char)(170 * pu);
        Color core = Mix(m.c, WHITE, 0.35f); core.a = (unsigned char)(235 * pu);
        DrawBillboard(cam, glowTex, m.p, m.r * 4.2f, halo);
        DrawBillboard(cam, glowTex, m.p, m.r * 1.1f, core);
    }
    rlDrawRenderBatchActive();
    EndBlendMode();
    rlEnableBackfaceCulling();
    rlEnableDepthMask();
}


// Fine limestone grain and pore relief, generated once and shared by every shelf and buttress.
void Renderer::BuildCaveLedgeTextures() {
    constexpr int size=1024;
    auto noise=[](float u,float v,int frequency,int seed) {
        const float x=u*frequency,y=v*frequency;
        const int i=(int)std::floor(x),j=(int)std::floor(y);
        float a=x-i,b=y-j;a=a*a*(3-2*a);b=b*b*(3-2*b);
        auto cell=[&](int p,int q){return H((p%frequency+frequency)%frequency,(q%frequency+frequency)%frequency,seed);};
        const float low=cell(i,j)*(1-a)+cell(i+1,j)*a,high=cell(i,j+1)*(1-a)+cell(i+1,j+1)*a;
        return low*(1-b)+high*b;
    };
    Color* colour=(Color*)MemAlloc(size*size*sizeof(Color));
    Color* normal=(Color*)MemAlloc(size*size*sizeof(Color));
    std::vector<float> relief((size_t)size*size);
    for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
        const float u=x/(float)size,v=y/(float)size;
        const float coarse=noise(u,v,8,417)*0.65f+noise(u,v,24,418)*0.35f,fine=noise(u,v,128,419),pore=noise(u,v,384,421);
        const float trace=0.5f+0.5f*std::sin((v+0.025f*std::sin(u*17))*130);
        const float shade=0.68f+0.15f*coarse+0.10f*fine+0.07f*pore+0.015f*trace;
        colour[y*size+x]=Shade(WHITE,shade);
        relief[y*size+x]=0.22f*fine+0.12f*pore+0.10f*coarse+0.025f*trace;
    }
    for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
        auto h=[&](int a,int b){return relief[(size_t)((b+size)%size)*size+(a+size)%size];};
        const Vector3 n=Vector3Normalize({(h(x-1,y)-h(x+1,y))*1.6f,(h(x,y-1)-h(x,y+1))*1.6f,1});
        normal[y*size+x]={U8((n.x*.5f+.5f)*255),U8((n.y*.5f+.5f)*255),U8((n.z*.5f+.5f)*255),242};
    }
    Image albedo={colour,size,size,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8},detail={normal,size,size,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    caveLedgeTexture=LoadTextureFromImage(albedo);caveLedgeDetail=LoadTextureFromImage(detail);
    UnloadImage(albedo);UnloadImage(detail);
    for(Texture2D* texture:{&caveLedgeTexture,&caveLedgeDetail}) {GenTextureMipmaps(texture);SetTextureFilter(*texture,TEXTURE_FILTER_ANISOTROPIC_4X);SetTextureWrap(*texture,TEXTURE_WRAP_REPEAT);}
}
