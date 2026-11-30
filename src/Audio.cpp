// Hollowroot - sound: one-shot effects requested by the game (Game::Sfx) and ambience loops driven by the scene.
// Clips live in assets/sfx as name_0.ogg, name_1.ogg ... (built by tools/sfx/build_sfx.py from CC0 packs); a random
// variant is picked each time, with a little pitch / volume jitter so repeats don't sound mechanical. Each variant has a
// few aliases so the same sound can overlap. Effects are panned and faded by their distance from the camera.
#include "Audio.h"
#include "Game.h"
#include "World.h"
#include <cmath>
#include <algorithm>
#include <string>
#include <cstdio>

bool Audio::Init() {
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return false;
    std::string base;
    for (std::string b : { std::string(GetApplicationDirectory()) + "assets/sfx/", std::string("assets/sfx/") })
        if (DirectoryExists(b.c_str())) { base = b; break; }
    if (base.empty()) return false;
    FilePathList fl = LoadDirectoryFiles(base.c_str());
    for (unsigned i = 0; i < fl.count; ++i) {
        std::string path = fl.paths[i], file = GetFileName(fl.paths[i]);
        if (!IsFileExtension(file.c_str(), ".ogg")) continue;
        if (file.rfind("loop_", 0) == 0) {
            Music m = LoadMusicStream(path.c_str());
            if (m.stream.buffer) { m.looping = true; loops[file.substr(5, file.size() - 9)] = { m, 0.0f }; }
            continue;
        }
        size_t us = file.rfind('_');
        if (us == std::string::npos) continue;
        Sound s = LoadSound(path.c_str());
        if (s.frameCount == 0) continue;
        Variant v; v.src = s;
        for (int k = 0; k < 3; ++k) v.alias[k] = LoadSoundAlias(s);
        groups[file.substr(0, us)].push_back(v);
    }
    UnloadDirectoryFiles(fl);
    for (auto& [n, l] : loops) { SetMusicVolume(l.m, 0); PlayMusicStream(l.m); }
    for (std::string b : { std::string(GetApplicationDirectory()) + "assets/music/", std::string("assets/music/") }) {
        if (!DirectoryExists(b.c_str())) continue;
        for (const char* n : { "title", "day1", "day2", "night1", "night2", "battle" }) {
            std::string p = b + n + ".ogg";
            if (!FileExists(p.c_str())) continue;
            Track t; t.m = LoadMusicStream(p.c_str());
            if (!t.m.stream.buffer) continue;
            t.m.looping = std::string(n) == "title" || std::string(n) == "battle";
            t.ok = true; SetMusicVolume(t.m, 0);
            music[n] = t;
        }
        break;
    }
    ok = true;
    if (FILE* f = std::fopen("audio.txt", "w")) { std::fprintf(f, "audio ok: %d sound groups, %d loops, %d music tracks\n", (int)groups.size(), (int)loops.size(), (int)music.size()); std::fclose(f); }
    return true;
}

void Audio::Unload() {
    if (!ok) { if (IsAudioDeviceReady()) CloseAudioDevice(); return; }
    for (auto& [n, g] : groups) for (auto& v : g) { for (auto& a : v.alias) UnloadSoundAlias(a); UnloadSound(v.src); }
    for (auto& [n, l] : loops) UnloadMusicStream(l.m);
    for (auto& [n, t] : music) if (t.ok) UnloadMusicStream(t.m);
    music.clear();
    groups.clear(); loops.clear();
    CloseAudioDevice();
    ok = false;
}

void Audio::Play(const std::string& name, float vol, float pitch, float pan) {
    auto it = groups.find(name);
    if (it == groups.end() || it->second.empty() || master <= 0) return;
    auto& g = it->second;
    rng = rng * 1664525u + 1013904223u;
    Variant& v = g[(rng >> 8) % g.size()];
    Sound& s = v.alias[v.next]; v.next = (v.next + 1) % 3;
    rng = rng * 1664525u + 1013904223u;
    const float j = ((rng >> 8) & 0xFFFF) / 65535.0f - 0.5f;
    SetSoundVolume(s, std::clamp(vol * master * fxVol * (1.0f + 0.12f * j), 0.0f, 1.0f));
    SetSoundPitch(s, std::clamp(pitch * (1.0f + 0.06f * j), 0.3f, 3.0f));
    SetSoundPan(s, std::clamp(pan, 0.0f, 1.0f));
    PlaySound(s);
}

void Audio::Update(Game& g, float dt) {
    if (!ok) return;
    master = g.MasterVol(); musicVol = g.vol[1]; fxVol = g.vol[2]; ambVol = g.vol[3];
    const float duck = 1.0f - 0.5f * g.LowHp();                     // low health: the world fades back behind the heartbeat
    musicVol *= duck; ambVol *= duck;
    UpdateMusic(g, dt);
    // ---- one-shots requested by the game this frame (positional: pan + distance falloff from the camera)
    for (const auto& r : g.sfxQueue) {
        float vol = r.vol, pan = 0.5f;
        if (r.positional) {
            float dx = r.x - g.cam.x, dy = r.y - g.cam.y;
            float d = std::sqrt(dx * dx + dy * dy);
            vol *= std::clamp(1.0f - (d - 260.0f) / 420.0f, 0.0f, 1.0f);
            pan = 0.5f - std::clamp(dx / 700.0f, -0.4f, 0.4f);   // raylib: pan 1 = left, 0 = right
        }
        if (vol > 0.01f) Play(r.name, vol, r.pitch, pan);
    }
    g.sfxQueue.clear();

    // ---- ambience: day birds / night crickets by depth, the stream, the campfire when near; random distant calls
    const bool playing = g.state != State::Title;
    const int region = world::Region(g.depth);
    const float night = region == 1 ? 1.0f : (world::RegionStep(g.depth) == 2 ? 1.0f : 0.0f);   // Ruins Deep: dawn at 7, storm at 9
    const bool under = world::Underground(g.depth);               // caves & catacombs: no birds or crickets; water and drips echo
    auto Target = [&](const char* n, float v) {
        auto it = loops.find(n);
        if (it == loops.end()) return;
        Loop& l = it->second;
        l.vol += (v - l.vol) * std::min(1.0f, dt * 1.5f);
        SetMusicVolume(l.m, std::clamp(l.vol * master * ambVol, 0.0f, 1.0f));
        UpdateMusicStream(l.m);
    };
    const float pcx = g.pl.box.x + g.pl.box.w / 2, pfy = g.pl.box.y + g.pl.box.h;
    float fire = 0;
    if (playing) {
        float d = std::sqrt((pcx - g.campfire.x) * (pcx - g.campfire.x) + (pfy - g.campfire.y) * (pfy - g.campfire.y));
        fire = std::clamp(1.0f - (d - 40.0f) / 320.0f, 0.0f, 1.0f);
    }
    const float calm = g.state == State::Paused ? 0.35f : 1.0f;
    Target("amb_day", under ? 0.0f : 0.55f * (1 - night) * calm);
    Target("amb_night", under ? 0.0f : 0.6f * (0.15f + 0.85f * night) * calm);
    Target("amb_water", (under ? 0.45f : 0.22f) * calm);
    Target("campfire", 0.9f * fire * calm);
    if (playing && g.state == State::Playing) {
        callT -= dt;
        if (callT <= 0) {
            rng = rng * 1664525u + 1013904223u;
            const float u = ((rng >> 8) & 0xFFFF) / 65535.0f;
            callT = 6.0f + 10.0f * u;
            const float pan = 0.2f + 0.6f * u;
            if (under) { callT *= 0.25f; Play("drip", 0.25f + 0.2f * u, 0.8f + 0.5f * u, pan); }
            else if (night > 0.5f) Play(u < 0.6f ? "owl" : "howl", u < 0.6f ? 0.35f : 0.18f, u < 0.6f ? 1.0f : 0.9f, pan);
            else Play("bird", 0.28f, 0.95f + 0.1f * u, pan);
        }
    }
}

// Music: the title theme on the title screen; in a run, an exploration track (day pair for depths 1-3, night pair from
// depth 4, alternating when one ends) with the battle theme fading in over it while enemies engage the hero and out
// again a few seconds after the fight. Pausing and dying dim it. Tracks crossfade.
void Audio::UpdateMusic(Game& g, float dt) {
    if (music.empty()) return;
    const bool title = g.state == State::Title || (g.state == State::Slots && g.slotReturn == State::Title);
    const bool night = world::Region(g.depth) == 1 || world::Underground(g.depth) || world::RegionStep(g.depth) == 2;
    const char* pairA = night ? "night1" : "day1";
    const char* pairB = night ? "night2" : "day2";
    if (!title && (explore.empty() || (explore != pairA && explore != pairB))) explore = (g.depth % 2) ? pairA : pairB;
    // exploration track ended -> switch to the other one of the pair
    auto it = music.find(explore);
    if (!title && it != music.end() && it->second.vol > 0.05f && IsMusicStreamPlaying(it->second.m) &&
        GetMusicTimePlayed(it->second.m) > GetMusicTimeLength(it->second.m) - 3.0f)
        explore = explore == pairA ? pairB : pairA;
    // battle layer
    if (!title && g.combatMusic && g.state == State::Playing) { calmT = 0; battle = std::min(1.0f, battle + dt / 1.2f); }
    else { calmT += dt; if (calmT > 3.5f || title) battle = std::max(0.0f, battle - dt / 4.0f); }
    const float dim = g.state == State::Paused || g.state == State::CharPanel || g.state == State::Slots ? 0.55f : g.state == State::Dead ? 0.35f : 1.0f;
    for (auto& [name, t] : music) {
        float target = 0;
        if (title) target = name == "title" ? 1.0f : 0.0f;
        else if (name == explore) target = (1.0f - 0.8f * battle) * dim;
        else if (name == "battle") target = battle * 0.9f * dim;
        const float rate = target > t.vol ? 0.7f : 0.45f;            // fade in a little faster than out
        t.vol += std::clamp(target - t.vol, -rate * dt, rate * dt);
        const bool playing = IsMusicStreamPlaying(t.m);
        if (t.vol > 0.001f) {
            if (!playing) { if (name == "battle" || !t.m.looping) SeekMusicStream(t.m, 0); PlayMusicStream(t.m); }
            SetMusicVolume(t.m, std::clamp(t.vol * musicVol * master, 0.0f, 1.0f));
            UpdateMusicStream(t.m);
        } else if (playing) StopMusicStream(t.m);
    }
}
