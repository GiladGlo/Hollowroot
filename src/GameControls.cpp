// Hollowroot - CONTROLS screen (title: C, pause menu: C): remap every action, plus the list of debug keys
#include "GameInternal.h"
#include "Controls.h"

namespace {
constexpr int ROWS = 10;                                            // rows per column (two columns)
Rectangle BindRect(int a, int s) {
    const int col = a / ROWS, row = a % ROWS;
    return { (float)(CP_X + 14 + col * 282 + 116 + s * 78), (float)(CP_Y + 52 + row * 21), 74, 17 };
}
}

void Game::OpenControls() { ctlOpen = true; ctlSel = 0; ctlCapture = -1; ctlMsg.clear(); SfxUi("ui_open", 0.6f); }

void Game::UpdateControls(float dt) {
    const Vector2 m = VMouse();
    if (ctlCapture >= 0) {                                         // waiting for the new key
        const int a = ctlCapture / 2, s = ctlCapture % 2;
        if (ctlWait > 0 || IsMouseButtonDown(MOUSE_BUTTON_LEFT)) { ctlWait -= dt; while (GetKeyPressed()) {} return; }   // let go of the click that started it
        if (IsKeyPressed(KEY_ESCAPE)) { ctlCapture = -1; while (GetKeyPressed()) {} SfxUi("ui_back", 0.5f); return; }
        const int code = ctl::Capture();
        if (!code) return;
        if (ctl::Reserved(code)) { ctlMsg = ctl::CodeName(code) + " is kept for the debug keys - pick another"; SfxUi("ui_error", 0.6f); return; }
        ctlMsg.clear();
        for (int b = 0; b < ctl::NACT; ++b)                          // a key does one thing: take it off any other action
            for (int t = 0; t < 2; ++t)
                if ((b != a || t != s) && ctl::bind[b][t] == code && !((a == ctl::A_ROLL && b == ctl::A_SPRINT) || (a == ctl::A_SPRINT && b == ctl::A_ROLL))) {   // roll (tap) and sprint (hold) may share
                    ctl::bind[b][t] = 0;
                    if (b != a) ctlMsg = ctl::CodeName(code) + " moved here from " + ctl::DEFS[b].name;
                }
        ctl::bind[a][s] = code;
        ctlCapture = -1;
        SaveSettings(); SfxUi("ui_ok", 0.6f);
        return;
    }
    if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_C)) { ctlOpen = false; SfxUi("ui_back", 0.6f); return; }
    static Vector2 lastM{};
    const bool moved = std::fabs(m.x - lastM.x) + std::fabs(m.y - lastM.y) > 0.5f;
    lastM = m;
    int hov = -1;
    for (int a = 0; a < ctl::NACT; ++a) for (int s = 0; s < 2; ++s) if (CheckCollisionPointRec(m, BindRect(a, s))) hov = a * 2 + s;
    if (moved && hov >= 0) ctlSel = hov;
    int a = ctlSel / 2, s = ctlSel % 2;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) { a = std::min(ctl::NACT - 1, a + 1); SfxUi("ui_move", 0.4f); }
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) { a = std::max(0, a - 1); SfxUi("ui_move", 0.4f); }
    if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D)) { if (s == 0) s = 1; else if (a + ROWS < ctl::NACT) { a += ROWS; s = 0; } SfxUi("ui_move", 0.4f); }
    if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A)) { if (s == 1) s = 0; else if (a >= ROWS) { a -= ROWS; s = 1; } SfxUi("ui_move", 0.4f); }
    ctlSel = a * 2 + s;
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hov >= 0;
    if (click) ctlSel = hov;
    if (click || IsKeyPressed(KEY_ENTER)) { ctlCapture = ctlSel; ctlWait = 0.12f; ctlMsg.clear(); SfxUi("ui_open", 0.5f); }
    if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE) || (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && hov >= 0)) {
        if (hov >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) ctlSel = hov;
        ctl::bind[ctlSel / 2][ctlSel % 2] = 0; SaveSettings(); SfxUi("ui_back", 0.5f);
    }
    if (IsKeyPressed(KEY_R)) { ctl::Reset(); SaveSettings(); ctlMsg = "Controls reset to the defaults"; SfxUi("ui_ok", 0.6f); }
}

void Game::DrawControls() {
    const Color gold = { 214, 176, 104, 255 }, goldDim = { 120, 96, 60, 255 }, text = { 226, 222, 210, 255 }, mute = { 150, 146, 150, 255 };
    DrawRectangle(0, 0, VW, VH, { 0, 0, 0, 150 });
    const Rectangle P = { (float)CP_X, (float)CP_Y, (float)CP_W, (float)CP_H };
    DrawRectangleRec(P, { 18, 16, 24, 246 });
    DrawRectangleLinesEx(P, 1.5f, gold);
    DrawRectangleLinesEx({ P.x + 4, P.y + 4, P.width - 8, P.height - 8 }, 1, goldDim);
    DrawText("CONTROLS", CP_X + 14, CP_Y + 10, 20, { 255, 228, 160, 255 });
    DrawText("click a key to change it", CP_X + 130, CP_Y + 16, 10, mute);
    DrawLineEx({ (float)CP_X + 10, (float)CP_Y + 34 }, { (float)CP_X + CP_W - 10, (float)CP_Y + 34 }, 1, goldDim);
    for (int col = 0; col < 2; ++col) {
        const int x = CP_X + 14 + col * 282;
        DrawText("ACTION", x, CP_Y + 40, 10, gold);
        DrawText("KEY", x + 116, CP_Y + 40, 10, gold);
        DrawText("ALSO", x + 194, CP_Y + 40, 10, gold);
    }
    const float pulse = 0.5f + 0.5f * std::sin(time * 8);
    for (int a = 0; a < ctl::NACT; ++a) {
        const Rectangle r0 = BindRect(a, 0);
        const bool none = !ctl::bind[a][0] && !ctl::bind[a][1];
        DrawText(ctl::DEFS[a].name, (int)r0.x - 116, (int)r0.y + 4, 10, none ? Color{ 240, 110, 100, 255 } : text);
        for (int s = 0; s < 2; ++s) {
            const Rectangle r = BindRect(a, s);
            const bool sel = ctlSel == a * 2 + s, cap = ctlCapture == a * 2 + s;
            const bool changed = ctl::bind[a][s] != (s ? ctl::DEFS[a].k1 : ctl::DEFS[a].k0);
            DrawRectangleRounded(r, 0.3f, 6, cap ? Color{ (unsigned char)(70 + 50 * pulse), 56, 24, 255 } : sel ? Color{ 60, 52, 40, 255 } : Color{ 32, 30, 40, 255 });
            DrawRectangleRoundedLinesEx(r, 0.3f, 6, 1, cap || sel ? gold : Color{ 70, 66, 78, 255 });
            const std::string n = cap ? "press a key" : ctl::CodeName(ctl::bind[a][s]);
            DrawText(n.c_str(), (int)(r.x + r.width / 2 - MeasureText(n.c_str(), 10) / 2.0f), (int)r.y + 4, 10,
                     cap ? Color{ 255, 230, 150, 255 } : ctl::bind[a][s] == 0 ? Color{ 100, 98, 108, 255 } : changed ? Color{ 140, 220, 255, 255 } : text);
        }
    }
    // ---- debug keys (moved here from the title screen)
    const int dy = CP_Y + 52 + ROWS * 21 + 8;
    DrawText("DEBUG KEYS", CP_X + 14, dy, 10, gold);
    DrawLineEx({ (float)CP_X + 86, (float)dy + 5 }, { (float)CP_X + CP_W - 14, (float)dy + 5 }, 1, goldDim);
    const char* dbg[2] = { "F9  title: start in the Crystal Caves / in game: skip to the next region     F5  graphics quality",
                           "F3  painted sprites / 3D     F4  3D hero on / off     F6  heat haze     F11  full screen     F12  screenshot" };
    for (int i = 0; i < 2; ++i) DrawText(dbg[i], CP_X + 14, dy + 15 + i * 13, 10, mute);
    if (!ctlMsg.empty()) DrawText(ctlMsg.c_str(), CP_X + CP_W / 2 - MeasureText(ctlMsg.c_str(), 10) / 2, CP_Y + CP_H - 34, 10, { 255, 210, 120, 255 });
    const char* foot = ctlCapture >= 0 ? "Press the new key or mouse button      ESC  cancel"
                                       : "CLICK / ENTER  change      RIGHT-CLICK / DEL  clear      R  reset all      ESC  back";
    DrawText(foot, CP_X + CP_W / 2 - MeasureText(foot, 10) / 2, CP_Y + CP_H - 19, 10, { 230, 200, 130, 255 });
}
