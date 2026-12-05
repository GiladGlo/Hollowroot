#pragma once
#include "raylib.h"

struct Enemy;
namespace kinganim {
struct Pose {
    Vector3 grip{.62f,1.72f,.32f};
    float blade=-110,lean=0,crouch=0,hands=0;
};
struct Motion {
    Pose pose;
    Pose from;
    int state=-1,attack=-1;
    float yaw=0,travel=0,moving=0,turning=0,running=0;
    bool initialized=false;
};
struct Rig {
    Matrix body{},sword{},boot[2]{};
    Vector3 hip[2]{},knee[2]{},ankle[2]{},shoulder[2]{},elbow[2]{},hand[2]{};
    float release=0;
};
float Ease(float t);
float AngleDelta(float from,float to);
void Update(Enemy& enemy,float dt,float death);
Rig Solve(const Enemy& enemy,float death,float time);
bool Test();
}
