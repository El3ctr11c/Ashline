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

// See world.hpp. Multiply by large odd constants, then fold high bits down
// (xor-shift), so neighbouring inputs give unrelated outputs.
unsigned positionHash(int x, int z, int seed) {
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
  Biome kind = Biome(positionHash(i, j, seed ^ 837) % 5);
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
    unsigned order = positionHash(73, 19, seed);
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
  double phase = (positionHash(11, 5, seed) % 10000) * .0006283185;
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
      return (positionHash(i + dx, j + dz, seed) % 1000) / 1000.;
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

// --- 3D noise: caves and ore veins (terrain version 5) ----------------------

static unsigned mix3(int x, int y, int z, int seed) {
  return positionHash(x, z * 31 + y * 1009, seed);
}
// Value noise in 3D: random values at grid points `scale` metres apart,
// blended smoothly in between. Returns roughly -0.5 .. 0.5.
static double noise3(int seed, double x, double y, double z, double scale) {
  x /= scale, y /= scale, z /= scale;
  int i = floor(x), j = floor(y), k = floor(z);
  double u = x - i, v = y - j, t = z - k;
  // Smoothstep the blend so the grid does not show as creases.
  u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v), t = t * t * (3 - 2 * t);
  auto at = [&](int a, int b, int c) {
    return (mix3(i + a, j + b, k + c, seed) % 1000) / 1000. - .5;
  };
  auto plane = [&](int c) {
    return lerp(lerp(at(0, 0, c), at(1, 0, c), u),
                lerp(at(0, 1, c), at(1, 1, c), u), v);
  };
  return lerp(plane(0), plane(1), t);
}

// Is (x, y, z) inside a cave? Tunnels run where two independent noise
// fields are both near zero: each field is zero on a wavy sheet, and two
// sheets cross along a wavy line. Rarer big caverns fill in the gaps.
static bool cave(const World &w, int x, int y, int z, int surface) {
  if (y < 3 || y > surface - 1)
    return false;
  double a = noise3(w.seed ^ 0x51, x, y * 1.6, z, 22);
  double b = noise3(w.seed ^ 0x9e, x, y * 1.6, z, 22);
  double width = y > surface - 4 ? .035 : .06; // narrow near the surface
  if (abs(a) < width && abs(b) < width)
    return true;
  return y < surface - 8 && noise3(w.seed ^ 0x2c, x, y * 2.2, z, 34) > .34;
}

// Deep blocks of the newer terrain: rock with veins of coal, iron and
// copper, each a blob where its own noise field is high.
static int deepBlock(const World &w, int x, int y, int z, int surface) {
  if (y < surface - 3 && noise3(w.seed ^ 0x101, x, y, z, 6) > .33)
    return Coal;
  if (y < surface - 6 && noise3(w.seed ^ 0x202, x, y, z, 5) > .34)
    return IronOre;
  if (y < 18 && noise3(w.seed ^ 0x303, x, y, z, 5) > .36)
    return Copper;
  return Rock;
}

// --- generate(): one chunk's blocks ----------------------------------------
// Built in passes, each allowed to overwrite the ones before: ground
// columns, trees, the pumping station, rail depots, ruins, then pumps,
// berry bushes and litter on top.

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
        if (w.richTerrain ? cave(w, X + x, y, Z + z, h)
                          : y > 2 && y < h - 3 &&
                                sin(.23 * (X + x) + y * .32) +
                                        cos(.19 * (Z + z) - y * .41) >
                                    1.68)
          continue; // cave
        int block;
        if (y == h)
          block = top;
        else if (y > h - 3) // the two layers under the top
          block = desert ? Sand : top == Rock ? Rock : Soil;
        else if (w.richTerrain) // ore veins
          block = deepBlock(w, X + x, y, Z + z, h);
        else // deep down: rock, with iron ore in about 1 cell of 29
          block = positionHash(X + x, Z + z, w.seed ^ y) % 29 ? Rock : IronOre;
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
           positionHash(a, b, w.seed) % 68))
        continue;
      auto zone = w.biome(a, b);
      if (zone == Biome::Desert ||
          (zone == Biome::Meadow && positionHash(a, b, w.seed ^ 78) % 10))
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

// Where the pumping station stands, as an offset from its original spot
// beside spawn. Newer worlds move it somewhere else for every seed.
static Cell stationOffset(const World &w) {
  if (!w.richTerrain)
    return {0, 0, 0};
  double angle = (positionHash(5, 9, w.seed) % 628) * .01,
         distance = 70 + positionHash(9, 5, w.seed) % 90;
  int dx = round(distance * cos(angle)), dz = round(distance * sin(angle));
  // Raise or lower it to the ground there (it was designed for height 19).
  int dy = clamp(w.height(dx - 6, dz - 15) - 19, -6, 20);
  return {dx, dy, dz};
}

// A derelict pumping station with a broken roof and striped chimney.
static void pumpingStation(const World &w, ChunkBuilder &chunk) {
  auto [ox, oy, oz] = stationOffset(w);
  int X = chunk.X - ox, Z = chunk.Z - oz; // work in the station's own frame
  if (X > 8 || X + ChunkSize < -12 || Z > -4 || Z + ChunkSize < -20)
    return; // not in this chunk
  for (int x = -10; x <= -3; x++)
    for (int z = -18; z <= -12; z++) {
      for (int y = w.height(x + ox, z + oz); y <= 19 + oy; y++)
        chunk.set(x - X, y, z - Z, Rock);
      for (int y = 20; y <= 24; y++)
        if (((x == -10 || x == -3 || z == -18 || z == -12) &&
             !(z == -12 && x >= -7 && x <= -6 && y < 23) &&
             !(y == 22 && x % 3)) ||
            (y == 24 && x < -5))
          chunk.set(x - X, y + oy, z - Z, Brick);
      if (x <= -9 && z <= -17)
        for (int y = 24; y < 34; y++)
          chunk.set(x - X, y + oy, z - Z, y % 4 ? Brick : Rock);
    }
}

// Abandoned rail depots repeat on the high side of alternating river
// valleys.
static void railDepots(const World &w, ChunkBuilder &chunk) {
  int X = chunk.X, Z = chunk.Z;
  if (w.rivers) {
    // Newer worlds shift the depot grid by the seed.
    int sx = w.richTerrain ? positionHash(2, 7, w.seed) % 144 : 0,
        sz = w.richTerrain ? positionHash(7, 2, w.seed) % 112 : 0;
    int hub = round((X + 8 + 32 - sx) / 144.) * 144 - 32 + sx;
    int rail = round((Z + 8 + 24 - sz) / 112.) * 112 - 24 + sz;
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

// --- Ruins (terrain version 5) ----------------------------------------------
// The world is divided into RuinGrid x RuinGrid cells; about half hold one
// ruin, of a kind and at a spot inside the cell chosen by the seed. Every
// chunk asks the nearby cells what they contain and draws its share.

constexpr int RuinGrid = 80;
enum class Ruin { Watchtower, Cottage, StoneCircle, BrokenWall, MineEntrance };

// Writes absolute world positions into the chunk being generated.
struct RuinBuilder {
  ChunkBuilder &chunk;
  const World &w;
  unsigned salt; // differs per ruin, so each crumbles differently
  void set(int x, int y, int z, int b) {
    chunk.set(x - chunk.X, y, z - chunk.Z, b);
  }
  // How high the wall column at (x, z) still stands, out of `full`: it
  // has lost up to `loss` blocks off the top. Breaking whole columns
  // (rather than random blocks) leaves no stones floating in the air.
  int standing(int x, int z, int full, int loss) const {
    return full - int(positionHash(x, z, w.seed ^ salt) % (loss + 1));
  }
  // Fill columns under a footprint with cobble so the ruin sits level.
  void foundation(int x0, int z0, int x1, int z1, int floorY) {
    for (int x = x0; x <= x1; x++)
      for (int z = z0; z <= z1; z++)
        for (int y = w.height(x, z) + 1; y < floorY; y++)
          set(x, y, z, Cobble);
  }
};

// A square stone tower, crumbling more toward the top.
static void watchtower(RuinBuilder &b, int cx, int cz, int g, int height) {
  b.foundation(cx - 2, cz - 2, cx + 2, cz + 2, g);
  for (int x = -2; x <= 2; x++)
    for (int z = -2; z <= 2; z++) {
      bool wall = abs(x) == 2 || abs(z) == 2;
      int top = b.standing(cx + x, cz + z, height, height / 2);
      for (int y = 0; y < top && wall; y++) {
        bool door = z == 2 && x == 0 && y < 2;
        bool slit = y == 2 && (x == 0 || z == 0); // arrow slits
        if (!door && !slit)
          b.set(cx + x, g + y, cz + z, StoneBrick);
      }
      // A rotten timber floor, where the walls still hold it up.
      if (!wall && top > 5 && b.standing(cx + z, cz + x, 4, 1) == 4)
        b.set(cx + x, g + 4, cz + z, Timber);
    }
  for (int i = 0; i < 10; i++) { // fallen stones around the base
    int x = cx + int(positionHash(i, 1, b.salt) % 9) - 4,
        z = cz + int(positionHash(1, i, b.salt) % 9) - 4;
    if (abs(x - cx) > 2 || abs(z - cz) > 2)
      b.set(x, b.w.height(x, z) + 1, z, i % 3 ? Cobble : Stones);
  }
}

// A small cottage: cobble walls, a doorway, window gaps and a thatched
// roof with holes in it.
static void cottage(RuinBuilder &b, int cx, int cz, int g) {
  b.foundation(cx - 3, cz - 3, cx + 3, cz + 2, g);
  for (int x = -3; x <= 3; x++)
    for (int z = -3; z <= 2; z++) {
      bool wall = abs(x) == 3 || z == -3 || z == 2;
      int top = b.standing(cx + x, cz + z, 3, 2);
      for (int y = 0; y < top && wall; y++) {
        bool door = z == 2 && x == 0 && y < 2;
        bool window = y == 1 && (x == -2 || x == 2) && z == -3;
        if (!door && !window)
          b.set(cx + x, g + y, cz + z, y == 2 ? Plaster : Cobble);
      }
      // Roof: one thatch layer, the ridge a block higher. Rows over walls
      // that have fallen have fallen in too.
      bool ridge = z == -1 || z == 0;
      if (b.standing(cx + x, 0, 3, 1) == 3)
        b.set(cx + x, g + 3 + ridge, cz + z, Thatch);
    }
  b.set(cx + 1, g, cz - 1, Sticks); // left behind by the last tenant
}

// Standing stones in a ring around a low altar.
static void stoneCircle(RuinBuilder &b, int cx, int cz) {
  for (int i = 0; i < 8; i++) {
    int x = cx + round(5 * cos(i * .785)), z = cz + round(5 * sin(i * .785));
    int g = b.w.height(x, z) + 1, tall = 1 + positionHash(i, 3, b.salt) % 4;
    for (int y = 0; y < tall; y++)
      b.set(x, g + y, z, StoneBrick);
  }
  int g = b.w.height(cx, cz) + 1;
  b.set(cx, g, cz, Cobble);
}

// What is left of a long wall: uneven stone with plaster patches.
static void brokenWall(RuinBuilder &b, int cx, int cz) {
  bool alongX = b.salt % 2;
  for (int i = -6; i <= 6; i++) {
    int x = cx + (alongX ? i : 0), z = cz + (alongX ? 0 : i);
    int g = b.w.height(x, z) + 1, tall = positionHash(i, 7, b.salt) % 4;
    for (int y = 0; y < tall; y++)
      b.set(x, g + y, z, y == tall - 1 && i % 3 == 0 ? Plaster : StoneBrick);
  }
}

// A timber-framed entrance with a shaft slanting down past coal seams.
static void mineEntrance(RuinBuilder &b, int cx, int cz, int g) {
  for (int side : {-1, 1})
    for (int y = 0; y < 3; y++)
      b.set(cx + side, g + y, cz, Timber);
  for (int x = -1; x <= 1; x++)
    b.set(cx + x, g + 3, cz, Timber);
  for (int step = 0; step < 12; step++) { // stairs going down to the south
    int y = g - step, z = cz + step;
    if (y < 4)
      break;
    for (int x = -1; x <= 1; x++)
      for (int up = 0; up < 3; up++)
        b.set(cx + x, y + up, z, Air);
    b.set(cx - 2, y + 1, z, step % 3 ? Coal : Timber); // walls: coal, props
    b.set(cx + 2, y + 1, z, step % 3 ? Coal : Timber);
  }
}

static void ruins(const World &w, ChunkBuilder &chunk) {
  if (!w.richTerrain)
    return;
  // Grid cells whose ruin (at most ~12 m across) could reach this chunk.
  int gx0 = floor((chunk.X - 20.) / RuinGrid),
      gx1 = floor((chunk.X + ChunkSize + 20.) / RuinGrid);
  int gz0 = floor((chunk.Z - 20.) / RuinGrid),
      gz1 = floor((chunk.Z + ChunkSize + 20.) / RuinGrid);
  for (int gx = gx0; gx <= gx1; gx++)
    for (int gz = gz0; gz <= gz1; gz++) {
      unsigned roll = positionHash(gx, gz, w.seed ^ 0x7a11);
      if (roll % 100 >= 55)
        continue; // an empty cell
      int cx = gx * RuinGrid + 16 + int(roll / 100 % (RuinGrid - 32)),
          cz = gz * RuinGrid + 16 + int(roll / 9973 % (RuinGrid - 32));
      if (hypot(cx, cz) < 30 || (w.rivers && w.bank(cx, cz) < 6))
        continue; // keep spawn and rivers clear
      int g = w.height(cx, cz) + 1;
      if (g > WorldHeight - 16)
        continue;
      RuinBuilder b{chunk, w, roll};
      switch (Ruin(roll / 7 % 5)) {
      case Ruin::Watchtower:
        watchtower(b, cx, cz, g, 8 + roll % 5);
        break;
      case Ruin::Cottage:
        cottage(b, cx, cz, g);
        break;
      case Ruin::StoneCircle:
        stoneCircle(b, cx, cz);
        break;
      case Ruin::BrokenWall:
        brokenWall(b, cx, cz);
        break;
      case Ruin::MineEntrance:
        mineEntrance(b, cx, cz, g);
        break;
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
      unsigned roll = positionHash(a, b, w.seed ^ 8191);
      if (a == -2 && b == -4)
        chunk.set(x, h + 1, z, Pump);
      else if ((a == 2 && b == -3) || (a == 3 && b == -4))
        chunk.set(x, h + 1, z, Berry);
      else if (hypot(a, b) > 12 && hypot(a + 6, b + 14) > 8) {
        if (roll % 2800 == 0)
          chunk.set(x, h + 1, z, Pump);
        else if (roll % 105 == 0)
          chunk.set(x, h + 1, z, Berry);
        else if (w.richTerrain) { // sticks under trees, stones anywhere
          unsigned litter = positionHash(a, b, w.seed ^ 0x5717);
          auto zone = w.biome(a, b);
          bool wooded = zone == Biome::Forest || zone == Biome::Snow;
          if (litter % (wooded ? 45 : 140) == 0)
            chunk.set(x, h + 1, z, Sticks);
          else if (litter % (zone == Biome::Mountain ? 40 : 90) == 1)
            chunk.set(x, h + 1, z, Stones);
        }
      }
    }
}

Chunk World::generate(ChunkKey k) const {
  ChunkBuilder chunk{{}, k[0] * ChunkSize, k[1] * ChunkSize};
  groundColumns(*this, chunk);
  trees(*this, chunk);
  pumpingStation(*this, chunk);
  railDepots(*this, chunk);
  ruins(*this, chunk);
  resources(*this, chunk);
  return chunk.c;
}
