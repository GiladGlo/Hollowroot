#include "Game.h"
#include "raymath.h"
#include <array>
#include <fstream>

namespace kinganim {
namespace {
constexpr std::array names{"pelvis","spine_03","upperarm_l","lowerarm_l","hand_l","upperarm_r",
    "lowerarm_r","hand_r","thigh_l","calf_l","foot_l","thigh_r","calf_r","foot_r"};
struct Clip {
    int frames=0;
    float fps=0;
    std::vector<Transform> pose;
};
struct Library {
    Clip idle,walk;
    std::array<Clip,3> attacks;
    bool ready=false;
};

bool Load(const char* file, std::initializer_list<std::pair<const char*,Clip*>> wanted) {
    const std::string relative=std::string("assets/hero/")+file;
    std::ifstream in(std::string(GetApplicationDirectory())+relative,std::ios::binary);
    if(!in)in.open(relative,std::ios::binary);
    auto read=[&](auto& value){return bool(in.read(reinterpret_cast<char*>(&value),sizeof(value)));};
    char magic[4], name[32];
    int bones=0,count=0;
    if(!read(magic) || std::string_view(magic,4)!="HRA1" || !read(bones) || !read(count) ||
        bones<1 || bones>256 || count<1 || count>256)return false;
    std::array<int,names.size()> indices;
    indices.fill(-1);
    for(int b=0;b<bones;++b) {
        if(!read(name))return false;
        name[31]=0;
        for(size_t i=0;i<names.size();++i)if(std::string_view(name)==names[i])indices[i]=b;
    }
    if(std::find(indices.begin(),indices.end(),-1)!=indices.end())return false;
    for(int c=0;c<count;++c) {
        int frames=0;
        float fps=0;
        if(!read(name) || !read(frames) || !read(fps) || frames<2 || frames>1000 || !(fps>0 && fps<=240))return false;
        name[31]=0;
        Clip* out=nullptr;
        for(const auto& [key,clip]:wanted)if(std::string_view(name)==key)out=clip;
        if(!out) {
            in.seekg(std::streamoff(frames)*bones*40,std::ios::cur);
            continue;
        }
        out->frames=frames;
        out->fps=fps;
        out->pose.resize(frames*names.size());
        std::vector<std::array<float,10>> frame(bones);
        for(int f=0;f<frames;++f) {
            if(!in.read(reinterpret_cast<char*>(frame.data()),bones*40))return false;
            for(size_t b=0;b<names.size();++b) {
                const auto& v=frame[indices[b]];
                for(float x:v)if(!std::isfinite(x))return false;
                out->pose[f*names.size()+b]={{v[0],v[1],v[2]},{v[3],v[4],v[5],v[6]},{1,1,1}};
            }
        }
    }
    for(const auto& [key,clip]:wanted)if(clip->pose.empty())return false;
    return true;
}
const Library& Clips() {
    static const Library library=[]{
        Library result;
        result.ready=Load("hero_anims.bin",{{"Sword_Idle",&result.idle},{"Walk_Loop",&result.walk}}) &&
            Load("king_heavy_anims.bin",{{"King_Heavy_Slash",&result.attacks[0]},
                {"King_Overhead",&result.attacks[1]},{"King_Lunge",&result.attacks[2]}});
        return result;
    }();
    return library;
}
Transform Blend(const Transform& from,const Transform& to,float t) {
    return {Vector3Lerp(from.translation,to.translation,t),QuaternionSlerp(from.rotation,to.rotation,t),{1,1,1}};
}
}

float FacingYaw(int facing) { return facing>0?-.48f:PI+.48f; }

void UpdateFacing(Enemy& e,float dt,float death,float time,bool ward) {
    auto& motion=e.kingMotion;
    const float goal=FacingYaw(e.facing);
    if(!motion.initialized) {
        motion.yaw=goal;
        motion.initialized=true;
    }
    auto& turn=motion.pivot;
    const float delta=AngleDelta(motion.yaw,goal);
    motion.turning=std::min(1.f,std::fabs(delta));
    const bool canStep=e.onGround && (e.ai==Enemy::Chase || e.ai==Enemy::Patrol) && UsesAuthored(death,ward);
    if(!canStep) {
        turn={};
        motion.yaw+=std::clamp(delta,-4.8f*dt,4.8f*dt);
        return;
    }
    if(turn.duration==0) {
        // Brake before placing the support foot. The root stays still until both steps land.
        if(std::fabs(e.vel.x)>.01f || dt<=0)return;
        if(std::fabs(delta)<.12f) {
            motion.yaw=goal;
            return;
        }
        const auto start=EncounterRig(e,death,ward,time);
        const float duration=std::max(.30f,1.5f*std::fabs(delta)/4.8f);
        Enemy settled=e;
        settled.kingMotion.moving=0;
        const auto end=EncounterRig(settled,death,ward,time+duration);
        turn={motion.yaw,delta,0,duration};
        for(int i=0;i<2;++i) {
            turn.startFoot[i]=Vector3Transform(start.ankle[i],MatrixRotateY(motion.yaw));
            turn.endFoot[i]=Vector3Transform(end.ankle[i],MatrixRotateY(goal));
        }
    }
    turn.elapsed+=dt;
    motion.yaw=turn.startYaw+turn.arc*Ease(turn.elapsed/turn.duration);
    if(turn.elapsed>=turn.duration)turn={};
}

bool UsesAuthored(float death,bool ward) { return death<=0 && !ward && Clips().ready; }

Rig EncounterRig(const Enemy& e,float death,bool ward,float time) {
    if(!UsesAuthored(death,ward))return Solve(e,death,time);
    const auto& library=Clips();
    constexpr int nb=14;
    auto sample=[&](const Clip& clip,float frame) {
        frame=std::clamp(frame,0.f,(float)(clip.frames-1));
        int lo=(int)frame,hi=std::min(lo+1,clip.frames-1);std::array<Transform,nb> pose{};
        for(int b=0;b<nb;++b)pose[b]=Blend(clip.pose[(size_t)lo*nb+b],clip.pose[(size_t)hi*nb+b],frame-lo);
        return pose;
    };
    const Clip& idle=library.idle;
    const Clip& walk=library.walk;
    auto base=sample(idle,std::fmod(time*idle.fps,(float)(idle.frames-1)));
    auto walking=sample(walk,std::fmod(std::max(0.f,e.kingMotion.walkDistance/60.f),1.f)*(walk.frames-1));
    const float moving=kinganim::Ease(e.kingMotion.moving);
    for(int b:{0,1,8,9,10,11,12,13})base[b]=Blend(base[b],walking[b],moving);
    float swordTurn=0;
    const bool attacking=e.bstate>=1 && e.bstate<=3 &&
        (e.ai==Enemy::Windup || e.ai==Enemy::Strike || e.ai==Enemy::Lunge || e.ai==Enemy::Recover);
    if(attacking) {
        const float progress=std::clamp(1.f-e.aiT/std::max(.01f,e.bt),0.f,1.f);
        float t;
        if(e.bstate==2) {
            // The chopping loop is cyclic: lift during its second half,
            // wrap at the top, then strike during its first quarter.
            t=e.ai==Enemy::Windup?.50f+progress*.50f:
                e.ai==Enemy::Strike?progress*.22f:.22f+progress*.28f;
        } else if(e.bstate==3) {
            // Keep the dash's anticipation in the windup; extend during travel.
            t=e.ai==Enemy::Windup?progress*.10f:
                e.ai==Enemy::Lunge?.10f+progress*.68f:.78f+progress*.22f;
        } else {
            t=e.ai==Enemy::Windup?progress*.35f:
                e.ai==Enemy::Strike?.35f+progress*.42f:.77f+progress*.23f;
        }
        const float weight=e.ai==Enemy::Windup?kinganim::Ease(progress/.22f):
            e.ai==Enemy::Recover?kinganim::Ease((1.f-progress)/.25f):1.f;
        // The chopping clip's wrist holds its tool in the opposite direction.
        if(e.bstate==2)swordTurn=PI*weight;
        const Clip& clip=library.attacks[e.bstate-1];auto attack=sample(clip,t*(clip.frames-1));
        for(int b=0;b<nb;++b)base[b]=Blend(base[b],attack[b],weight);
    }
    AuthoredJoints joints{base[0].translation,base[1].translation,base[2].translation,base[3].translation,
        base[4].translation,base[5].translation,base[6].translation,base[7].translation,
        base[8].translation,base[9].translation,base[10].translation,base[11].translation,
        base[12].translation,base[13].translation,base[7].rotation,swordTurn};
    return SolveAuthored(joints,e.kingMotion);
}

bool TestAuthored() {
    if(!Clips().ready)return false;
    Enemy e;
    e.bt=1;
    for(int attack=0;attack<=3;++attack) {
        e.bstate=attack;
        for(auto state:{Enemy::Chase,Enemy::Windup,attack==3?Enemy::Lunge:Enemy::Strike,Enemy::Recover}) {
            e.ai=state;
            e.kingMotion.moving=state==Enemy::Chase?1.f:0.f;
            for(int f=0;f<=120;++f) {
                e.aiT=1-f/120.f;
                e.kingMotion.walkDistance=f*.5f;
                auto r=EncounterRig(e,0,false,f/120.f);
                for(int i=0;i<2;++i) {
                    if(Vector3Distance(r.hand[i],Vector3Transform({0,i?-.10f:-.34f,0},r.sword))>=.001f ||
                        std::fabs(Vector3Distance(r.elbow[i],r.hand[i])-.90f)>=.003f ||
                        std::fabs(Vector3Distance(r.knee[i],r.ankle[i])-.66f)>=.003f)return false;
                }
                for(float y:{-.61f,.18f,2.55f})for(float x:{-.25f,.25f})
                    if(Vector3Transform({x,y,0},r.sword).y<.07f)return false;
            }
        }
    }
    // Verify both directions, including the planted foot in each half-step.
    for(int direction:{-1,1}) {
        Enemy turning;
        turning.ai=Enemy::Chase;
        turning.onGround=true;
        turning.facing=-direction;
        Update(turning,0,0);
        turning.facing=direction;
        const float dt=1.f/120;
        int phases=0;
        for(int frame=1;frame<=120;++frame) {
            Update(turning,dt,0,frame*dt);
            const auto& motion=turning.kingMotion;
            const auto& pivot=motion.pivot;
            if(pivot.duration==0)continue;
            const auto rig=EncounterRig(turning,0,false,frame*dt);
            const bool first=pivot.elapsed<pivot.duration*.5f;
            const int lead=pivot.arc>0?0:1;
            const int support=first?1-lead:lead;
            const Vector3 anchor=first?pivot.startFoot[support]:pivot.endFoot[support];
            const Vector3 planted=Vector3Transform(rig.ankle[support],MatrixRotateY(motion.yaw));
            if(Vector3Distance(planted,anchor)>.002f)return false;
            const int stepping=1-support;
            if(rig.ankle[stepping].y>pivot.startFoot[stepping].y+.08f)phases|=first?1:2;
            for(int i=0;i<2;++i) {
                if(std::fabs(Vector3Distance(rig.hip[i],rig.knee[i])-.66f)>=.003f ||
                   std::fabs(Vector3Distance(rig.knee[i],rig.ankle[i])-.66f)>=.003f)return false;
            }
        }
        if(phases!=3 || std::fabs(AngleDelta(turning.kingMotion.yaw,FacingYaw(direction)))>.001f)return false;
    }
    return true;
}
}
