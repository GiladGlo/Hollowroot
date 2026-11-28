// Hollowroot - procedural foliage/bark textures and foliage shaders (realistic trees)
#pragma once
#include "raylib.h"

// 2048x1024 leaf atlas, 4x2 cells of 512: 0 oak, 1 dense oak, 4 birch, 5 pine spray (twig along +u),
// 2 grass clump, 3 tall wild grass, 6 grass + wildflowers, 7 dense low grass (blades rooted at the cell bottom)
Image GenLeafAtlas();
// 512x512 bark atlas: left half rough brown bark, right half birch bark
Image GenBarkAtlas();

// 1024x1024 tileable ground atlas (height in alpha): 0 grass ground, 1 soil + pebbles, 2 cliff rock strata, 3 forest floor
Image GenGroundAtlas();

extern const char* GROUND_VS;
extern const char* GROUND_FS;
extern const char* FOLIAGE_VS;
extern const char* FOLIAGE_FS;
extern const char* FOLIAGE_DEPTH_VS;
extern const char* FOLIAGE_DEPTH_FS;
