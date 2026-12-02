// Hollowroot - remappable controls: every action has a primary and a secondary key (or mouse button)
#pragma once
#include <string>

namespace ctl {

enum Act { A_LEFT, A_RIGHT, A_DOWN, A_JUMP, A_ATTACK, A_BOW, A_ROLL, A_SPRINT, A_SPELL1, A_SPELL2, A_SPELL3,
           A_SPELL4, A_TARGET, A_INTERACT, A_FIRE, A_CHAR, A_GEAR, A_SKILLS, A_PAUSE, NACT };
struct Def { const char* name; int k0, k1; };
extern const Def DEFS[NACT];
extern int bind[NACT][2];          // >0 keyboard key, <0 mouse button (-1 left, -2 right, -3 middle, -4/-5 side), 0 none

void Reset();
bool Down(int a);
bool Pressed(int a);
std::string CodeName(int code);    // "SPACE", "MOUSE L", ...
std::string Key(int a);            // the primary binding's name (or the secondary when the primary is empty)
int Capture();                     // the key / mouse button pressed this frame, 0 if none
bool Reserved(int code);           // Esc and the debug F-keys cannot be bound
std::string Serialize();
void Parse(const std::string& s);

} // namespace ctl
