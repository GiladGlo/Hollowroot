// Hollowroot - UI typography: see UiFont.h. Fonts in assets/fonts (SIL Open Font License, see OFL-*.txt there).
#include "UiFont.h"
#include <string>

namespace ui {
namespace {
struct Face { Font f{}; bool ok = false; float scale = 1, spacing = 0; int yOff = 0; };
Face faces[6];
bool loaded = false;

Face Open(const char* file, int raster, float scale, float spacing) {
    Face fc;
    for (std::string b : { std::string(GetApplicationDirectory()) + "assets/fonts/", std::string("assets/fonts/") }) {
        const std::string p = b + file;
        if (!FileExists(p.c_str())) continue;
        fc.f = LoadFontEx(p.c_str(), raster, nullptr, 0);
        if (fc.f.texture.id == 0) continue;
        GenTextureMipmaps(&fc.f.texture);
        SetTextureFilter(fc.f.texture, TEXTURE_FILTER_TRILINEAR);
        fc.ok = true; fc.scale = scale; fc.spacing = spacing;
        break;
    }
    return fc;
}

const Face& Pick(int size, Role role) {
    if (role == Auto) role = size >= 30 ? Fancy : size >= 20 ? Title : Body;
    const Face& f = faces[role];
    return f.ok ? f : faces[Body];
}
}

void Load() {
    if (loaded) return;
    faces[Body] = Open("AlegreyaSans-Medium.ttf", 96, 1.3f, 0.02f);       // Alegreya runs small: 1.3x matches the old pixel font's height
    faces[Title] = Open("Cinzel-Bold.ttf", 128, 1.0f, 0.04f);
    faces[Fancy] = Open("CinzelDecorative-Bold.ttf", 160, 1.0f, 0.03f);
    faces[Whisper] = Open("CormorantGaramond-SemiBoldItalic.ttf", 128, 1.45f, 0.02f);
    faces[Number] = Open("AlegreyaSans-ExtraBold.ttf", 96, 1.35f, 0.02f);
    loaded = true;
}

void Unload() {
    for (auto& f : faces) if (f.ok) { UnloadFont(f.f); f.ok = false; }
    loaded = false;
}

int Measure(const char* text, int size, Role role) {
    const Face& f = Pick(size, role);
    if (!f.ok) return MeasureText(text, size);
    const float s = size * f.scale;
    return (int)(MeasureTextEx(f.f, text, s, s * f.spacing).x + 0.5f);
}

void Text(const char* text, int x, int y, int size, Color col, Role role) {
    const Face& f = Pick(size, role);
    if (!f.ok) { DrawText(text, x, y, size, col); return; }
    const float s = size * f.scale;
    // the old pixel font sat on its top edge at y with height == size; centre the TTF line box on that same band
    const float dy = (size - s) * 0.5f;
    DrawTextEx(f.f, text, { (float)x, (float)y + dy }, s, s * f.spacing, col);
}
}
