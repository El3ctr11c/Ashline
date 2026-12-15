// ===========================================================================
//  worldgen.cpp  —  making the landscape from the seed
// ===========================================================================
//  Nothing here is stored or random: every function is a pure function of
//  (seed, position). Any computer with the same seed builds the same world,
//  so only player edits need saving or sending over the network.
//
//  Ground height comes from relief(), a sum of smooth noise. Its value is
//  not a whole number: blocks.hpp's grid stores the rounded height, and the
//  smooth terrain (terrain.cpp) uses the exact value to shape slopes.
#include "world.hpp"
using namespace std;

// A hash: scrambles (x, z, seed) into a number that looks random but is
// always the same for the same inputs. All generation "randomness" uses it.
static unsigned mix2(int x, int z, int seed) {
  unsigned a = x * 374761393u + z * 668265263u + seed * 2654435761u;
  a = (a ^ (a >> 13)) * 1274126177u;
  return a ^ (a >> 16);
}
// Warp the region lattice before blending elevations across its edges.
// The four nearby regions are discoverable even on unfamiliar seeds.
struct Region {
  Biome kind;
  double strength;
};
static Region region(int x, int z, int seed, bool varied) {
  if (abs(x) < 54 && abs(z) < 54)
    return {Biome::Forest, 1};
  double phase = (unsigned(seed) % 1000) * .00628;
  double u = x + 12 * sin(z * .034 + phase) + 4 * sin(z * .071);
  double v = z + 12 * cos(x * .027 - phase) + 4 * sin(x * .066);
  int i = round(u / 160), j = round(v / 160);
  Biome kind = Biome(mix2(i, j, seed ^ 837) % 5);
  if (!i && !j)
    kind = Biome::Forest;
  if (!i && j == -1)
    kind = Biome::Snow;
  if (!i && j == 1)
    kind = Biome::Meadow;
  if (!j && i == 1)
    kind = Biome::Desert;
  if (!j && i == -1)
    kind = Biome::Mountain;
  if (varied && seed != 73 && abs(i) + abs(j) == 1) {
    // Permute all four compass neighbors without losing any nearby biome.
    unsigned order = mix2(73, 19, seed);
    array<Biome, 4> choices{Biome::Desert, Biome::Mountain, Biome::Snow,
                            Biome::Meadow};
    for (unsigned n = 4; n > 1; n--) {
      swap(choices[n - 1], choices[order % n]);
      order /= n;
    }
    kind = choices[i == 1 ? 0 : i == -1 ? 1 : j == -1 ? 2 : 3];
  }
  double t =
      clamp((80 - max(abs(u - 160 * i), abs(v - 160 * j))) / 39., 0., 1.);
  return {kind, t * t * (3 - 2 * t)};
}
// Centre line of the rivers: riverCenter() (world.hpp), meandering more
// with distance from spawn on seeds other than the original 73.
double World::channel(double z) const {
  double base = riverCenter(z);
  if (!varied || seed == 73)
    return base;
  double phase = (mix2(11, 5, seed) % 10000) * .0006283185;
  return base +
         clamp((abs(z) - 40.) / 65., 0., 1.) *
             (18 * sin(z * .018 + phase) + 8 * cos(z * .041 + 2 * phase));
}
// Distance from (x, z) to the nearest river bank; < 0 means in the water.
// Rivers repeat every 144 m along x.
double World::bank(double x, double z) const {
  return abs(remainder(x - channel(z), 144.)) - riverWidth(z);
}
Biome World::biome(int x, int z) const {
  return biomes ? region(x, z, seed, varied).kind : Biome::Forest;
}
// The top solid cell of column (x, z).
int World::height(int x, int z) const { return int(round(relief(x, z))); }
// Smooth ground height at column (x, z): gentle rolling noise near spawn,
// blended into each biome's own shape, then carved by rivers.
double World::relief(int x, int z) const {
  // Value noise: random heights at grid points s metres apart, blended
  // linearly in between. Larger s gives broader hills.
  auto noise = [&](double s) {
    double a = x / s, b = z / s;
    int i = floor(a), j = floor(b);
    a -= i;
    b -= j;
    auto r = [&](int dx, int dz) {
      return (mix2(i + dx, j + dz, seed) % 1000) / 1000.;
    };
    return lerp(lerp(r(0, 0), r(1, 0), a), lerp(r(0, 1), r(1, 1), a), b);
  };
  // d is 0 at spawn and fades in to 1, keeping the start area flat.
  double d = clamp((hypot(x, z) - 6) / 24., 0., 1.) *
             clamp((hypot(x + 6, z + 14) - 8) / 15., 0., 1.);
  double ground = 18 + d * (23 * noise(48) + 6 * noise(11) - 12);
  if (biomes) {
    auto [kind, f] = region(x, z, seed, varied);
    if (kind == Biome::Mountain) {
      double ridge = 1 - abs(sin(.052 * x + .021 * z + 1.9 * noise(43)));
      ground = lerp(ground,
                    18 + 17 * noise(37) + 22 * ridge * ridge + 4 * noise(9), f);
    } else if (kind == Biome::Desert) {
      double wave = sin(.19 * x + .068 * z + 4 * noise(36));
      double mesa = clamp((noise(25) - .7) * 10, 0., 1.);
      ground = lerp(ground,
                    15 + 5 * noise(50) + 3 * wave +
                        1.1 * sin(.37 * x + .13 * z) + mesa * 10,
                    f);
    } else if (kind == Biome::Snow)
      ground = lerp(ground, 17 + 12 * noise(55) + 4 * noise(17), f);
    else if (kind == Biome::Meadow)
      ground = lerp(ground, 16 + 6 * noise(72) + 2 * noise(16), f);
  }
  if (!rivers)
    return ground;
  double edge = bank(x + .5, z + .5);
  if (edge < 6) {
    double bed = clamp(16.75 + edge * 1.15, 11., 19.);
    ground = lerp(bed, ground, clamp((edge - 2) / 4., 0., 1.));
  }
  return ground;
}
bool World::swimming(double x, double y, double z) const {
  return rivers && y + .55 < 17 && y > relief(floor(x), floor(z)) - .4 &&
         bank(x, z) < .9;
}
// Is there a roof (any block) above p? Rain does not fall on sheltered
// players.
bool World::sheltered(Cell p) {
  for (p[1] += 2; p[1] < WorldHeight; p[1]++)
    if (get(p))
      return true;
  return false;
}

// --- generate(): one chunk's blocks ----------------------------------------
// Built in passes, each allowed to overwrite the ones before: ground
// columns, trees, the pumping station, rail depots, then pumps and berry
// bushes on top.

// Writes blocks into one chunk. Positions are chunk-local; anything outside
// the chunk is ignored, so a tree near a chunk edge can be "drawn" by both
// chunks and each keeps its own half.
struct ChunkBuilder {
  Chunk c{};
  int X, Z; // world position of the chunk's corner
  void set(int x, int y, int z, int b) {
    if (x >= 0 && x < ChunkSize && z >= 0 && z < ChunkSize && y >= 0 &&
        y < WorldHeight)
      c[(y * ChunkSize + z) * ChunkSize + x] = b;
  }
};

// Every column: surface block on top, a few layers of soil (or sand) under
// it, and rock with scattered iron ore below. Thin caves are carved where
// two sine waves line up.
static void groundColumns(const World &w, ChunkBuilder &chunk) {
  int X = chunk.X, Z = chunk.Z;
  for (int z = 0; z < ChunkSize; z++)
    for (int x = 0; x < ChunkSize; x++) {
      int h = w.height(X + x, Z + z);
      auto zone = w.biome(X + x, Z + z);
      bool desert = zone == Biome::Desert;
      bool shore = h < 14 || (w.rivers && w.bank(X + x + .5, Z + z + .5) < 2);
      int top = Grass;
      if (desert || (shore && zone != Biome::Snow))
        top = Sand;
      else if (zone == Biome::Mountain && h >= 27)
        top = Rock; // bare rock high in the mountains
      for (int y = 0; y <= h; y++) {
        if (y > 2 && y < h - 3 &&
            sin(.23 * (X + x) + y * .32) + cos(.19 * (Z + z) - y * .41) > 1.68)
          continue; // cave
        int block;
        if (y == h)
          block = top;
        else if (y > h - 3) // the two layers under the top
          block = desert ? Sand : top == Rock ? Rock : Soil;
        else // deep down: rock, with iron ore in about 1 cell of 29
          block = mix2(X + x, Z + z, w.seed ^ y) % 29 ? Rock : IronOre;
        chunk.set(x, y, z, block);
      }
    }
}

// Pine trees on about one column in 68, never in deserts, on high
// mountains, in rivers or at spawn. Columns two cells outside the chunk are
// included so trees on a neighbour's edge put their leaves in this one.
static void trees(const World &w, ChunkBuilder &chunk) {
  int X = chunk.X, Z = chunk.Z;
  for (int z = -2; z < ChunkSize + 2; z++)
    for (int x = -2; x < ChunkSize + 2; x++) {
      int a = X + x, b = Z + z;
      if (!(a == 4 && b == -5) &&
          (hypot(a, b) < 9 || hypot(a + 6, b + 14) < 9 ||
           mix2(a, b, w.seed) % 68))
        continue;
      auto zone = w.biome(a, b);
      if (zone == Biome::Desert ||
          (zone == Biome::Meadow && mix2(a, b, w.seed ^ 78) % 10))
        continue;
      int h = w.height(a, b);
      if (zone == Biome::Mountain && h >= 29)
        continue;
      if (h < 15 || (w.rivers && w.bank(a, b) < 2))
        continue;
      for (int y = 3; y <= 7; y++)
        for (int i = -2; i <= 2; i++)
          for (int j = -2; j <= 2; j++)
            if (abs(i) + abs(j) <= (8 - y) / 2)
              chunk.set(x + i, h + y, z + j, PineLeaves);
      for (int y = 1; y <= 5; y++)
        chunk.set(x, h + y, z, Log);
    }
}

// A hand-placed landmark near spawn.
static void pumpingStation(const World &w, ChunkBuilder &chunk) {
  int X = chunk.X, Z = chunk.Z;
  for (int x = -10; x <= -3; x++)
    for (int z = -18; z <= -12; z++) {
      for (int y = w.height(x, z); y <= 19; y++)
        chunk.set(x - X, y, z - Z, Rock);
      for (int y = 20; y <= 24; y++)
        if (((x == -10 || x == -3 || z == -18 || z == -12) &&
             !(z == -12 && x >= -7 && x <= -6 && y < 23) &&
             !(y == 22 && x % 3)) ||
            (y == 24 && x < -5))
          chunk.set(x - X, y, z - Z, Brick);
      if (x <= -9 && z <= -17)
        for (int y = 24; y < 34; y++)
          chunk.set(x - X, y, z - Z, y % 4 ? Brick : Rock);
    }
}

// Abandoned rail depots repeat on the high side of alternating river
// valleys.
static void railDepots(const World &w, ChunkBuilder &chunk) {
  int X = chunk.X, Z = chunk.Z;
  if (w.rivers) {
    int hub = round((X + 8 + 32) / 144.) * 144 - 32;
    int rail = round((Z + 8 + 24) / 112.) * 112 - 24;
    for (int wing : {-1, 1}) {
      int cx = hub + wing * 6, cz = rail + (wing < 0 ? 5 : -4);
      int floorY = w.height(cx, cz) + 1;
      for (int dx = -4; dx <= 4; dx++)
        for (int dz = -5; dz <= 5; dz++) {
          int x = cx + dx - X, z = cz + dz - Z;
          if (x < 0 || z < 0 || x >= ChunkSize || z >= ChunkSize)
            continue;
          for (int y = w.height(X + x, Z + z); y <= floorY; y++)
            chunk.set(x, y, z, Rock);
          chunk.set(x, floorY, z, Plank);
          for (int y = 1; y <= 9; y++) {
            bool wall = abs(dx) == 4 || abs(dz) == 5;
            bool opening = (dz == 5 && abs(dx) <= 1 && y < 4) ||
                           (y == 2 && dx % 3 != 0 && dz % 3 != 0);
            bool roof = y == 5 && dx + dz < 4;
            int b = roof ? Plank : wall && !opening && y < 5 ? Brick : Air;
            if (dx == -3 && dz == -4 && y > 3)
              b = Brick;
            chunk.set(x, floorY + y, z, b);
          }
        }
    }
  }
}

// Water pumps and berry bushes on open grass, plus a fixed pump and two
// bushes beside spawn. Keep the starting trail clear.
static void resources(const World &w, ChunkBuilder &chunk) {
  int X = chunk.X, Z = chunk.Z;
  Chunk &c = chunk.c;
  for (int z = 0; z < ChunkSize; z++)
    for (int x = 0; x < ChunkSize; x++) {
      int a = X + x, b = Z + z, h = w.height(a, b);
      if (c[(h * ChunkSize + z) * ChunkSize + x] != Grass ||
          c[((h + 1) * ChunkSize + z) * ChunkSize + x])
        continue;
      unsigned roll = mix2(a, b, w.seed ^ 8191);
      if (a == -2 && b == -4)
        chunk.set(x, h + 1, z, Pump);
      else if ((a == 2 && b == -3) || (a == 3 && b == -4))
        chunk.set(x, h + 1, z, Berry);
      else if (hypot(a, b) > 12 && hypot(a + 6, b + 14) > 8) {
        if (roll % 2800 == 0)
          chunk.set(x, h + 1, z, Pump);
        else if (roll % 105 == 0)
          chunk.set(x, h + 1, z, Berry);
      }
    }
}

Chunk World::generate(ChunkKey k) const {
  ChunkBuilder chunk{{}, k[0] * ChunkSize, k[1] * ChunkSize};
  groundColumns(*this, chunk);
  trees(*this, chunk);
  pumpingStation(*this, chunk);
  railDepots(*this, chunk);
  resources(*this, chunk);
  return chunk.c;
}
