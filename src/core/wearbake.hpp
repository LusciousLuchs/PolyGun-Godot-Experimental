// Rust and grime (0.9.30): a part's surface worn by the years, baked into a picture that repeats seamlessly: its colour
// (or its own picture) with grime, then by what it's made of (wearKind): rust blotches and pits on steel, green on
// copper and its alloys, a dull white bloom on aluminum; scratches through to bare metal; scratches, dents, pits and
// cracks on wood and plastics; and the surface's height alongside (0.10.13). No graphics: each game makes its textures.
#pragma once
#include <string>
#include <vector>

namespace wearbake {
struct Picture { int w = 0, h = 0; std::vector<unsigned char> rgba; };   // RGBA8, top row first (w 0: none)
// 0..1 heights, n across: a height picture's own (its red), else the picture's brightness blurred and stretched
std::vector<float> heights(const Picture& p, bool isHeight, int n);
struct Result { int n = 512; std::vector<unsigned char> rgba; std::vector<float> height; float relief = 0; };
// picHeights: the clean picture's 0..1 heights at 512 across (or empty), picRelief their depth; brighten: the colours
// multiplied by it (the raylib game draws it tinted 230/255 so a highlight can still brighten it)
Result bake(const Picture& pic, const std::vector<float>& picHeights, double picRelief, int baseR, int baseG, int baseB, int kind,
            double wear, const std::string& seedText, float brighten);
}
