// Hollowroot - sound effects and ambience (see Audio.cpp)
#pragma once
#include "raylib.h"
#include <map>
#include <string>
#include <vector>
#include <cstdint>

class Game;

class Audio {
public:
    bool Init();
    void Unload();
    void Update(Game& g, float dt);
    void Play(const std::string& name, float vol = 1, float pitch = 1, float pan = 0.5f);
    float master = 0.8f, fxVol = 1.0f, ambVol = 0.8f, musicVol = 0.6f;
private:
    struct Variant { Sound src{}; Sound alias[3]{}; int next = 0; };
    struct Loop { Music m{}; float vol = 0; };
    std::map<std::string, std::vector<Variant>> groups;
    std::map<std::string, Loop> loops;
    bool ok = false;
    uint32_t rng = 12345;
    float callT = 8;
    // ---- music: an exploration track (day / night pair, alternating), the title theme, and a battle layer
    struct Track { Music m{}; float vol = 0; bool ok = false; };
    std::map<std::string, Track> music;
    std::string explore;                                       // current exploration track
    float battle = 0, calmT = 0;
    void UpdateMusic(Game& g, float dt);
};
