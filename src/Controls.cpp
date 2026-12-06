// Hollowroot - remappable controls (see Controls.h); saved in settings.cfg as bind=...
#include "Controls.h"
#include "raylib.h"
#include <cstdlib>

namespace ctl {

const Def DEFS[NACT] = {
    { "Move left",        KEY_A,          KEY_LEFT },
    { "Move right",       KEY_D,          KEY_RIGHT },
    { "Down / drop",      KEY_S,          KEY_DOWN },
    { "Jump / climb",     KEY_SPACE,      KEY_UP },
    { "Sword",            KEY_Q,          -1 },
    { "Bow (hold)",       KEY_W,          -2 },
    { "Roll",             KEY_E,          KEY_LEFT_SHIFT },
    { "Sprint (hold)",    KEY_LEFT_SHIFT, 0 },
    { "Spell 1",          KEY_ONE,        KEY_KP_1 },
    { "Spell 2",          KEY_TWO,        KEY_KP_2 },
    { "Spell 3",          KEY_THREE,      KEY_KP_3 },
    { "Spell 4",          KEY_FOUR,       KEY_KP_4 },
    { "Next target",      KEY_TAB,        0 },
    { "Use / search",     KEY_F,          0 },
    { "Fire arrows on/off", KEY_X,        0 },
    { "Character",        KEY_C,          0 },
    { "Gear",             KEY_I,          0 },
    { "Skills",           KEY_K,          0 },
    { "Pause (also ESC)", KEY_P,          0 },
};
int bind[NACT][2];
static const bool kInit = (Reset(), true);

void Reset() { for (int a = 0; a < NACT; ++a) { bind[a][0] = DEFS[a].k0; bind[a][1] = DEFS[a].k1; } }

static bool CodeDown(int c) { return c > 0 ? IsKeyDown(c) : c < 0 ? IsMouseButtonDown(-c - 1) : false; }
static bool CodePressed(int c) { return c > 0 ? IsKeyPressed(c) : c < 0 ? IsMouseButtonPressed(-c - 1) : false; }
bool Down(int a) { return CodeDown(bind[a][0]) || CodeDown(bind[a][1]); }
bool Pressed(int a) { return CodePressed(bind[a][0]) || CodePressed(bind[a][1]); }

std::string CodeName(int c) {
    if (c == 0) return "-";
    if (c < 0) { static const char* m[5] = { "MOUSE L", "MOUSE R", "MOUSE M", "MOUSE 4", "MOUSE 5" }; return -c - 1 < 5 ? m[-c - 1] : "MOUSE ?"; }
    if (c >= KEY_A && c <= KEY_Z) return std::string(1, (char)c);
    if (c >= KEY_ZERO && c <= KEY_NINE) return std::string(1, (char)c);
    if (c >= KEY_KP_0 && c <= KEY_KP_9) return "NUM " + std::to_string(c - KEY_KP_0);
    if (c >= KEY_F1 && c <= KEY_F12) return "F" + std::to_string(c - KEY_F1 + 1);
    switch (c) {
    case KEY_SPACE: return "SPACE"; case KEY_LEFT: return "LEFT"; case KEY_RIGHT: return "RIGHT"; case KEY_UP: return "UP"; case KEY_DOWN: return "DOWN";
    case KEY_LEFT_SHIFT: return "L-SHIFT"; case KEY_RIGHT_SHIFT: return "R-SHIFT"; case KEY_LEFT_CONTROL: return "L-CTRL"; case KEY_RIGHT_CONTROL: return "R-CTRL";
    case KEY_LEFT_ALT: return "L-ALT"; case KEY_RIGHT_ALT: return "R-ALT"; case KEY_TAB: return "TAB"; case KEY_ENTER: return "ENTER"; case KEY_BACKSPACE: return "BACKSPACE";
    case KEY_INSERT: return "INSERT"; case KEY_DELETE: return "DELETE"; case KEY_HOME: return "HOME"; case KEY_END: return "END"; case KEY_PAGE_UP: return "PG UP"; case KEY_PAGE_DOWN: return "PG DOWN";
    case KEY_CAPS_LOCK: return "CAPS"; case KEY_COMMA: return ","; case KEY_PERIOD: return "."; case KEY_SLASH: return "/"; case KEY_SEMICOLON: return ";";
    case KEY_APOSTROPHE: return "'"; case KEY_LEFT_BRACKET: return "["; case KEY_RIGHT_BRACKET: return "]"; case KEY_BACKSLASH: return "\\"; case KEY_MINUS: return "-";
    case KEY_EQUAL: return "="; case KEY_GRAVE: return "`"; case KEY_KP_ENTER: return "NUM ENTER"; case KEY_KP_ADD: return "NUM +"; case KEY_KP_SUBTRACT: return "NUM -";
    case KEY_KP_MULTIPLY: return "NUM *"; case KEY_KP_DIVIDE: return "NUM /"; case KEY_KP_DECIMAL: return "NUM .";
    default: return "KEY " + std::to_string(c);
    }
}
std::string Key(int a) { return CodeName(bind[a][0] ? bind[a][0] : bind[a][1]); }

int Capture() {
    for (int b = 0; b < 5; ++b) if (IsMouseButtonPressed(b)) return -(b + 1);
    int k = GetKeyPressed(), first = k;
    while (k) k = GetKeyPressed();                               // drain the queue
    return first;
}
bool Reserved(int c) { return c == KEY_ESCAPE || c == KEY_GRAVE || c == KEY_F11; }   // Esc, the console key, full screen

std::string Serialize() {
    std::string s;
    for (int a = 0; a < NACT; ++a) s += std::to_string(bind[a][0]) + "," + std::to_string(bind[a][1]) + (a + 1 < NACT ? "," : "");
    return s;
}
void Parse(const std::string& s) {
    const char* p = s.c_str(); char* e = nullptr;
    int v[NACT * 2], n = 0;
    while (n < NACT * 2) { long x = std::strtol(p, &e, 10); if (e == p) break; v[n++] = (int)x; p = e; if (*p == ',') ++p; }
    if (n != NACT * 2) return;                                   // old or broken line: keep the defaults
    for (int a = 0; a < NACT; ++a) { bind[a][0] = v[2 * a]; bind[a][1] = v[2 * a + 1]; }
}

} // namespace ctl
