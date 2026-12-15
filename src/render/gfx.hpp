#pragma once
// ===========================================================================
//  gfx.hpp  —  drawing helpers shared by the renderer files
// ===========================================================================
//  Colours are written as 0xRRGGBB integers, e.g. 0xffb64e is gold.
#include "sim/game.hpp"
#include <SDL3/SDL_opengl.h>

// Base colour of each block id up to Sand (index = Block).
extern const int palette[];
// Accent colour of each machine, indexed by type - Generator.
extern const int finishes[];

// Extra texture slots after Sand. These are only looks chosen while
// meshing (snow on terrain, meadow grass, snowy pines), never saved blocks.
constexpr int redwoodEnd = Count; // texture only, never a saved block
constexpr int dryGrass = Count + 1, bogGrass = Count + 2; // savanna, marsh
constexpr int scorched = Count + 3;                       // burnt forest ground
constexpr int TextureSlots = Count + 4;
constexpr int frost = Sand + 1, pasture = Sand + 2, winterPine = Sand + 3;

// Set the current OpenGL colour; `f` scales brightness.
void color(int c, float f = 1, float alpha = 1);

// 2D (HUD) helpers, in pixels from the window's top-left corner.
void rect(float x, float y, float w, float h, int c, float alpha = 1);
// Text in the built-in 5x7 pixel font. `s` is the pixel size.
// Only A-Z, 0-9 and "-+./" are drawn; other characters leave a space.
void label(int x, int y, std::string word, int c, int s = 2);

// 3D helpers.
// Axis-aligned box: corner (x, y, z), size r x h x r.
void box(double x, double y, double z, double r, double h, int c);
// Shaded box centred on x/z, standing on y: w wide, h tall, depth deep.
void part(double x, double y, double z, double w, double h, double depth, int c,
          GLuint texture = 0);
