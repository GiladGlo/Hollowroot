#include "Game.h"
#include "raymath.h"
#include "ThroneGeometry.h"
#include <cmath>
#include <cstdio>

namespace kinganim {
float Ease(float t) {t=std::clamp(t,0.f,1.f);return t*t*(3-2*t);}
float AngleDelta(float a,float b) {return std::remainder(b-a,2*PI);}
namespace {
Pose Mix(Pose a,Pose b,float t) {
    a.grip=Vector3Lerp(a.grip,b.grip,t);a.blade+=(b.blade-a.blade)*t;
    a.lean+=(b.lean-a.lean)*t;a.crouch+=(b.crouch-a.crouch)*t;a.hands+=(b.hands-a.hands)*t;return a;
}
Pose Ready(int attack) {
    if(attack==1)return {{-.25f,2.05f,.58f},55,-.12f,.08f,1};
    if(attack==2)return {{.65f,2.85f,.50f},25,-.12f,.10f,1};
    if(attack==3)return {{.8f,1.73f,.50f},-88,.22f,.15f,1};
    return {{.60f,2.95f,.50f},-8,-.04f,.04f,1};
}
Pose Follow(int attack) {
    if(attack==1)return {{.80f,1.76f,.58f},-112,.22f,.16f,1};
    if(attack==2)return {{.78f,1.18f,.50f},-104,.38f,.26f,1};
    if(attack==3)return {{.85f,1.64f,.50f},-88,.29f,.18f,1};
    return Ready(4);
}
// Fixed-length two-bone solve: geometry cannot stretch away from a joint.
Vector3 Joint(Vector3 a,Vector3 b,float upper,float lower,Vector3 pole) {
    Vector3 d=Vector3Subtract(b,a);float distance=Vector3Length(d);
    Vector3 axis=distance>.0001f?Vector3Scale(d,1/distance):Vector3{0,-1,0};
    float reach=std::clamp(distance,.001f,upper+lower-.0001f);
    float along=(upper*upper-lower*lower+reach*reach)/(2*reach);
    Vector3 bend=Vector3Subtract(pole,Vector3Scale(axis,Vector3DotProduct(pole,axis)));
    if(Vector3Length(bend)<.001f)bend=Vector3CrossProduct(axis,{0,0,1});
    return Vector3Add(a,Vector3Add(Vector3Scale(axis,along),Vector3Scale(Vector3Normalize(bend),std::sqrt(std::max(0.f,upper*upper-along*along)))));
}
Matrix Boot(Vector3 p,float pitch) {
    // Rotation is around the ankle socket; the same transformed socket drives the shin.
    return MatrixMultiply(MatrixMultiply(MatrixTranslate(.08f,-.26f,0),MatrixRotateZ(pitch)),MatrixTranslate(p.x,p.y,p.z));
}
float Front(Vector3 p) {
    // Inflated breastplate volume includes the gauntlet / forearm thickness.
    float waist=Ease((p.y-1.25f)/.25f),top=1-Ease((p.y-2.65f)/.30f);
    return .82f*std::sqrt(std::max(0.f,1-p.z*p.z/(1.02f*1.02f)))*waist*top;
}
}

void Update(Enemy& e,float dt,float death) {
    auto& m=e.kingMotion;
    if(m.state!=int(e.ai) || m.attack!=e.bstate) {m.from=m.pose;m.state=int(e.ai);m.attack=e.bstate;}
    const float goal=e.facing>0?-.48f:PI+.48f;
    if(!m.initialized) {m.yaw=goal;m.initialized=true;}
    float turn=AngleDelta(m.yaw,goal),step=std::clamp(turn,-4.8f*dt,4.8f*dt);
    m.yaw+=step;m.turning=std::min(1.f,std::fabs(turn));
    const float speed=std::fabs(e.vel.x)/32.f;
    m.running+=(std::clamp((speed-3.f)/3.f,0.f,1.f)-m.running)*(1-std::exp(-9*dt));
    m.travel+=speed*dt/((1.1f+.62f*m.running)/.62f);
    m.moving+=(std::min(1.f,speed/1.5f)-m.moving)*(1-std::exp(-9*dt));
    Pose target;
    float progress=std::clamp(1-e.aiT/std::max(.01f,e.bt),0.f,1.f);
    if(e.ai==Enemy::Windup)target=Mix(m.from,Ready(e.bstate),Ease(progress/.72f));
    else if(e.ai==Enemy::Strike)target=Mix(Ready(e.bstate),Follow(e.bstate),Ease(progress/.70f));
    else if(e.ai==Enemy::Lunge)target=Follow(3);
    else if(e.ai==Enemy::Recover)target=Mix(m.from,{},Ease((progress-.20f)/.80f));
    if(death>0) {
        float buckle=Ease(death/.85f),fall=Ease((death-.65f)/1.5f);
        target={{.55f,1.50f,.30f},-96,1.50f*fall,.93f*buckle,0};
    }
    // Smooth interruptions (hurt, ward, rage) without a one-frame pose reset.
    m.pose=Mix(m.pose,target,1-std::exp(-(e.ai==Enemy::Strike?35.f:16.f)*dt));
}

Rig Solve(const Enemy& e,float death,float time) {
    const auto& m=e.kingMotion;const auto& p=m.pose;Rig r;
    float bob=.035f*m.moving*std::cos(m.travel*2*PI*2);
    float sway=.025f*m.moving*std::sin(m.travel*2*PI);
    r.body=MatrixMultiply(MatrixMultiply(MatrixTranslate(0,-1.38f,0),MatrixRotateZ(-p.lean)),MatrixTranslate(-.12f*p.crouch,1.38f-p.crouch+bob,sway));
    auto B=[&](Vector3 v){return Vector3Transform(v,r.body);};
    for(int i=0;i<2;++i) {
        int side=i?1:-1;
        float phase=std::fmod(m.travel+.31f+i*.5f,1.f),span=1.1f+.62f*m.running;
        float x=phase<.62f?span*.5f-span*phase/.62f:-span*.5f+span*Ease((phase-.62f)/.38f);
        float lift=phase<.62f?0:.22f*std::sin(PI*(phase-.62f)/.38f);
        float pivot=.09f*m.turning*std::sin(time*9+i*PI);
        Vector3 sole{x*m.moving,.26f+lift*m.moving+std::max(0.f,pivot),side*.36f};
        // During collapse the soles remain on the terrace, knees fold forward.
        r.boot[i]=Boot(sole,phase<.62f?0:-.12f*std::sin(PI*(phase-.62f)/.38f)*m.moving);
        r.ankle[i]=Vector3Transform({-.08f,.26f,0},r.boot[i]);
        r.hip[i]=B({0,1.38f,side*.32f});
        r.knee[i]=Joint(r.hip[i],r.ankle[i],.66f,.66f,{1,0,0});
    }
    Vector3 grip=B(p.grip);
    float blade=p.blade-p.lean*RAD2DEG;
    // Keep every blade corner above the terrace, including overhead follow-through.
    float floor=.14f;
    for(float y:{-.61f,.18f,2.55f})for(float x:{-.25f,.25f})
        floor=std::max(floor,.075f-(x*std::sin(blade*DEG2RAD)+y*std::cos(blade*DEG2RAD)));
    grip.y=std::max(grip.y,floor);
    r.release=Ease((death-.5f)/.75f);
    grip=Vector3Lerp(grip,{1.1f,.15f,.55f},r.release);
    blade+=( -90-blade)*r.release;
    for(float y:{-.61f,.18f,2.55f})for(float x:{-.25f,.25f})
        grip.y=std::max(grip.y,.075f-(x*std::sin(blade*DEG2RAD)+y*std::cos(blade*DEG2RAD)));
    r.sword=MatrixMultiply(MatrixRotateZ(blade*DEG2RAD),MatrixTranslate(grip.x,grip.y,grip.z));
    const Matrix inverse=MatrixInvert(r.body);
    // Move the entire hilt so both attached hands clear the chest together.
    for(int pass=0;pass<6;++pass) { float push=0;
    for(float y:{-.10f,-.34f}) {
        Vector3 h=Vector3Transform(Vector3Transform({0,y,0},r.sword),inverse);
        push=std::max(push,Front(h)-h.x);
    }
    if(death<=0 && push>0) {
        Vector3 forward=Vector3Transform({push,0,0},MatrixRotateZ(-p.lean));
        grip=Vector3Add(grip,forward);grip.y=std::max(grip.y,floor);
        r.sword=MatrixMultiply(MatrixRotateZ(blade*DEG2RAD),MatrixTranslate(grip.x,grip.y,grip.z));
    }
    }
    for(int i=0;i<2;++i) {
        int side=i?1:-1;
        r.shoulder[i]=B({0,2.48f,side*.70f});
        Vector3 h=Vector3Transform({0,i?-.10f:-.34f,0},r.sword);
        Vector3 rest=B({.48f,1.35f,side*.86f});
        float held=(i?1.f:p.hands)*(1-r.release);
        r.hand[i]=Vector3Lerp(rest,h,held);
        if(death<=0 && held<.999f) {
            Vector3 local=Vector3Transform(r.hand[i],inverse);local.x=std::max(local.x,Front(local));r.hand[i]=B(local);
        }
        float best=1e9f;
        for(Vector3 pole: {Vector3{2,0,side*.2f},Vector3{2,1,side*.2f},Vector3{2,-1,side*.2f},Vector3{1,0,side*2.f}}) {
            Vector3 elbow=Joint(r.shoulder[i],r.hand[i],.90f,.90f,Vector3Transform(pole,MatrixRotateZ(-p.lean)));
            float penalty=0;
            for(int k=1;k<10;++k) {
                Vector3 v=Vector3Transform(Vector3Lerp(elbow,r.hand[i],k/10.f),inverse);
                penalty+=std::pow(std::max(0.f,Front(v)-v.x),2.f);
                if(k>=3) {v=Vector3Transform(Vector3Lerp(r.shoulder[i],elbow,k/10.f),inverse);penalty+=std::pow(std::max(0.f,Front(v)-v.x),2.f);}
            }
            if(penalty<best){best=penalty;r.elbow[i]=elbow;}
        }
    }
    return r;
}

bool Test() {
    bool ok=true;Enemy e;e.facing=1;
    for(int attack=1;attack<=4;++attack)for(auto ai:{Enemy::Windup,Enemy::Strike,Enemy::Recover,Enemy::Lunge}) {
        e.ai=ai;e.bstate=attack;e.bt=1;
        for(int f=0;f<=120;++f) {
            e.aiT=1-f/120.f;e.vel.x=ai==Enemy::Lunge?370:55;Update(e,1.f/120,0);
            auto r=Solve(e,0,f/120.f);
            for(int i=0;i<2;++i) {
                ok &=Vector3Distance(r.ankle[i],Vector3Transform({-.08f,.26f,0},r.boot[i]))<.0001f;
                for(float x:{-.27f,.67f})ok &=Vector3Transform({x,0,0},r.boot[i]).y>=throne_geometry::TileTop-.001f;
                ok &=std::fabs(Vector3Distance(r.hip[i],r.knee[i])-.66f)<.002f;
                ok &=std::fabs(Vector3Distance(r.knee[i],r.ankle[i])-.66f)<.002f;
                ok &=std::fabs(Vector3Distance(r.shoulder[i],r.elbow[i])-.90f)<.002f;
                if(std::fabs(Vector3Distance(r.elbow[i],r.hand[i])-.90f)>=.002f && ok)std::printf("ARM reach attack %d state %d frame %d length %.3f\n",attack,int(ai),f,Vector3Distance(r.elbow[i],r.hand[i])); ok &=std::fabs(Vector3Distance(r.elbow[i],r.hand[i])-.90f)<.002f;
                Vector3 local=Vector3Transform(r.hand[i],MatrixInvert(r.body));
                if(local.x<Front(local)-.01f && ok)std::printf("HAND clearance attack %d state %d frame %d x %.3f front %.3f\n",attack,int(ai),f,local.x,Front(local)); ok &=local.x>=Front(local)-.01f;
            }
            for(float y:{-.61f,.18f,2.55f})for(float x:{-.25f,.25f})ok &=Vector3Transform({x,y,0},r.sword).y>=.07f;
            ok &=Vector3Distance(r.hand[1],Vector3Transform({0,-.10f,0},r.sword))<.0001f;
        }
    }
    for(int f=0;f<=360;++f) {
        e.vel={};float death=f/120.f;Update(e,1.f/120,death);auto r=Solve(e,death,death);
        for(float y:{-.61f,.18f,2.55f})ok &=Vector3Transform({0,y,0},r.sword).y>=.07f;
    }
    e.facing=-1;
    for(int f=0;f<120;++f) {float yaw=e.kingMotion.yaw;Update(e,1.f/120,0);ok &=std::fabs(AngleDelta(yaw,e.kingMotion.yaw))<=4.8f/120+.0001f;}
    // A support foot cancels the body's forward travel until its toe-off.
    e.kingMotion={};e.kingMotion.moving=1;
    float planted=0;
    for(int f=0;f<25;++f) {
        e.kingMotion.travel=f*.01f;auto r=Solve(e,0,0);
        float x=r.ankle[0].x+e.kingMotion.travel*(1.1f/.62f);
        if(f==0)planted=x;else ok &=std::fabs(x-planted)<.0001f;
    }
    return ok;
}
}
