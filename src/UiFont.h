// Hollowroot - UI typography (font set "A, storybook fantasy"): every on-screen text goes through ui::Text / ui::Measure.
// Roles: Auto picks by size (small = Alegreya Sans, >= 20 = Cinzel Bold, >= 30 = Cinzel Decorative); Whisper = Cormorant
// Garamond italic (spirits, lore); Number = Alegreya Sans ExtraBold (floating damage / XP). Sizes are in the 640x360
// virtual HUD space like raylib's DrawText; glyphs are rasterised large and filtered, so they stay crisp at any zoom.
#pragma once
#include "raylib.h"

namespace ui {
enum Role { Auto, Body, Title, Fancy, Whisper, Number };
void Load();                                   // after InitWindow; falls back to raylib's font if the files are missing
void Unload();
int Measure(const char* text, int size, Role role = Auto);
void Text(const char* text, int x, int y, int size, Color col, Role role = Auto);
}
