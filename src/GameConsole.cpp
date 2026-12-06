// Hollowroot - debug console: ~ opens it (the game waits while it is open), type a command and press Enter.
// /? lists the commands. These replace the old debug keys (F3 F4 F5 F6 F9 F12) and the FPS counter.
#include "GameInternal.h"
#include <sstream>

namespace {
struct Cmd { const char* name; const char* args; const char* help; };
const Cmd CMDS[] = {
    { "/?",       "",            "this list (also /help)" },
    { "/depth",   "N",           "start a run at depth N (1-9)" },
    { "/region",  "",            "title: start in the Crystal Caves (boosted hero); in game: skip to the next region" },
    { "/king",    "[1-3]",       "fight the Hollow King (optionally from phase 2 or 3)" },
    { "/remains", "[search]",    "stand by the fallen adventurer; /remains 1 also releases its soul" },
    { "/lair",    "",            "go down into the Crystal Golem's lair (cave depths)" },
    { "/fire",    "",            "stand at the campfire" },
    { "/exit",    "",            "stand a few steps before the depth's exit" },
    { "/xp",      "N",           "gain N experience" },
    { "/hp",      "PCT",         "set health to PCT % of max" },
    { "/gear",    "N",           "fill every gear slot + N bag items (9+ = rare + legendary)" },
    { "/loot",    "N",           "N gear drops on the ground ahead" },
    { "/weapons", "",            "flame blade + fire arrows" },
    { "/ranks",   "N",           "all spells learned at rank N" },
    { "/wolves",  "N",           "spawn N wolves / spiders ahead" },
    { "/goblins", "N",           "spawn N goblins / lizard men ahead" },
    { "/heavy",   "5|6",         "spawn a Ruin Sentinel (5) or Barrow Troll (6) ahead" },
    { "/calm",    "",            "remove all enemies" },
    { "/gfx",     "[low|high|ultra]", "graphics quality (no argument: next)" },
    { "/sprites", "",            "painted sprites / 3D models" },
    { "/hero",    "",            "3D hero on / off" },
    { "/haze",    "",            "heat haze on / off" },
    { "/fps",     "",            "FPS counter on / off" },
    { "/shot",    "",            "full-resolution screenshot (screenshot_NNN.png next to the game)" },
    { "/clear",   "",            "clear the console" },
};
const Color OKC = { 150, 230, 150, 255 }, ERRC = { 255, 120, 110, 255 }, HEAD = { 255, 220, 140, 255 };
}

void Game::ConLog(const std::string& s, Color c) {
    conLog.push_back({ s, c });
    if (conLog.size() > 200) conLog.erase(conLog.begin(), conLog.begin() + 50);
}

void Game::UpdateConsole() {
    conBlink += GetFrameTime();
    for (int ch = GetCharPressed(); ch > 0; ch = GetCharPressed())
        if (ch >= 32 && ch < 127 && ch != '`' && ch != '~' && conInput.size() < 80) conInput += (char)ch;
    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !conInput.empty()) conInput.pop_back();
    if (IsKeyPressed(KEY_ESCAPE)) { consoleOpen = false; SfxUi("ui_back", 0.5f); return; }
    if (!conHist.empty() && (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_DOWN))) {         // command history
        if (IsKeyPressed(KEY_UP)) conHistIdx = conHistIdx < 0 ? (int)conHist.size() - 1 : std::max(0, conHistIdx - 1);
        else conHistIdx = conHistIdx < 0 ? -1 : conHistIdx + 1 >= (int)conHist.size() ? -1 : conHistIdx + 1;
        conInput = conHistIdx < 0 ? "" : conHist[conHistIdx];
    }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
        std::string line = conInput;
        conInput.clear(); conHistIdx = -1;
        while (!line.empty() && line.back() == ' ') line.pop_back();
        if (line.empty()) return;
        if (conHist.empty() || conHist.back() != line) conHist.push_back(line);
        ConLog("> " + line, { 200, 200, 210, 255 });
        RunCommand(line);
    }
}

void Game::RunCommand(const std::string& line) {
    std::istringstream in(line);
    std::string cmd; in >> cmd;
    for (auto& c : cmd) c = (char)std::tolower((unsigned char)c);
    if (!cmd.empty() && cmd[0] != '/') cmd = "/" + cmd;              // the slash is optional
    int n = 0; std::string arg; const bool hasNum = (bool)(in >> arg) && !arg.empty();
    if (hasNum) n = std::atoi(arg.c_str());
    auto InRun = [&]() { if (state != State::Playing && state != State::CharPanel && state != State::Paused) DebugStartAtWave(std::max(1, depth)); state = State::Playing; };
    auto Done = [&](const std::string& s, bool close) { ConLog(s, OKC); if (close) consoleOpen = false; };

    if (cmd == "/?" || cmd == "/help") {
        ConLog("Commands (the / is optional;  UP / DOWN  history,  ESC or ~  close):", HEAD);
        for (const Cmd& c : CMDS) ConLog(std::string(c.name) + "\t" + c.args + "\t" + c.help);
    } else if (cmd == "/clear") conLog.clear();
    else if (cmd == "/depth") { const int d = std::clamp(hasNum ? n : 1, 1, 9); DebugStartAtWave(d); Done(TextFormat("Run started at depth %d", d), true); }
    else if (cmd == "/region") { DebugJumpRegion(); Done(TextFormat("Now at depth %d", depth), true); }
    else if (cmd == "/king") { DebugKing(hasNum ? std::clamp(n, 1, 3) : 1); Done("The Hollow King awaits", true); }
    else if (cmd == "/remains") { InRun(); if (!remainsOk) { ConLog("No fallen adventurer on this depth", ERRC); return; } DebugAtRemains(hasNum ? n : 0); Done("At the fallen adventurer", true); }
    else if (cmd == "/lair") { InRun(); if (!lvl.lair.on) { ConLog("No golem lair on this depth (try /depth 4)", ERRC); return; } DebugAtLair(1); Done("In the golem's lair", true); }
    else if (cmd == "/fire") { InRun(); DebugAtFire(0); Done("At the campfire", true); }
    else if (cmd == "/exit") { InRun(); DebugAtExit(3); Done("Near the exit", true); }
    else if (cmd == "/xp") { if (!hasNum || n <= 0) { ConLog("Usage: /xp N", ERRC); return; } InRun(); GainXp(n); Done(TextFormat("+%d XP (level %d)", n, pl.level), false); }
    else if (cmd == "/hp") { InRun(); DebugHp((float)std::clamp(hasNum ? n : 100, 1, 100)); Done(TextFormat("Health %d%%", std::clamp(hasNum ? n : 100, 1, 100)), false); }
    else if (cmd == "/gear") { InRun(); DebugGear(hasNum ? n : 0); Done("Gear filled", false); }
    else if (cmd == "/loot") { InRun(); DebugLoot(hasNum ? std::max(1, n) : 5); Done("Loot dropped ahead", true); }
    else if (cmd == "/weapons") { InRun(); DebugWeapons(); Done("Flame blade + fire arrows", false); }
    else if (cmd == "/ranks") { InRun(); DebugRanks(std::clamp(hasNum ? n : 5, 1, 5)); Done("Spells ranked", false); }
    else if (cmd == "/wolves") { InRun(); DebugWolves(hasNum ? std::max(1, n) : 3); Done("Spawned", true); }
    else if (cmd == "/goblins") { InRun(); DebugGoblins(hasNum ? std::max(1, n) : 3); Done("Spawned", true); }
    else if (cmd == "/heavy") { InRun(); DebugHeavy(n == 6 ? 6 : 5); Done(n == 6 ? "Barrow Troll ahead" : "Ruin Sentinel ahead", true); }
    else if (cmd == "/calm") { InRun(); DebugCalm(); Done("All enemies removed", false); }
    else if (cmd == "/gfx") {
        const char* q[3] = { "low", "high", "ultra" };
        int k = (gfxQuality + 1) % 3;
        if (hasNum) { for (int i = 0; i < 3; ++i) if (arg == q[i]) k = i; }
        gfxQuality = k; SaveSettings();
        Done(TextFormat("Graphics: %s", q[k]), false);
    }
    else if (cmd == "/sprites") { reqToggle |= 1; Done("Toggled painted sprites / 3D", false); }
    else if (cmd == "/hero") { reqToggle |= 2; Done("Toggled the 3D hero", false); }
    else if (cmd == "/haze") { reqToggle |= 4; Done("Toggled heat haze", false); }
    else if (cmd == "/fps") { showFps = !showFps; Done(showFps ? "FPS counter on" : "FPS counter off", false); }
    else if (cmd == "/shot") { reqShot = true; Done("Screenshot saved next to the game", true); }
    else ConLog("Unknown command: " + cmd + "   (type /? for the list)", ERRC);
}

void Game::DrawConsole() {
    if (!consoleOpen) return;
    const int H = 330, lineH = 11;
    DrawRectangle(0, 0, VW, H, { 8, 8, 12, 225 });
    DrawRectangleGradientV(0, H, VW, 6, { 0, 0, 0, 120 }, { 0, 0, 0, 0 });
    DrawLineEx({ 0, (float)H }, { (float)VW, (float)H }, 1, { 214, 176, 104, 200 });
    ui::Text("DEBUG CONSOLE", 8, 4, 10, { 214, 176, 104, 255 });
    ui::Text("/? for commands   ESC / ~ close", VW - 8 - ui::Measure("/? for commands   ESC / ~ close", 10), 4, 10, { 150, 146, 150, 255 });
    const int maxLines = (H - 40) / lineH;
    const int first = std::max(0, (int)conLog.size() - maxLines);
    for (int i = first; i < (int)conLog.size(); ++i) {
        const std::string& s = conLog[i].first;
        const int y = 20 + (i - first) * lineH;
        const size_t t1 = s.find('\t');
        if (t1 == std::string::npos) { ui::Text(s.c_str(), 8, y, 10, conLog[i].second); continue; }
        const size_t t2 = s.find('\t', t1 + 1);                    // command list: name | arguments | what it does
        ui::Text(s.substr(0, t1).c_str(), 16, y, 10, { 255, 220, 140, 255 });
        ui::Text(s.substr(t1 + 1, t2 - t1 - 1).c_str(), 66, y, 10, { 150, 200, 255, 255 });
        ui::Text(s.substr(t2 + 1).c_str(), 150, y, 10, conLog[i].second);
    }
    const int iy = H - 16;
    DrawRectangle(4, iy - 3, VW - 8, 14, { 255, 255, 255, 14 });
    const std::string shown = "> " + conInput;
    ui::Text(shown.c_str(), 8, iy, 10, WHITE);
    if (std::fmod(conBlink, 1.0f) < 0.55f) DrawRectangle(8 + ui::Measure(shown.c_str(), 10) + 1, iy - 1, 5, 11, { 255, 220, 140, 220 });
}
