// ===========================================================================
//  minimap.cpp  —  the map in the top-right corner (O toggles it)
// ===========================================================================
//  The map is a 64x64 texture: one texel per 2x2 m patch of ground, coloured
//  by the block on top and shaded by slope, so hills read at a glance. North
//  (-z) is up.
//
//  Two tricks keep it cheap:
//  - The texture covers a fixed grid of the world (snapped to 32 m), not a
//    square centred on the player. Walking only changes which part of it
//    we show (by texture coordinates); it is rebuilt only when the player
//    moves into the next 32 m square.
//  - Rebuilding happens a few rows per frame, never all at once, so it
//    never causes a stutter. Edits show up the next time a row comes round.
#include "render/render_parts.hpp"
#include <SDL3/SDL_opengl.h>
using namespace std;

namespace {
constexpr int Texels = 64; // texture is Texels x Texels
constexpr int MetresPerTexel = 2;
constexpr int Snap = 32; // the grid origin moves in steps of this
constexpr int Span = Texels * MetresPerTexel; // 128 m covered
constexpr int Shown = 80; // metres across the visible window
constexpr int RowsPerFrame = 4;

struct MapTexture {
  GLuint id = 0;
  int originX = 1 << 30, originZ = 1 << 30; // world position of texel (0, 0)
  int nextRow = 0;                          // the row to refresh next
  unsigned char pixels[Texels][Texels][3] = {};
};

// What colour one 2x2 m patch is, looking down from above.
int patchColor(World &w, int x, int z, int &top) {
  int h = w.height(x, z);
  top = h;
  // Look a little above the ground for buildings and trees.
  for (int y = min(WorldHeight - 1, h + 10); y >= max(0, h - 4); y--) {
    int b = w.get({x, y, z});
    if (b == Air || isLitter(b) || isCrop(b))
      continue;
    top = y;
    if (isFluid(b))
      return 0x3d7fae; // water blocks
    if (w.rivers && w.bank(x + .5, z + .5) < 0 && y <= h)
      return 0x3d7fae; // river water
    if (w.coasts && y <= h && h + 1 < WaterLevel && w.water(x + .5, z + .5)) {
      if (w.biome(x, z) == Biome::Marsh)
        return 0x46573c; // marsh pool
      // The sea: paler in the shallows, darker in deep water.
      double deep = clamp((WaterLevel - 1 - w.relief(x, z)) / 8, 0., 1.);
      return int(0x5c + (0x1f - 0x5c) * deep) * 65536 +
             int(0x9c + (0x50 - 0x9c) * deep) * 256 +
             int(0xa8 + (0x78 - 0xa8) * deep);
    }
    if (b == Grass) {
      if (w.snowy(x, z, y))
        return 0xe8eef0;
      auto zone = w.biome(x, z);
      return zone == Biome::Savanna ? 0xa89452
             : zone == Biome::Marsh ? 0x58683a
             : zone == Biome::Burnt ? 0x3e3a35
                                    : 0x6f9446;
    }
    if (b == Redwood || b == SequoiaLeaves)
      return 0x204d37;
    if (b == MossStone)
      return 0x68764d;
    if (b == Concrete)
      return 0x8f8d88;
    if (b == Asphalt)
      return 0x3c3d40;
    if (b == CharredLog)
      return 0x2a2522;
    if (b == Sandbag)
      return 0x9c8a62;
    if (b == TankTrap || b == BarbedWire)
      return 0x55575a;
    if (b == PineLeaves)
      return 0x2f5a3c;
    if (isMachine(b))
      return finishes[b - Generator];
    if (b == Pump)
      return 0x458392;
    return b <= Sand ? palette[b] : 0x887969;
  }
  return 0x3d7fae; // nothing solid: open water or a deep hole
}

void refreshRows(World &w, MapTexture &map, int rows) {
  for (int n = 0; n < rows; n++) {
    int row = map.nextRow;
    map.nextRow = (map.nextRow + 1) % Texels;
    int z = map.originZ + row * MetresPerTexel;
    w.height(map.originX - MetresPerTexel, z); // warm the relief cache
    for (int col = 0; col < Texels; col++) {
      int x = map.originX + col * MetresPerTexel, top;
      int c = patchColor(w, x, z, top);
      // Light from the north-west: ground rising toward the light is
      // brighter, falling away darker.
      int west = w.height(x - MetresPerTexel, z),
          north = w.height(x, z - MetresPerTexel);
      double shade =
          clamp(1 + .07 * (top - west) + .07 * (top - north), .7, 1.25);
      unsigned char *p = map.pixels[row][col];
      p[0] = min(255., (c >> 16 & 255) * shade);
      p[1] = min(255., (c >> 8 & 255) * shade);
      p[2] = min(255., (c & 255) * shade);
    }
    glBindTexture(GL_TEXTURE_2D, map.id);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, row, Texels, 1, GL_RGB,
                    GL_UNSIGNED_BYTE, map.pixels[row]);
  }
}

// A marker: a small square with a dark border.
void dot(double x, double y, int size, int color) {
  rect(x - size / 2. - 1, y - size / 2. - 1, size + 2, size + 2, 0x0b0f10);
  rect(x - size / 2., y - size / 2., size, size, color);
}
} // namespace

void drawMinimap(Game &g, const Player &p, double yaw, int left, int top,
                 int size) {
  static MapTexture map;
  World &w = g.w;
  if (!map.id) {
    glGenTextures(1, &map.id);
    glBindTexture(GL_TEXTURE_2D, map.id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, Texels, Texels, 0, GL_RGB,
                 GL_UNSIGNED_BYTE, map.pixels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
  // Keep the player inside the texture with room to spare: the texture
  // starts Span/2 metres north-west of the player, snapped to the grid.
  auto snap = [](double v) {
    return int(floor((v - Span / 2. + Snap / 2.) / Snap)) * Snap;
  };
  int ox = snap(p.x), oz = snap(p.z);
  if (ox != map.originX || oz != map.originZ) {
    // Moved to a new square: rebuild it all now (rare, and the old
    // picture would be in the wrong place).
    map.originX = ox;
    map.originZ = oz;
    map.nextRow = 0;
    refreshRows(w, map, Texels);
  } else
    refreshRows(w, map, RowsPerFrame);

  // Frame, then the visible window of the texture.
  rect(left - 4, top - 4, size + 8, size + 8, 0x111b1d, .9);
  double u0 = (p.x - Shown / 2. - ox) / Span,
         v0 = (p.z - Shown / 2. - oz) / Span, du = double(Shown) / Span;
  glEnable(GL_TEXTURE_2D);
  glBindTexture(GL_TEXTURE_2D, map.id);
  glColor3f(1, 1, 1);
  glBegin(GL_QUADS);
  glTexCoord2d(u0, v0);
  glVertex2i(left, top);
  glTexCoord2d(u0 + du, v0);
  glVertex2i(left + size, top);
  glTexCoord2d(u0 + du, v0 + du);
  glVertex2i(left + size, top + size);
  glTexCoord2d(u0, v0 + du);
  glVertex2i(left, top + size);
  glEnd();
  glDisable(GL_TEXTURE_2D);

  // World position to map position; false if it is off the map.
  double scale = double(size) / Shown;
  auto onMap = [&](double x, double z, double &sx, double &sy) {
    sx = left + size / 2. + (x - p.x) * scale;
    sy = top + size / 2. + (z - p.z) * scale;
    return sx > left + 3 && sx < left + size - 3 && sy > top + 3 &&
           sy < top + size - 3;
  };
  double sx, sy;
  for (auto &a : w.wildlife(p.x, p.z, g.clock))
    if (!a.bird() && !a.dead && onMap(a.feet[0], a.feet[2], sx, sy))
      dot(sx, sy, 3, a.herd() ? 0xc98a55 : 0xd8cbb4);
  for (auto &[c, m] : w.machines)
    if (m.type == Campfire && m.charge && onMap(c[0] + .5, c[2] + .5, sx, sy))
      dot(sx, sy, 4, 0xff9a3a);
  for (auto &s : w.ships)
    if (s.built && onMap(s.x, s.z, sx, sy))
      dot(sx, sy, 6, 0xf4ead2);
  for (auto &[name, other] : g.people)
    if (&other != &p && onMap(other.x, other.z, sx, sy))
      dot(sx, sy, 5, 0x60e2ec);

  // You: an arrow in the middle, pointing where you look.
  double cx = left + size / 2., cy = top + size / 2.;
  double fx = sin(yaw), fy = -cos(yaw); // forward, in screen directions
  auto corner = [&](double along, double across) {
    glVertex2d(cx + fx * along - fy * across, cy + fy * along + fx * across);
  };
  for (int pass : {0, 1}) { // dark outline, then the arrow
    double grow = pass ? 0 : 2;
    color(pass ? 0xffb64e : 0x0b0f10);
    glBegin(GL_TRIANGLES);
    corner(8 + grow, 0);
    corner(-5 - grow, 5 + grow);
    corner(-5 - grow, -5 - grow);
    glEnd();
  }
  label(left + size / 2 - 5, top + 4, "N", 0xfff4d8);
}
