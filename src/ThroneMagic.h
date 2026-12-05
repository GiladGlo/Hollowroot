#pragma once
#include "raylib.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

// Shared, deterministic scenery positions: the lighting and visible sources stay together.
namespace throne_magic {
inline float Hash(int a,int b,int c=0) {
    uint32_t h=uint32_t(a)*374761393u+uint32_t(b)*668265263u+uint32_t(c)*2246822519u;
    h=(h^(h>>13))*1274126177u;h^=h>>16;return float(h&0xffffff)/16777215.f;
}
inline Vector3 Anchor(int pillar,float floor) {
    return {15.f+pillar*5.f,floor+3.8f+3.6f*Hash(pillar,64)+.35f,-7.5f};
}
inline Vector3 Orb(int i,float floor,float time,float ward,bool rage) {
    constexpr float pi=3.141592654f;
    float angle=time*.28f+i*pi*.5f;
    float rx=5.2f-2.75f*ward,ry=1.f+.9f*ward;
    float jitter=rage?.12f*std::sin(time*8+i*2.f):0;
    return {43+rx*std::cos(angle),floor+4.9f+ry*std::sin(angle)+.18f*std::sin(time*1.6f+i)+jitter,
            -10.9f+.65f*std::sin(angle*.9f+i)};
}
struct Arc {float power=0;int from=4,to=6,seed=0;};
inline Arc SampleArc(float time,int phase) {
    float period=phase==3?4.7f:6.4f;
    int cycle=int(time/period);float t=std::fmod(time,period);
    Arc arc;arc.seed=cycle*31+int(time*28);arc.from=4+cycle%2;arc.to=6+cycle%2;
    if(t>1.14f && t<1.35f)arc.power=std::min(1.f,(1.35f-t)*12.f);
    else if(t>1.40f && t<1.49f)arc.power=.65f;
    return arc;
}
}
