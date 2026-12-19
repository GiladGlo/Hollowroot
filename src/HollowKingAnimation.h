#pragma once
#include "raylib.h"

struct Enemy;
namespace kinganim {
// Sweep damage lands as the blade reaches the end of its main arc.
inline constexpr float SweepHitRemaining = .30f;
inline constexpr float SlamHitRemaining = .20f;
struct Pose {
    Vector3 grip{.62f,1.72f,.32f};
    float blade=-110,lean=0,crouch=0,hands=0;
};
struct Turn {
    float startYaw=0, arc=0, elapsed=0, duration=0;
    Vector3 startFoot[2]{}, endFoot[2]{};
};
struct Motion {
    Pose pose;
    Pose from;
    int state=-1,attack=-1;
    float yaw=0,travel=0,moving=0,turning=0,running=0;
    float walkDistance=0;
    Turn pivot;
    bool initialized=false, slamImpact=false;
};
struct Rig {
    Matrix body{},sword{},boot[2]{};
    Vector3 hip[2]{},knee[2]{},ankle[2]{},shoulder[2]{},elbow[2]{},hand[2]{};
    float release=0;
};
// Model-space joints sampled from the authored humanoid animation.
struct AuthoredJoints {
    Vector3 pelvis,spine,upperL,lowerL,handL,upperR,lowerR,handR;
    Vector3 thighL,calfL,footL,thighR,calfR,footR;
    Quaternion handRotation{0,0,0,1};
    float swordTurn=0;
};
Rig SolveAuthored(const AuthoredJoints& joints,const Motion& motion);
bool UsesAuthored(float death,bool ward);
Rig EncounterRig(const Enemy& enemy,float death,bool ward,float time);
bool TestAuthored();
float Ease(float t);
float AngleDelta(float from,float to);
void UpdateFacing(Enemy& enemy,float dt,float death,float time,bool ward);
float FacingYaw(int facing);
void Update(Enemy& enemy,float dt,float death,float time=0,bool ward=false);
Rig Solve(const Enemy& enemy,float death,float time);
bool Test();
}
