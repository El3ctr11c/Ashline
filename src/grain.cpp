// ===========================================================================
//  grain.cpp  —  film grain, dither and vignette over the 3D view
// ===========================================================================
//  A grainy, slightly retro look (inspired by Lucid Blocks), done without
//  shaders: after the world is drawn we lay a few see-through 2D layers
//  over the whole screen.
//
//  The grain is a 128x128 greyscale texture drawn so each texel covers 2x2
//  screen pixels, at a new random offset about 24 times a second (the rate
//  of film). It is blended with glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR),
//  which works out to
//        result = screen * grain + grain * screen = 2 * grain * screen,
//  so a texel of exactly mid-grey (0.5) leaves the pixel alone, brighter
//  texels lighten it and darker ones darken it. Each texel is mid-grey
//  plus random noise plus a 4x4 ordered-dither ("Bayer") pattern, which
//  gives smooth gradients like the sky a faint cross-hatched texture.
//
//  The vignette darkens the edges of the screen with ordinary alpha
//  blending: transparent in the middle, a little black at the border.
#include "render_parts.hpp"
#include <SDL3/SDL_opengl.h>
#include <chrono>
#include <random>
using namespace std;

namespace {
int strength = 50; // percent, from the settings menu
constexpr int Size = 128;

// Builds the grain texture for the current strength.
GLuint grainTexture() {
  static GLuint tex = 0;
  static int builtFor = -1;
  if (tex && builtFor == strength)
    return tex;
  builtFor = strength;
  // The classic 4x4 Bayer matrix: every value 0-15 once, arranged so
  // neighbouring cells are as different as possible.
  const int bayer[4][4] = {
      {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  mt19937 rng(41);
  normal_distribution<double> noise(0, 1);
  double s = strength / 100.;
  static unsigned char grey[Size * Size];
  for (int y = 0; y < Size; y++)
    for (int x = 0; x < Size; x++) {
      double v =
          128 + s * 13 * noise(rng) + s * 6 * (bayer[y % 4][x % 4] / 7.5 - 1);
      grey[y * Size + x] = clamp(int(round(v)), 0, 255);
    }
  if (!tex)
    glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, Size, Size, 0, GL_LUMINANCE,
               GL_UNSIGNED_BYTE, grey);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  return tex;
}

void vignette(int width, int height, double alpha) {
  // A ring of quads from an inner ellipse (clear) out to the screen's
  // edge (darkened). Each outer point is where the ray from the centre
  // through the inner point meets the edge of the screen.
  double cx = width / 2., cy = height / 2.;
  glBegin(GL_QUAD_STRIP);
  for (int i = 0; i <= 48; i++) {
    double a = i * 2 * M_PI / 48, dx = cos(a), dy = sin(a);
    double reach = min(cx / max(1e-6, abs(dx)), cy / max(1e-6, abs(dy)));
    glColor4f(0, 0, 0, 0);
    glVertex2d(cx + dx * cx * .55, cy + dy * cy * .55);
    glColor4f(0, 0, 0, alpha);
    glVertex2d(cx + dx * reach, cy + dy * reach);
  }
  glEnd();
}
} // namespace

void setGrain(int percent) { strength = clamp(percent, 0, 100); }

void drawGrain(int width, int height) {
  if (strength == 0)
    return;
  // A new random offset ~24 times a second.
  using namespace chrono;
  long frame =
      duration_cast<milliseconds>(steady_clock::now().time_since_epoch())
          .count() /
      42;
  mt19937 rng(frame);
  double u = rng() % Size / double(Size), v = rng() % Size / double(Size);
  double du = width / (2. * Size), dv = height / (2. * Size);

  glEnable(GL_BLEND);
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, grainTexture());
  glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR);
  glColor3f(1, 1, 1);
  glBegin(GL_QUADS);
  glTexCoord2d(u, v);
  glVertex2i(0, 0);
  glTexCoord2d(u + du, v);
  glVertex2i(width, 0);
  glTexCoord2d(u + du, v + dv);
  glVertex2i(width, height);
  glTexCoord2d(u, v + dv);
  glVertex2i(0, height);
  glEnd();
  glDisable(GL_TEXTURE_2D);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  vignette(width, height, .45 * strength / 100.);
}
