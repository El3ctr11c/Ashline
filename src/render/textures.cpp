// ===========================================================================
//  textures.cpp  —  pixel-art block textures, painted by code
// ===========================================================================
//  Every block texture is 16x16 pixels, made when the game starts. Pixel
//  artists work with a *ramp*: a handful of shades of one material, from
//  shadow to highlight, rather than every possible colour. Shadows lean
//  cool (toward blue-purple) and highlights warm (toward cream), which
//  makes even simple shapes look lit. Each texture below picks a ramp and
//  then paints shapes with it: clumps, cracks, bricks with mortar,
//  pebbles with a lit top edge, boards with seams.
//
//  Textures repeat across the ground, so they must tile: anything that
//  runs off one edge comes back on the opposite edge (see Canvas::at).
#include "render/gfx.hpp"
#include "world/blocks.hpp"
#include <algorithm>
#include <cmath>
#include <random>
using namespace std;

namespace {
constexpr int N = 16; // texture size in pixels

// Mixes colours a and b: t = 0 gives a, t = 1 gives b.
int blend(int a, int b, double t) {
  int out = 0;
  for (int shift : {16, 8, 0}) {
    double ca = a >> shift & 255, cb = b >> shift & 255;
    out |= clamp(int(round(ca + (cb - ca) * t)), 0, 255) << shift;
  }
  return out;
}
int scale(int c, double f) {
  int out = 0;
  for (int shift : {16, 8, 0})
    out |= clamp(int(round((c >> shift & 255) * f)), 0, 255) << shift;
  return out;
}

// Five shades of a base colour: 0 deepest shadow ... 2 the base ... 4
// highlight. Shadows are darker and pulled toward cool purple; highlights
// brighter and pulled toward warm cream.
struct Ramp {
  int shade[5];
  explicit Ramp(int base) {
    shade[0] = blend(scale(base, .52), 0x2b2342, .25);
    shade[1] = blend(scale(base, .74), 0x2b2342, .12);
    shade[2] = base;
    shade[3] = blend(scale(base, 1.14), 0xfff1c8, .10);
    shade[4] = blend(scale(base, 1.3), 0xfff1c8, .25);
  }
  int operator[](int i) const { return shade[clamp(i, 0, 4)]; }
};

// The 16x16 picture being painted.
struct Canvas {
  int px[N][N] = {};
  int &at(int x, int y) { // wraps around, so shapes tile
    return px[(y % N + N) % N][(x % N + N) % N];
  }
  void fill(int c) {
    for (auto &row : px)
      for (auto &p : row)
        p = c;
  }
};

// Smooth random values over the tile, repeating every 16 pixels: a 4x4
// grid of random numbers (cells 4 px wide), blended in between. Used to
// make soft clumps of light and dark, like patches of moss on a stone.
struct Clumps {
  double grid[4][4];
  explicit Clumps(mt19937 &rng) {
    for (auto &row : grid)
      for (auto &v : row)
        v = rng() % 1000 / 1000.;
  }
  double operator()(int x, int y) const {
    double fx = (x + .5) / 4 - .5, fy = (y + .5) / 4 - .5;
    int i = floor(fx), j = floor(fy);
    double a = fx - i, b = fy - j;
    auto g = [&](int u, int v) {
      return grid[(v % 4 + 4) % 4][(u % 4 + 4) % 4];
    };
    return (g(i, j) * (1 - a) + g(i + 1, j) * a) * (1 - b) +
           (g(i, j + 1) * (1 - a) + g(i + 1, j + 1) * a) * b;
  }
};

// Base texture for earthy materials: clumps of three middle shades.
void clumpy(Canvas &c, const Ramp &r, mt19937 &rng, int low = 1, int high = 3) {
  Clumps clumps(rng);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      double v = clumps(x, y) + (rng() % 100) / 400.; // a little roughness
      c.at(x, y) = r[low + min(high - low, int(v * (high - low + 1)))];
    }
}

// A pebble or lump: a small blob with a lit top-left and shadowed
// bottom-right, which is what makes it read as raised.
void lump(Canvas &c, const Ramp &r, int x, int y, int w, int h) {
  if (w <= 2 && h <= 2) { // too small to outline: one lit corner
    c.at(x, y) = r[4];
    c.at(x + 1, y) = c.at(x, y + 1) = r[3];
    c.at(x + 1, y + 1) = r[2];
    c.at(x, y + 2) = c.at(x + 1, y + 2) = r[0];
    return;
  }
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      bool corner = (i == 0 || i == w - 1) && (j == 0 || j == h - 1);
      if (corner && w > 2 && h > 2)
        continue; // round the corners off
      int s = j == 0 || i == 0 ? 4 : j == h - 1 || i == w - 1 ? 1 : 3;
      c.at(x + i, y + j) = r[s];
    }
  for (int i = 1; i <= max(1, w - 2); i++) // a shadow under it
    c.at(x + i, y + h) = r[0];
}

// A thin dark crack wandering across, with a highlight along one side.
void crack(Canvas &c, const Ramp &r, mt19937 &rng, int x, int y, int length) {
  for (int k = 0; k < length; k++) {
    c.at(x, y) = r[0];
    c.at(x, y - 1) = r[3];
    x += 1;
    y += int(rng() % 3) - 1;
  }
}

// A row-and-column wall of blocks (bricks, stone blocks): w x h each, every
// other row shifted by `offset`, with mortar lines of colour `mortar`.
// Each block gets a lit top edge and a shadowed bottom edge.
void masonry(Canvas &c, const Ramp &r, mt19937 &rng, int w, int h, int offset,
             int mortar) {
  for (int row = 0; row * h < N; row++)
    for (int col = -1; col * w < N; col++) {
      int left = col * w + (row % 2) * offset, top = row * h;
      int tone =
          2 + int(rng() % 3) - 1; // each block a slightly different shade
      for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
          int s = j == 0 ? tone + 1 : j == h - 2 ? tone - 1 : tone;
          if ((i * 7 + j * 3 + col) % 11 == 0)
            s -= 1; // pits
          c.at(left + i, top + j) = j == h - 1 || i == w - 1 ? mortar : r[s];
        }
    }
}

// Ore: rock with clusters of bright ore chunks, alternating between two
// ore colours (pass the same one twice for a single colour).
void ore(Canvas &c, mt19937 &rng, int oreA, int oreB, int clusters) {
  Ramp stone(0x8c8a84), a(oreA), b(oreB);
  clumpy(c, stone, rng);
  for (int k = 0; k < clusters; k++)
    lump(c, k % 2 ? b : a, rng() % N, rng() % N, 2, 2);
}

// Grass: clumpy green with short blades (a light tip over a dark root).
void grass(Canvas &c, const Ramp &r, mt19937 &rng) {
  clumpy(c, r, rng, 2, 3); // gentle, so the tile does not show a grid
  for (int k = 0; k < 28; k++) {
    int x = rng() % N, y = rng() % N;
    c.at(x, y) = r[4];
    c.at(x, y + 1) = r[3];
    c.at(x, y + 2) = r[1];
  }
}

// Leaves: dense needle clusters with dark gaps between them.
void needles(Canvas &c, const Ramp &r, mt19937 &rng) {
  c.fill(r[1]);
  for (int k = 0; k < 26; k++) {
    int x = rng() % N, y = rng() % N, dir = rng() % 2 ? 1 : -1;
    for (int i = 0; i < 4; i++)
      c.at(x + i * dir, y + i / 2) = r[i == 0 ? 4 : i < 3 ? 3 : 2];
  }
  for (int k = 0; k < 10; k++)
    c.at(rng() % N, rng() % N) = r[0];
}

void paint(int b, Canvas &c, mt19937 &rng) {
  switch (b) {
  case Soil: {
    Ramp r(0x8a5f40);
    clumpy(c, r, rng);
    for (int k = 0; k < 5; k++) // pebbles
      lump(c, Ramp(0x8f877a), rng() % N, rng() % N, 2, 2);
    for (int k = 0; k < 12; k++)
      c.at(rng() % N, rng() % N) = r[0];
    break;
  }
  case Rock: {
    Ramp r(0x8e8c86);
    clumpy(c, r, rng, 1, 3);
    for (int k = 0; k < 3; k++)
      crack(c, r, rng, rng() % N, rng() % N, 4 + rng() % 4);
    break;
  }
  case redwoodEnd: {
    Ramp r(0xc07540);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) {
        double d = hypot(x - 7.1, y - 8.2);
        c.at(x, y) = d > 7.5 ? 0x723926 : r[1 + int(d * 1.5) % 3];
      }
    break;
  }
  case Redwood: {
    Ramp r(0x974429);
    for (int x = 0; x < N; x++) {
      int ridge = x % 5 == 0 ? 0 : x % 5 == 1 ? 1 : x % 5 == 2 ? 3 : 2;
      for (int y = 0; y < N; y++)
        c.at(x, y) = r[ridge + int(rng() % 3) - 1];
    }
    for (int i = 0; i < 6; i++) {
      int x = rng() % 16, y = rng() % 16;
      for (int j = 0; j < 5; j++)
        c.at(x, y + j) = r[0];
    }
    break;
  }
  case Concrete: { // cast panels with seams, stains and cracks
    Ramp r(0x9a9892);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++)
        c.at(x, y) = r[2 + int(rng() % 5 == 0) - int(rng() % 9 == 0)];
    for (int x = 0; x < N; x++) // a seam between pours
      c.at(x, 11) = r[1];
    for (int y = 3; y < 11; y++) // rust streaking down from rebar
      if (y % 2 || rng() % 2)
        c.at(5, y) = 0x7a5a44;
    int x = 2 + rng() % 4, y = 1;
    for (int i = 0; i < 9; i++) { // a crack
      c.at(x, y) = 0x55534f;
      x = clamp(x + int(rng() % 3) - 1, 0, N - 1);
      y = min(N - 1, y + 1);
    }
    break;
  }
  case Asphalt: { // dark grit with pale stones in it
    Ramp r(0x3a3b3d);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) {
        int roll = rng() % 12;
        c.at(x, y) = roll == 0 ? 0x6d6c68 : r[2 + (roll < 3) - (roll > 9)];
      }
    break;
  }
  case Hull:
  case Grating:
  case RedCanvas:
  case CanvasSkin: {
    Ramp r(b == RedCanvas ? 0xad3c2d : b == CanvasSkin ? 0xdac7a3 : 0x57656a);
    clumpy(c, r, rng, 1, 3);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) {
        auto &pixel = c.at(x, y);
        if (b == CanvasSkin || b == RedCanvas) {
          if (x == 0 || y == 0)
            pixel = r[0];
          else if (x == 1 && y % 3)
            pixel = r[4];
          else if (rng() % 14 == 0)
            pixel = r[1];
        } else if (b == Grating) {
          pixel =
              (x % 4 && y % 4) ? 0x202729 : (x % 4 == 0 ? 0x77807b : 0x515b5d);
        } else {
          if (x == 0 || y == 0)
            pixel = 0x2c3337;
          else if (x == 1 || y == 1)
            pixel = 0x94988a;
          if ((x == 2 || x == 13) && (y == 2 || y == 13))
            pixel = 0xc4a376;
          if (y > 12 && rng() % 6 == 0)
            pixel = 0x955536;
        }
      }
    break;
  }
  case CharredLog: { // bark burnt black: cracked into squares, embers deep in
    Ramp r(0x2e2724);
    for (int x = 0; x < N; x++)
      for (int y = 0; y < N; y++) {
        bool crack = x % 4 == (y / 4 % 2) * 2 || y % 4 == 0;
        c.at(x, y) = crack ? r[0] : r[1 + (x * 7 + y * 3) % 3];
      }
    for (int k = 0; k < 5; k++) // glowing embers in the cracks
      c.at(rng() % N, (rng() % 4) * 4) = k % 2 ? 0x8a3a1c : 0xb4552a;
    for (int k = 0; k < 6; k++) // pale ash
      c.at(rng() % N, rng() % N) = 0x77716b;
    break;
  }
  case Sandbag: { // two rows of plump burlap bags, staggered, tied off
    Ramp r(0xb09c6e);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) {
        int row = y / 8, v = y % 8;
        int u = (x + row * 5) % 10; // 10 wide, 8 tall: one bag
        // Rounded: dark at the gaps, lit across the top of each bag.
        double du = abs(u - 4.5) / 5, dv = abs(v - 3.5) / 4;
        double round = du * du + dv * dv;
        int s = round > .92 ? 0 : round > .6 ? 1 : v < 3 ? 3 : 2;
        if (s >= 2 && (x + y * 2) % 5 == 0)
          s--; // the weave
        c.at(x, y) = r[s];
      }
    for (int row = 0; row < 2; row++) // the tied ends
      c.at((9 - row * 5 + N) % N, row * 8 + 4) = 0x5c4a30;
    break;
  }
  case scorched: { // burnt ground: ash and charcoal, a few grass blades
    Ramp r(0x3b3632);
    clumpy(c, r, rng, 1, 3);
    for (int k = 0; k < 14; k++)
      c.at(rng() % N, rng() % N) = k % 3 ? 0x6d675f : 0x1f1b19;
    for (int k = 0; k < 3; k++)
      c.at(rng() % N, rng() % N) = 0x5d6236; // a little regrowth
    break;
  }
  case MossStone: {
    masonry(c, Ramp(0x898675), rng, 12, 7, 6, 0x393e39);
    Ramp moss(0x587037);
    for (int x = 0; x < N; x++)
      for (int y = 0; y < N; y++)
        if (y > 12 + 2 * sin(x * .53) || rng() % 8 == 0)
          c.at(x, y) = moss[1 + rng() % 3];
    break;
  }
  case SequoiaLeaves:
    needles(c, Ramp(0x2f6343), rng);
    break;
  case Log: { // bark: deep vertical grooves between rough ridges
    Ramp r(0x6e4630);
    for (int x = 0; x < N; x++) {
      int groove = (x + (x / 4) % 2) % 4 == 0;
      for (int y = 0; y < N; y++)
        c.at(x, y) = groove ? r[0] : r[1 + (x * 5 + y / 3) % 3];
    }
    for (int k = 0; k < 4; k++) { // breaks across the bark
      int x = rng() % N, y = rng() % N;
      c.at(x, y) = c.at(x + 1, y) = r[0];
      c.at(x, y - 1) = r[4];
    }
    break;
  }
  case Plank: { // four boards, seams between, joints and nails
    Ramp r(0xc28f58);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) {
        int row = y % 4;
        int s = row == 0 ? 0 : row == 1 ? 4 : 2;
        if (row >= 2 && (x * 3 + y * 5) % 7 == 0)
          s = 1; // wood grain
        c.at(x, y) = r[s];
      }
    for (int board = 0; board < 4; board++) {
      int joint = (board * 7 + 3) % N, y = board * 4;
      for (int j = 1; j < 4; j++)
        c.at(joint, y + j) = r[0];
      c.at(joint + 2, y + 2) = c.at(joint - 2, y + 2) = 0x3b3433; // nails
    }
    break;
  }
  case Brick: {
    Ramp r(0xa8513c);
    masonry(c, r, rng, 8, 4, 4, 0xbcb0a0);
    break;
  }
  case IronOre:
    ore(c, rng, 0xd49a6c, 0xd49a6c, 7);
    break;
  case Coal:
    ore(c, rng, 0x34313a, 0x34313a, 8);
    break;
  case Copper:
    ore(c, rng, 0xd77a3f, 0x5fb595, 8);
    break;
  case Grass:
    grass(c, Ramp(0x74914a), rng);
    break;
  case PineLeaves:
    needles(c, Ramp(0x31613f), rng);
    break;
  case Sand: { // pale, with wind ripples and a few glints
    Ramp r(0xd7c08a);
    for (int y = 0; y < N; y++)
      for (int x = 0; x < N; x++) {
        int wave = int(round(1.5 * sin(x * 2 * M_PI / N)));
        int band = ((y + wave) % 5 + 5) % 5;
        c.at(x, y) = r[band == 0 ? 1 : band == 1 ? 3 : 2];
      }
    for (int k = 0; k < 6; k++)
      c.at(rng() % N, rng() % N) = r[4];
    break;
  }
  case frost: { // snow: white with soft blue shadows and sparkles
    Ramp r(0xe3ecf4);
    clumpy(c, r, rng, 2, 3);
    for (int k = 0; k < 10; k++)
      c.at(rng() % N, rng() % N) = blend(r[1], 0xb8cde6, .5); // blue shadow
    for (int k = 0; k < 8; k++)
      c.at(rng() % N, rng() % N) = 0xffffff;
    break;
  }
  case pasture:
    grass(c, Ramp(0x93a95a), rng);
    for (int k = 0; k < 4; k++) // meadow flowers
      c.at(rng() % N, rng() % N) = k % 2 ? 0xf4e27a : 0xf2f0f6;
    break;
  case dryGrass: // savanna: sun-bleached straw with darker stalks
    grass(c, Ramp(0xb39a55), rng);
    for (int k = 0; k < 6; k++)
      c.at(rng() % N, rng() % N) = 0x8c7a45;
    break;
  case bogGrass: // marsh: dark wet grass with patches of mud
    grass(c, Ramp(0x5b6b3c), rng);
    for (int k = 0; k < 9; k++)
      c.at(rng() % N, rng() % N) = k % 3 ? 0x4a3d2c : 0x39321f;
    break;
  case winterPine: { // pine needles with snow settled on top
    Ramp snow(0xe3ecf4);
    needles(c, Ramp(0x35594f), rng);
    for (int x = 0; x < N; x++) {
      int depth = 4 + int(rng() % 3);
      for (int y = 0; y < depth; y++)
        c.at(x, y) = snow[y == depth - 1 ? 1 : y == 0 ? 4 : 3];
    }
    break;
  }
  case Cobble: { // rounded stones, outlined, lit from the top left
    Ramp r(0x8c8a84);
    c.fill(r[0]);
    for (int row = 0; row < 4; row++)
      for (int col = 0; col < 3; col++) {
        int w = 4 + rng() % 2, h = 3 + rng() % 2;
        lump(c, r, col * 6 + (row % 2) * 3, row * 4, w, h);
      }
    break;
  }
  case StoneBrick: {
    Ramp r(0xa5a39b);
    masonry(c, r, rng, 16, 8, 8, 0x5c5a55);
    break;
  }
  case Timber: { // dark vertical boards
    Ramp r(0x4e3425);
    for (int x = 0; x < N; x++)
      for (int y = 0; y < N; y++) {
        int col = x % 8;
        c.at(x, y) = col == 0   ? r[0]
                     : col == 1 ? r[3]
                                : r[(y * 3 + x) % 5 ? 2 : 1];
      }
    break;
  }
  case Thatch: { // straw: overlapping rows of diagonal strokes
    Ramp r(0xc9a85a);
    c.fill(r[1]);
    for (int row = 0; row < 4; row++)
      for (int x = 0; x < N; x++) {
        int y = row * 4 + (x % 2);
        c.at(x, y) = r[4];
        c.at(x, y + 1) = r[3];
        c.at(x, y + 2) = r[2];
        c.at(x, y + 3) = r[row % 2 ? 1 : 0];
      }
    break;
  }
  case Water: { // ripples: pale streaks over deep blue-green
    Ramp r(0x3a7a80);
    clumpy(c, r, rng, 2, 3);
    for (int k = 0; k < 7; k++) {
      int x = rng() % N, y = rng() % N, n = 3 + rng() % 5;
      for (int i = 0; i < n; i++)
        c.at((x + i) % N, y) = 0x8fc4c4;
    }
    break;
  }
  case Plaster: { // smooth, with faint hairline cracks
    Ramp r(0xe6ded0);
    clumpy(c, r, rng, 2, 3);
    crack(c, Ramp(0xd2c8b8), rng, rng() % N, rng() % N, 5);
    break;
  }
  default: // anything else: soft clumps of its palette colour
    clumpy(c, Ramp(b < 13 ? palette[b] : 0x888888), rng);
  }
}
} // namespace

void paintBlockTexture(int b, unsigned char out[16 * 16 * 3]) {
  // Each block its own, same every run. Texture-only slots after Count
  // keep the seeds they had when Count was 54, so new blocks don't
  // repaint them.
  mt19937 rng(1000 + (b >= Count ? 54 + b - Count : b));
  Canvas c;
  paint(b, c, rng);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++)
      for (int i = 0; i < 3; i++)
        out[3 * (N * y + x) + i] = c.px[y][x] >> (16 - 8 * i) & 255;
}
