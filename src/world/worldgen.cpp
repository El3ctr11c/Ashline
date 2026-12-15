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
#include "world/world.hpp"
#include <optional>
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
  double burn = 0; // burnt forest: 1 at the city's edge, 0 where it ends
};
static Region region(int x, int z, int seed, bool varied, bool groves,
                     bool coasts) {
  if (abs(x) < 54 && abs(z) < 54)
    return {Biome::Forest, 1};
  double phase = (unsigned(seed) % 1000) * .00628;
  double u = x + 12 * sin(z * .034 + phase) + 4 * sin(z * .071);
  double v = z + 12 * cos(x * .027 - phase) + 4 * sin(x * .066);
  int i = round(u / 160), j = round(v / 160);
  int kinds = coasts ? 9 : groves ? 7 : 5; // newer terrain, more kinds
  Biome kind = Biome(positionHash(i, j, seed ^ 837) % kinds);
  if (groves && i == -1 && j == -1)
    kind = Biome::Sequoia;
  if (groves && i == 1 && j == 1)
    kind = Biome::Wildflowers;
  if (coasts && i == 1 && j == -1)
    kind = Biome::Savanna;
  if (coasts && i == -1 && j == 1)
    kind = Biome::Marsh;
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
// --- Seas and islands (terrain version 7) -----------------------------------

// Smooth value noise: random values 0..1 at grid points `s` metres apart,
// blended with a smoothstep so broad shapes have no creases.
static double smoothNoise(double x, double z, double s, int seed) {
  x /= s, z /= s;
  int i = floor(x), j = floor(z);
  double u = x - i, v = z - j;
  u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
  auto r = [&](int a, int b) {
    return (positionHash(i + a, j + b, seed) % 1000) / 1000.;
  };
  return lerp(lerp(r(0, 0), r(1, 0), u), lerp(r(0, 1), r(1, 1), u), v);
}
double World::sea(double x, double z) const {
  if (!coasts)
    return 0;
  // "Land potential": high inland, low out at sea. Two scales of noise
  // give big continents with ragged bays and headlands.
  double land = .65 * smoothNoise(x, z, 330, seed ^ 0x5ea) +
                .35 * smoothNoise(x, z, 95, seed ^ 0x5eb);
  // Everything within about 200 m of spawn is land.
  land += clamp((270 - hypot(x, z)) / 80, 0., 1.);
  // Every world has one sure sea past ~300 m, in a direction picked by the
  // seed (south on the original seed 73), so there is always a coast to find.
  double a = seed == 73 ? 1.5708 : (positionHash(3, 31, seed) % 628) * .01;
  land -= .5 * clamp((x * cos(a) + z * sin(a) - 280) / 110, 0., 1.);
  return clamp((.44 - land) / .3, 0., 1.); // the wider, the gentler the shore
}
// How much an island rises from the sea floor here: 0 for open sea, up to
// 1 at an island's heart. Islands are the peaks of a patchy noise field.
static double islandLift(const World &w, double x, double z) {
  double n = .75 * smoothNoise(x, z, 64, w.seed ^ 0x15a) +
             .25 * smoothNoise(x, z, 23, w.seed ^ 0x15b);
  double t = clamp((n - .6) / .16, 0., 1.);
  return t * t * (3 - 2 * t);
}
// --- Climate (terrain version 8) ---------------------------------------------
// Older worlds deal biomes out on a 160 m grid, which looks like a patchwork
// of same-sized squares. Newer ones work like a real atlas: three smooth
// maps lie over the world (temperature, rainfall and ruggedness) and each
// place's biome follows from its climate. So regions come in natural sizes
// and shapes, and neighbours make sense: deserts border savanna, not snow.

// Value noise bunches up around 0.5; stretch it to use the whole 0..1 range.
static double stretch(double n) { return clamp((n - .5) * 1.6 + .5, 0., 1.); }

// Terrain 10: the map of where cities once stood (at a point already
// shifted for ragged borders). None near spawn: it fades in from 200 m.
static double urbanMap(const World &w, double x, double z, double wx,
                       double wz) {
  return stretch(.72 * smoothNoise(wx, wz, 640, w.seed ^ 0xc17) +
                 .28 * smoothNoise(wx, wz, 640 / 3.7, w.seed ^ 0xc17 * 7)) -
         .6 * clamp((260 - hypot(x, z)) / 80, 0., 1.);
}
// The urban map and how steeply it climbs (per metre of the shifted
// coordinates the map is read at), worked out from the same noise samples.
static double urbanSlope(const World &w, double x, double z, double wx,
                         double wz, double &slope, double *dir = nullptr) {
  // Smooth noise and its gradient: the smoothstep's slope is 6t(1-t).
  auto noise = [&](double s, int salt, double &gx, double &gz) {
    double fx = wx / s, fz = wz / s;
    int i = floor(fx), j = floor(fz);
    double tu = fx - i, tv = fz - j;
    double u = tu * tu * (3 - 2 * tu), v = tv * tv * (3 - 2 * tv);
    auto r = [&](int a, int b) {
      return (positionHash(i + a, j + b, w.seed ^ salt) % 1000) / 1000.;
    };
    double r00 = r(0, 0), r10 = r(1, 0), r01 = r(0, 1), r11 = r(1, 1);
    gx = ((r10 - r00) * (1 - v) + (r11 - r01) * v) * 6 * tu * (1 - tu) / s;
    gz = ((r01 - r00) * (1 - u) + (r11 - r10) * u) * 6 * tv * (1 - tv) / s;
    return lerp(lerp(r00, r10, u), lerp(r01, r11, u), v);
  };
  double ax, az, bx, bz;
  double raw = .72 * noise(640, 0xc17, ax, az) +
               .28 * noise(640 / 3.7, 0xc17 * 7, bx, bz);
  double stretched = (raw - .5) * 1.6 + .5, gx = 0, gz = 0;
  if (stretched > 0 && stretched < 1) // stretch() is flat where it clamps
    gx = 1.6 * (.72 * ax + .28 * bx), gz = 1.6 * (.72 * az + .28 * bz);
  // The fade near spawn, between 180 and 260 m out.
  double r = hypot(x, z), spawn = (260 - r) / 80;
  if (spawn > 0 && spawn < 1)
    gx += .6 / 80 * x / r, gz += .6 / 80 * z / r;
  slope = hypot(gx, gz);
  if (dir) // the uphill direction
    dir[0] = gx, dir[1] = gz;
  return clamp(stretched, 0., 1.) - .6 * clamp(spawn, 0., 1.);
}
static double urbanAt(const World &w, double x, double z) {
  double wx = x + 50 * (smoothNoise(x, z, 61, w.seed ^ 0xc1) - .5),
         wz = z + 50 * (smoothNoise(x, z, 61, w.seed ^ 0xc2) - .5);
  return urbanMap(w, x, z, wx, wz);
}
// Is there a city within about 150 m? Climb the urban map from (x, z) and
// see whether it gets up to city level. (Burnt forests only lie around
// cities, not on rises of the map that never become one.)
static bool cityUphill(const World &w, double x, double z, double edge) {
  for (int step = 0; step < 6; step++) {
    double gx = urbanAt(w, x + 6, z) - urbanAt(w, x - 6, z),
           gz = urbanAt(w, x, z + 6) - urbanAt(w, x, z - 6);
    double len = hypot(gx, gz);
    if (len < 1e-9)
      return false;
    x += 25 * gx / len, z += 25 * gz / len;
    if (urbanAt(w, x, z) > edge)
      return true;
  }
  return false;
}

// Terrain 13's quicker cityUphill: the same climb, steered by the map's
// own slope instead of probing around each step.
static bool cityAhead(const World &w, double x, double z, double edge) {
  for (int step = 0; step < 6; step++) {
    double wx = x + 50 * (smoothNoise(x, z, 61, w.seed ^ 0xc1) - .5),
           wz = z + 50 * (smoothNoise(x, z, 61, w.seed ^ 0xc2) - .5);
    double slope, dir[2];
    if (urbanSlope(w, x, z, wx, wz, slope, dir) > edge)
      return step > 0;
    if (slope < 1e-9)
      return false;
    x += 25 * dir[0] / slope, z += 25 * dir[1] / slope;
  }
  return urbanAt(w, x, z) > edge;
}

static Region climateRegion(const World &w, double x, double z) {
  // Ragged borders: look the climate up at a slightly shifted spot.
  double wx = x + 50 * (smoothNoise(x, z, 61, w.seed ^ 0xc1) - .5),
         wz = z + 50 * (smoothNoise(x, z, 61, w.seed ^ 0xc2) - .5);
  auto map = [&](int salt, double scale) {
    return stretch(.72 * smoothNoise(wx, wz, scale, w.seed ^ salt) +
                   .28 * smoothNoise(wx, wz, scale / 3.7, w.seed ^ salt * 7));
  };
  double heat = map(0x7e1, 340), rain = map(0x3a7, 290),
         rough = map(0x90c, 260);
  // Terrain 10: a fourth map marks where cities once stood.
  double urban = w.cities ? urbanMap(w, x, z, wx, wz) : 0;
  // One side of the world is warmer than the other (the south on seed 73),
  // like moving toward the equator.
  double a = w.seed == 73 ? 1.5708 : (positionHash(8, 17, w.seed) % 628) * .01;
  heat += .14 * clamp((wx * cos(a) + wz * sin(a)) / 700, -1., 1.);
  // Spawn has a mild, damp, flat climate: forest, fading out by ~200 m.
  double f = clamp((hypot(x, z) - 60) / 140, 0., 1.);
  heat = lerp(.5, heat, f), rain = lerp(.55, rain, f),
  rough = lerp(0, rough, f);

  // Pick the biome. `margin` is how far the climate is from the nearest
  // border with another biome; it becomes the blend strength, so the land
  // shapes fade into each other instead of stepping at the border.
  Biome kind;
  double margin;
  if (rough > .8) {
    kind = Biome::Mountain;
    margin = rough - .8;
  } else {
    margin = .8 - rough;
    if (heat < .23) {
      kind = Biome::Snow;
      margin = min(margin, .23 - heat);
    } else if (heat > .66) { // hot: desert where dry, savanna where not
      kind = rain < .45 ? Biome::Desert : Biome::Savanna;
      margin = min({margin, heat - .66, abs(rain - .45)});
    } else {
      margin = min({margin, heat - .23, .66 - heat});
      if (rain > .6) { // very wet: sequoias where cool, marsh where warm
        kind = heat < .46 ? Biome::Sequoia : Biome::Marsh;
        margin = min({margin, rain - .6, abs(heat - .46)});
      } else if (rain < .42) { // dry: open meadow, flowers where warmer
        kind = heat > .52 ? Biome::Wildflowers : Biome::Meadow;
        margin = min({margin, .42 - rain, abs(heat - .52)});
      } else {
        kind = Biome::Forest;
        margin = min({margin, rain - .42, .6 - rain});
      }
    }
  }
  // A city takes over any land but mountains. Everything fades to plain
  // ground at its edge, so the city's flat ground never meets a cliff.
  // Terrain 11: around each city lies a ring of burnt forest, where the
  // war that ruined it was fought: it too fades in from plain ground.
  constexpr double CityEdge = .68, BurntEdge = .57;
  if (urban > CityEdge && kind != Biome::Mountain) {
    kind = Biome::City;
    margin = min(urban - CityEdge, .8 - rough);
  } else if (w.warZones) {
    // Terrain 13: every city is ringed all the way round by burnt forest
    // (mountains included), BurntRing metres wide. How far a place is from
    // the city's edge comes from the urban map: how far it is below city
    // level, divided by how steeply the map climbs (metres = rise / slope).
    // A rise in the map that never reaches city level has no ring, so
    // beyond 25 m a city must be found uphill too.
    constexpr double BurntRing = 110;
    double ring = 0; // metres outside the city (0: a mountain inside it)
    if (urban <= CityEdge) {
      double slope;
      urbanSlope(w, x, z, wx, wz, slope);
      ring = slope > 1e-6 ? (CityEdge - urban) / slope : 1e9;
    }
    if (ring < 25 || (ring < BurntRing && cityAhead(w, x, z, CityEdge))) {
      kind = Biome::Burnt;
      // Burnt land keeps the plain rolling ground (see relief), so its
      // margin does not matter. Its burn fades out across the ring, with
      // a ragged edge.
      double rag = 25 * (smoothNoise(x, z, 37, w.seed ^ 0xb2e) - .5);
      double burn = clamp(1 - (ring + rag) / BurntRing, 0., 1.);
      return {kind, 1, burn};
    }
    // Everything else fades to plain ground over the 40 m outside the
    // ring, to meet the burnt land's plain ground.
    margin = min(margin, .09 * (ring - BurntRing) / 40);
  } else if (w.burnt && urban > BurntEdge && kind != Biome::Mountain &&
             cityUphill(w, x, z, CityEdge)) { // terrain 11 and 12
    kind = Biome::Burnt;
    margin = min({urban - BurntEdge, CityEdge - urban, .8 - rough});
  } else if (w.cities) // fade to plain ground toward a city or burnt land
    margin = min(margin, (w.burnt ? BurntEdge : CityEdge) - urban);
  // Cities blend over a narrower band, so more of each is flat and paved.
  double t = clamp(margin / (kind == Biome::City ? .035 : .09), 0., 1.);
  return {kind, t * t * (3 - 2 * t)};
}
// The region at (x, z) for this world's terrain version.
static Region zoneAt(const World &w, int x, int z) {
  return w.climate ? climateRegion(w, x, z)
                   : region(x, z, w.seed, w.varied, w.groves, w.coasts);
}

double World::scorch(int x, int z) const {
  if (!burnt || biome(x, z) != Biome::Burnt)
    return 0;
  return warZones ? zoneAt(*this, x, z).burn : 1;
}

Biome World::biome(int x, int z) const {
  if (!biomes)
    return Biome::Forest;
  if (coasts) {
    double s = sea(x, z);
    if (s > .5)
      return islandLift(*this, x, z) > .5 ? Biome::Island : Biome::Ocean;
    if (s > .2)
      return Biome::Beach;
  }
  return zoneAt(*this, x, z).kind;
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
    auto zone = zoneAt(*this, x, z);
    auto kind = zone.kind;
    double f = zone.strength;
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
    else if (kind == Biome::Sequoia)
      ground = lerp(ground, 17 + 6 * noise(48) + 2 * noise(12), f);
    else if (kind == Biome::Wildflowers)
      ground = lerp(ground,
                    16 + 3 * noise(24) +
                        8 * pow(sin(.045 * x + .026 * z + noise(30)), 2),
                    f);
    else if (kind == Biome::Meadow)
      ground = lerp(ground, 16 + 6 * noise(72) + 2 * noise(16), f);
    else if (kind == Biome::Marsh) // hummocks just above and below water
      ground = lerp(ground, 14.9 + 1.8 * noise(15) + 1.1 * noise(6), f);
    else if (kind == Biome::Savanna) // wide, almost flat plains
      ground = lerp(ground, 18 + 4 * noise(80) + 1.5 * noise(19), f);
    else if (kind == Biome::City) // levelled for building, long ago
      ground = f >= 1 ? CityLevel : lerp(ground, CityLevel, f);
    // (Burnt forest keeps the plain rolling ground: whether a place is
    // burnt depends on a city being near, which can change from one
    // column to the next, so it must not change the shape of the land.)
  }
  if (rivers) {
    double edge = bank(x + .5, z + .5);
    if (edge < 6) {
      double bed = clamp(16.75 + edge * 1.15, 11., 19.);
      ground = lerp(bed, ground, clamp((edge - 2) / 4., 0., 1.));
    }
  }
  if (coasts) {
    double s = sea(x, z);
    if (s > 0) {
      // Out at sea the ground sinks to a sea floor 6-10 m down, and
      // islands rise from it. Near the shore the land flattens out just
      // above the water: that strip is the beach.
      double floor =
          8 + 3 * noise(27) +
          islandLift(*this, x, z) * (14 + 6 * noise(14) + 2 * noise(5));
      ground = lerp(ground, floor, s * s * (3 - 2 * s));
      // Pull heights toward 16.3 (a walkable surface 17.3 m up, just above
      // the water), fully at 16.3 and fading out by 1.3 m below and 4.7 m
      // above it, so the flattening has no edge.
      double d = ground - (WaterLevel - .7);
      double t = clamp(d < 0 ? -d / 1.3 : d / 4.7, 0., 1.);
      double pull = (1 - t * t * (3 - 2 * t)) * .6 * min(1., s * 4);
      ground -= d * pull;
    }
  }
  return ground;
}
// Exactly level means fully inside a city, untouched by rivers or the sea.
bool World::paved(int x, int z) const {
  return cities && relief(x, z) == CityLevel &&
         zoneAt(*this, x, z).kind == Biome::City;
}
bool World::water(double x, double z) const {
  if (rivers && bank(x, z) < .9)
    return true;
  if (!coasts)
    return false;
  // The walkable ground surface lies about 1 m above relief().
  return relief(floor(x), floor(z)) + 1 < WaterLevel &&
         (sea(x, z) > 0 || biome(floor(x), floor(z)) == Biome::Marsh);
}
bool World::swimming(double x, double y, double z) const {
  return y + .55 < WaterLevel && y > relief(floor(x), floor(z)) - .4 &&
         water(x, z);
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
// columns, trees, stone ruins, cities and burnt forests, then pumps,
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
      // Beaches: sand from the sea floor up to a couple of metres above
      // the water. Marsh pools have muddy soil bottoms instead.
      bool beach = w.coasts && h <= WaterLevel + 1 &&
                   (h < 14 || w.sea(X + x, Z + z) > 0);
      bool mud = zone == Biome::Marsh && h + 1 < WaterLevel;
      int top = Grass;
      if (mud)
        top = Soil;
      else if (desert || beach || (shore && zone != Biome::Snow))
        top = Sand;
      else if (zone == Biome::Mountain && h >= 27)
        top = Rock; // bare rock high in the mountains
      if (zone == Biome::City && w.paved(X + x, Z + z)) {
        auto street = [](int a) {
          return ((a % CityBlock) + CityBlock) % CityBlock < CityStreet;
        };
        top = street(X + x) || street(Z + z) ? Asphalt : Concrete;
      }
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
          block = desert || beach ? Sand : top == Rock ? Rock : Soil;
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
      // Terrain 13: in the outer part of a burnt forest, some pines live
      // on, more of them the less burnt the ground is.
      bool survivor = zone == Biome::Burnt && w.warZones &&
                      positionHash(a, b, w.seed ^ 0x1e5) % 100 >=
                          100 * w.scorch(a, b) / .55;
      if ((zone >= Biome::Savanna && !survivor) ||
          (zone == Biome::Marsh && positionHash(a, b, w.seed ^ 79) % 4) ||
          zone == Biome::Desert || zone == Biome::Sequoia ||
          zone == Biome::Wildflowers ||
          (zone == Biome::Meadow && positionHash(a, b, w.seed ^ 78) % 10))
        continue;
      int h = w.height(a, b);
      if (zone == Biome::Mountain && h >= 29)
        continue;
      if (h < 15 || (w.rivers && w.bank(a, b) < 2) ||
          (w.coasts && h <= WaterLevel + 1 && w.sea(a, b) > 0))
        continue; // not in rivers or on beaches
      // Older worlds: a 5 m trunk under boughs from 3 to 7 m. Newer ones
      // (tallPines): a 7-9 m trunk, boughs from 4 m to 2 m above it,
      // widest low down and tapering to a point.
      int trunk = 5, lowest = 3, top = 7;
      if (w.tallPines) {
        trunk = 7 + positionHash(a, b, w.seed ^ 0x7a11) % 3;
        lowest = 4;
        top = trunk + 2;
      }
      for (int y = lowest; y <= top; y++)
        for (int i = -2; i <= 2; i++)
          for (int j = -2; j <= 2; j++)
            if (abs(i) + abs(j) <= min(2, (top + 1 - y) / 2))
              chunk.set(x + i, h + y, z + j, PineLeaves);
      for (int y = 1; y <= trunk; y++)
        chunk.set(x, h + y, z, Log);
    }
}

// Terrain 7: trees of the warm and wet places, all built from logs and
// leaf blocks.
//  - Palms on beaches and islands: a trunk that leans near the top and a
//    crown of drooping fronds.
//  - Acacias in the savanna: a forked trunk under a wide, flat canopy.
//  - Snags in the marsh: dead trunks with a broken branch or two.
// Canopies reach 3 m from the trunk, so columns that far outside the chunk
// are checked too.
static void warmTrees(const World &w, ChunkBuilder &chunk) {
  if (!w.coasts)
    return;
  int X = chunk.X, Z = chunk.Z;
  for (int z = -4; z < ChunkSize + 4; z++)
    for (int x = -4; x < ChunkSize + 4; x++) {
      int a = X + x, b = Z + z;
      unsigned roll = positionHash(a, b, w.seed ^ 0x7a1);
      auto zone = w.biome(a, b);
      bool palm = zone == Biome::Beach || zone == Biome::Island;
      int odds = palm                     ? (zone == Biome::Island ? 45 : 110)
                 : zone == Biome::Savanna ? 240
                 : zone == Biome::Marsh   ? 90
                                          : 0;
      if (!odds || roll % odds)
        continue;
      if (palm && w.fortified(a, b))
        continue; // shelled away (fortifiedBeach leaves the stumps)
      int h = w.height(a, b);
      if (w.water(a + .5, b + .5) || (w.rivers && w.bank(a, b) < 2))
        continue;
      roll /= odds;
      // A unit step in one of four directions, for leaning and branches.
      int di[] = {1, 0, -1, 0}, dj[] = {0, 1, 0, -1};
      if (palm) {
        int tall = 5 + roll % 3, lean = roll / 3 % 4;
        int tx = x, tz = z; // where the trunk ends up
        for (int y = 1; y <= tall; y++) {
          if (y == tall - 1) // the lean: the top two logs step sideways
            tx += di[lean], tz += dj[lean];
          chunk.set(tx, h + y, tz, Log);
        }
        int top = h + tall + 1;
        chunk.set(tx, top, tz, SequoiaLeaves);
        for (int i = -1; i <= 1; i++)
          for (int j = -1; j <= 1; j++) {
            if (!i && !j)
              continue;
            int reach = i && j ? 2 : 3; // diagonal fronds are shorter
            for (int step = 1; step <= reach; step++)
              chunk.set(tx + i * step, top - (step == reach), tz + j * step,
                        SequoiaLeaves);
          }
      } else if (zone == Biome::Savanna) {
        int tall = 3 + roll % 2, top = h + tall;
        for (int y = 1; y <= tall; y++)
          chunk.set(x, h + y, z, Log);
        // Two branches fork up and out from the trunk.
        int fork = roll / 2 % 4, o = (fork + 2) % 4;
        chunk.set(x + di[fork], top + 1, z + dj[fork], Log);
        chunk.set(x + di[o], top + 1, z + dj[o], Log);
        // The canopy: a wide flat oval, with a smaller layer on top.
        double rx = 2.6 + (roll / 8 % 3) * .3, rz = 3.4 - (roll / 8 % 3) * .3;
        for (int i = -3; i <= 3; i++)
          for (int j = -3; j <= 3; j++) {
            double r = hypot(i / rx, j / rz);
            if (r <= 1)
              chunk.set(x + i, top + 2, z + j, SequoiaLeaves);
            if (r <= .5)
              chunk.set(x + i, top + 3, z + j, SequoiaLeaves);
          }
      } else { // marsh snag
        int tall = 3 + roll % 4;
        for (int y = 1; y <= tall; y++)
          chunk.set(x, h + y, z, Log);
        for (int n = 0; n < 1 + int(roll / 4 % 2); n++) {
          int side = (roll / 8 + n * 2) % 4, y = h + tall - 1 - n;
          chunk.set(x + di[side], y, z + dj[side], Log);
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

// Where the ruin of grid cell (gx, gz) stands, if it has one.
static bool ruinSite(const World &w, int gx, int gz, int &cx, int &cz,
                     unsigned &roll) {
  roll = positionHash(gx, gz, w.seed ^ 0x7a11);
  if (roll % 100 >= 55)
    return false; // an empty cell
  cx = gx * RuinGrid + 16 + int(roll / 100 % (RuinGrid - 32));
  cz = gz * RuinGrid + 16 + int(roll / 9973 % (RuinGrid - 32));
  if ((w.groves && w.biome(cx, cz) == Biome::Sequoia) ||
      w.biome(cx, cz) == Biome::City)
    return false;
  // Keep spawn, rivers and coasts clear.
  return !(hypot(cx, cz) < 30 || (w.rivers && w.bank(cx, cz) < 6) ||
           (w.coasts && w.sea(cx, cz) > 0));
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
      unsigned roll;
      int cx, cz;
      if (!ruinSite(w, gx, gz, cx, cz, roll))
        continue;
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

// Terrain 6. Each feature is reconstructed from its world-space anchor by
// every chunk it touches. Never call World::get while generating a chunk.
static bool groveSite(const World &w, int x, int z, double clearance) {
  return w.biome(x, z) == Biome::Sequoia &&
         (!w.rivers || w.bank(x + .5, z + .5) > clearance);
}

// One sanctuary per dry 80 m cell. Keep the northwest landmark on dry
// ground even on seeds where the river winds across the cell centre.
static Cell sanctuary(const World &w, int i, int j) {
  int x = i * 80, z = j * 80;
  if (w.biome(x, z) != Biome::Sequoia)
    return noPin;
  for (int shift : {0, -26, 26}) {
    int a = x + shift;
    if (!groveSite(w, a, z, 15))
      continue;
    return {a, w.height(a, z), z};
  }
  return noPin;
}

static void lostCourt(RuinBuilder &b, Cell site) {
  auto [cx, base, cz] = site;
  // Open courtyard with a broken tiled floor and sunken foundations.
  for (int x = -7; x <= 7; x++)
    for (int z = -6; z <= 6; z++) {
      int X = cx + x, Z = cz + z;
      int h = b.w.height(X, Z);
      unsigned roll = positionHash(X, Z, b.salt);
      for (int y = base + 1; y <= max(h, base + 10); y++)
        b.set(X, y, Z, Air);
      for (int y = min(h, base); y < base; y++)
        b.set(X, y, Z, Cobble);
      b.set(X, base, Z,
            roll % 5 == 0   ? Grass
            : roll % 3 == 0 ? Cobble
                            : StoneBrick);
      if (abs(x) == 7 || z == -6) {
        int height = b.standing(X, Z, 5, 4);
        if (z == -6 && abs(x) < 2)
          height = 0;
        for (int y = 1; y <= height; y++)
          b.set(X, base + y, Z,
                y == height || roll % 4 == 0 ? MossStone : StoneBrick);
      }
    }
  // Two stepped arches, aligned so the trail continues through both.
  for (int z : {4, -3}) {
    for (int x = -4; x <= 4; x++) {
      int bottom = abs(x) >= 3 ? 1 : abs(x) == 2 ? 5 : abs(x) == 1 ? 6 : 7;
      int top = (abs(x) <= 1 ? 8 : 7);
      for (int y = bottom; y <= top; y++)
        for (int d = 0; d < 2; d++) {
          int block =
              y == top || y == bottom + 1 || y == 4 ? MossStone : StoneBrick;
          b.set(cx + x, base + y, cz + z + d, block);
        }
    }
    for (int side : {-1, 1})
      for (int y : {1, 4, 7})
        for (int dx = 2; dx <= 5; dx++)
          b.set(cx + side * dx, base + y, cz + z + 2,
                y == 1 ? Cobble : MossStone);
  }
  for (int side : {-1, 1})
    for (int z : {-4, 0, 4}) {
      int h = b.standing(cx + side * 6, cz + z, 7, 4);
      for (int y = 1; y <= h; y++)
        b.set(cx + side * 6, base + y, cz + z, y == h ? MossStone : Cobble);
    }
}

static void giantTree(const World &w, ChunkBuilder &chunk, int x, int z,
                      unsigned seed) {
  int ground = w.height(x, z);
  int height = min(29 + int(seed % 11), WorldHeight - ground - 2);
  if (height < 21)
    return;
  auto put = [&](int dx, int y, int dz, int block) {
    int X = x + dx - chunk.X, Z = z + dz - chunk.Z;
    if (X < 0 || X >= ChunkSize || Z < 0 || Z >= ChunkSize || y < 1 ||
        y >= WorldHeight)
      return;
    auto &cell = chunk.c[(y * ChunkSize + Z) * ChunkSize + X];
    if (!cell || isLeaves(cell))
      cell = block;
  };
  // Buttressed roots taper into a four-to-six metre bole. Stop each
  // column at its own ground height so the tree hugs slopes.
  double radius = 1.85 + (seed / 11 % 9) * .09;
  for (int dx = -4; dx <= 4; dx++)
    for (int dz = -4; dz <= 4; dz++) {
      double r = hypot(dx, dz);
      double rib = .5 + .5 * cos(7 * atan2(double(dz), double(dx)) + seed % 13);
      if (r > radius + 1.9 * rib)
        continue;
      int floorY = w.height(x + dx, z + dz);
      for (int y = floorY + 1; y < ground + height - 2; y++) {
        double t = max(0, y - ground - 1);
        double trunk =
            radius * (1 - .66 * t / height) + 1.9 * rib * max(0., 1 - t / 6.);
        if (r > trunk)
          break;
        put(dx, y, dz, Redwood);
      }
    }
  // Staggered fans of branches with overlapping sprays of needles.
  auto spray = [&](int X, int Y, int Z, double width) {
    if (x + X + 3 < chunk.X || x + X - 3 >= chunk.X + ChunkSize ||
        z + Z + 3 < chunk.Z || z + Z - 3 >= chunk.Z + ChunkSize)
      return;
    for (int dx = -3; dx <= 3; dx++)
      for (int dz = -3; dz <= 3; dz++)
        for (int dy = -1; dy <= 2; dy++) {
          double edge = (mix3(x + X + dx, Y + dy, z + Z + dz, seed) % 10) * .18;
          if (dx * dx + dz * dz + dy * dy * 1.55 <= width * width - edge)
            put(X + dx, Y + dy, Z + dz, SequoiaLeaves);
        }
  };
  for (int n = 0; n < 27; n++) {
    double a = seed % 17 + n * 2.39996;
    int y = ground + height - 4 - n * height / 63;
    int reach = 2 + min(3, n / 5) + int((seed >> (n % 24)) & 1);
    for (int step = 1; step <= reach; step++) {
      int dx = round(cos(a) * step), dz = round(sin(a) * step);
      int rise = step * 2 / reach;
      put(dx, y + rise, dz, Redwood);
      if (step >= reach - 1)
        spray(dx, y + rise + 1, dz, 2.1 + (n % 3) * .32);
    }
  }
  spray(0, ground + height - 1, 0, 2.45);
}

static void sequoiaGrove(const World &w, ChunkBuilder &chunk) {
  // Cache nearby courts for spacing. The largest shifted footprint is
  // 26 + 7 m from its grid point, plus the reach of nearby trees.
  vector<Cell> sites;
  for (int i = floor((chunk.X - 48.) / 80);
       i <= floor((chunk.X + ChunkSize + 48.) / 80); i++)
    for (int j = floor((chunk.Z - 48.) / 80);
         j <= floor((chunk.Z + ChunkSize + 48.) / 80); j++) {
      auto site = sanctuary(w, i, j);
      if (site != noPin)
        sites.push_back(site);
    }
  auto nearCourt = [&](int x, int z, int margin) {
    for (auto p : sites)
      if (abs(p[0] - x) <= margin && abs(p[2] - z) <= margin)
        return true;
    return false;
  };
  // Jitter one giant per grid square. A canopy reaches at most 9 m.
  for (int i = chunk.X / ChunkSize - 1; i <= chunk.X / ChunkSize + 1; i++)
    for (int j = chunk.Z / ChunkSize - 1; j <= chunk.Z / ChunkSize + 1; j++) {
      unsigned h = positionHash(i, j, w.seed ^ 0x7e31);
      int x = i * 16 + 4 + int(h % 9), z = j * 16 + 4 + int(h / 9 % 9);
      if (groveSite(w, x, z, 6) && !nearCourt(x, z, 11))
        giantTree(w, chunk, x, z, h);
    }
  // Lopsided outcrops. Rock uses the smooth terrain mesh and can be mined.
  for (int i = floor((chunk.X - 5.) / 11);
       i <= floor((chunk.X + ChunkSize + 5.) / 11); i++)
    for (int j = floor((chunk.Z - 5.) / 11);
         j <= floor((chunk.Z + ChunkSize + 5.) / 11); j++) {
      unsigned h = positionHash(i, j, w.seed ^ 0x6b45);
      int x = i * 11 + int(h % 10), z = j * 11 + int(h / 13 % 10);
      if (h % 3 == 0 || !groveSite(w, x, z, 4) || nearCourt(x, z, 10))
        continue;
      int base = w.height(x, z);
      double r = 1.4 + (h / 101 % 15) * .13;
      for (int dx = -4; dx <= 4; dx++)
        for (int dz = -4; dz <= 4; dz++) {
          int X = x + dx - chunk.X, Z = z + dz - chunk.Z;
          if (X < 0 || X >= ChunkSize || Z < 0 || Z >= ChunkSize)
            continue;
          int floorY = w.height(x + dx, z + dz);
          for (int y = floorY; y <= base + 4 && y < WorldHeight; y++) {
            double dy = (y - base - .6) * 1.18;
            if (dx * dx + dz * dz * .82 + dy * dy >
                r * r + (mix3(x + dx, y, z + dz, h) % 11) * .13)
              continue;
            auto &cell = chunk.c[(y * ChunkSize + Z) * ChunkSize + X];
            if (cell == Grass || cell == Air)
              cell = Rock;
          }
        }
    }
  for (auto site : sites) {
    if (abs(site[0] - chunk.X - 8) > 16 || abs(site[2] - chunk.Z - 8) > 16)
      continue;
    RuinBuilder b{chunk, w, positionHash(site[0], site[2], w.seed)};
    lostCourt(b, site);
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
          bool wooded = zone == Biome::Forest || zone == Biome::Snow ||
                        zone == Biome::Sequoia;
          if (litter % (wooded ? 45 : 140) == 0)
            chunk.set(x, h + 1, z, Sticks);
          else if (litter % (zone == Biome::Mountain ? 40 : 90) == 1)
            chunk.set(x, h + 1, z, Stones);
        }
      }
    }
}

// --- Ruined cities (terrain version 10)
// --------------------------------------- The city is a grid: every CityBlock
// metres a street CityStreet wide runs each way, and the square between is a
// lot. Each lot holds what is left of one building, picked by a hash of the
// lot's grid position:
//   towers      22-45 m skyscrapers, sheared off and notched by shells
//   mid-rises   8-15 m blocks, just as battered
//   rubble      a building that came down: a heap of cobble
//   plaza       an open square with a shell crater
// Walls are concrete with rows of window openings; floors every 4 m, with
// holes. Cobble litters the streets everywhere.
//
// Like everything in worldgen, each block is worked out from its column's
// position alone, so a building is "drawn" the same by every chunk it
// crosses.
namespace {
enum class Lot { Tower, MidRise, Rubble, Plaza };
struct Building {
  Lot kind;
  int lo, hi;       // the footprint, in lot-local cells (both axes)
  int height;       // full height before the damage
  double sx, sz;    // the direction the top was sheared away toward
  Point blast[3];   // centres of shell holes (world x, y, z)
  double radius[3]; // ...and their sizes
};
int cityMod(int a) { return ((a % CityBlock) + CityBlock) % CityBlock; }
int lotOf(int a) { return (int)std::floor(double(a) / CityBlock); }
constexpr int Base = int(CityLevel) + 1; // first cell above the paving
Building building(const World &w, int i, int j) {
  unsigned roll = positionHash(i, j, w.seed ^ 0xc17);
  Building b{};
  int r = roll % 10;
  b.kind = r < 5   ? Lot::Tower
           : r < 7 ? Lot::MidRise
           : r < 9 ? Lot::Rubble
                   : Lot::Plaza;
  int inset = 1 + roll / 10 % 3;
  b.lo = CityStreet + inset;
  b.hi = CityBlock - 1 - inset;
  b.height = b.kind == Lot::Tower ? 22 + roll / 30 % 24 : 8 + roll / 30 % 8;
  b.height = min(b.height, WorldHeight - Base - 2);
  double a = (roll / 7 % 628) * .01;
  b.sx = cos(a), b.sz = sin(a);
  int x0 = i * CityBlock, z0 = j * CityBlock;
  for (int k = 0; k < 3; k++) {
    unsigned h = positionHash(i * 7 + k, j * 13 - k, w.seed ^ 0xb1a);
    bool side = h % 2;
    int along = b.lo + int(h / 2 % (b.hi - b.lo + 1));
    int edge = h / 7 % 2 ? b.lo : b.hi;
    b.blast[k] = {double(x0 + (side ? along : edge)),
                  double(Base + 3 + int(h / 13 % max(1, b.height - 4))),
                  double(z0 + (side ? edge : along))};
    b.radius[k] = 2.5 + (h / 101 % 30) / 10.;
  }
  return b;
}
// Is the whole lot inside the city? Buildings only stand on full lots.
bool fullLot(const World &w, int i, int j) {
  int x0 = i * CityBlock, z0 = j * CityBlock;
  for (int dx : {CityStreet, CityBlock / 2, CityBlock - 1})
    for (int dz : {CityStreet, CityBlock / 2, CityBlock - 1})
      if (!w.paved(x0 + dx, z0 + dz))
        return false;
  return true;
}
} // namespace

// Where a city's abandoned tanks stand: one on the street beside about one
// lot in four, nose along the street. (Also used by the tank code, so the
// rubble generator can keep the spot clear.)
bool World::parkedTankAt(int i, int j, Point &at, double &yaw) const {
  unsigned roll = positionHash(i, j, seed ^ 0x7a2c);
  if (roll % 4 || !fullLot(*this, i, j))
    return false;
  bool westStreet = roll / 4 % 2;
  double along = CityStreet + 4 + roll / 8 % (CityBlock - CityStreet - 8);
  at = {i * CityBlock + (westStreet ? CityStreet / 2. : along), double(Base),
        j * CityBlock + (westStreet ? along : CityStreet / 2.)};
  yaw = westStreet ? (roll / 64 % 2 ? 0 : 3.14159265)
                   : (roll / 64 % 2 ? 1.5707963 : -1.5707963);
  return true;
}

// --- Burnt forests (terrain version 11) -------------------------------------
// The ring of land around each ruined city where its war was fought: the
// trees burnt to black snags, the ground cratered by shells, and old front
// lines winding through it.
//
// A front line is a zig-zag trench (dug 2 m deep, with duckboards on the
// floor) with a sandbag parapet on the side facing the enemy. In front of
// it lies no-man's land: a belt of barbed wire, then a row of steel tank
// traps. Here and there a concrete pillbox is dug into the line.
//
// The trench lines follow the contours of a noise map (the places where it
// equals one of three levels), so they wind naturally across the land.
// Dividing a column's distance from a level by the map's slope turns it
// into metres, so each band (trench, parapet, wire, traps) has the same
// width everywhere.
namespace {
struct FrontLine {
  double metres = 1e9;   // signed distance from the trench's centre line
  double straight = 1e9; // ...before the zig-zag
  double along = 0;      // position along the line
};
FrontLine frontLine(const World &w, int a, int b) {
  auto n = [&](double x, double z) {
    return .7 * smoothNoise(x, z, 130, w.seed ^ 0xf20) +
           .3 * smoothNoise(x, z, 47, w.seed ^ 0xf21);
  };
  double here = n(a + .5, b + .5);
  double gx = (n(a + 2.5, b + .5) - n(a - 1.5, b + .5)) / 4,
         gz = (n(a + .5, b + 2.5) - n(a + .5, b - 1.5)) / 4;
  double slope = hypot(gx, gz);
  FrontLine f;
  if (slope < 1. / 900) // too flat to say where the line runs
    return f;
  for (double level : {.38, .5, .62}) {
    double d = (here - level) / slope;
    if (abs(d) < abs(f.metres))
      f.metres = d;
  }
  // Fire bays: the trench steps from side to side every 6 m, so a shell
  // or an attacker in it can't sweep along its whole length.
  f.along = (-a * gz + b * gx) / slope;
  double saw = abs(fmod(abs(f.along) / 6, 2.) - 1) * 2 - 1; // -1..1
  f.straight = f.metres;
  f.metres += 1.5 * saw;
  return f;
}
// Shell craters: one in about three 11 m cells. How deep the crater at
// (a, b) is, or 0 outside any.
double craterDepth(const World &w, int a, int b) {
  double deepest = 0;
  for (int gi = int(floor((a - 6) / 11.)); gi <= int(floor((a + 6) / 11.));
       gi++)
    for (int gj = int(floor((b - 6) / 11.)); gj <= int(floor((b + 6) / 11.));
         gj++) {
      unsigned r = positionHash(gi, gj, w.seed ^ 0xc4a7);
      if (r % 3)
        continue;
      double cx = gi * 11 + 2.5 + r / 3 % 6, cz = gj * 11 + 2.5 + r / 18 % 6;
      double radius = 2 + (r / 108 % 6) * .5;
      double d = hypot(a + .5 - cx, b + .5 - cz) / radius;
      // Terrain 13: fewer craters toward the outside of the burnt forest
      // (and on beaches, which are not burnt, a third of them).
      if (d < 1 && w.warZones &&
          r / 1000 % 100 >= 30 + 70 * w.scorch(int(cx), int(cz)))
        continue;
      if (d < 1)
        deepest = max(deepest, (1 + radius * .35) * (1 - d * d));
    }
  return deepest;
}
bool nearRuin(const World &w, int a, int b, double clear) {
  for (int gx = int(floor((a - 30.) / RuinGrid));
       gx <= int(floor((a + 30.) / RuinGrid)); gx++)
    for (int gz = int(floor((b - 30.) / RuinGrid));
         gz <= int(floor((b + 30.) / RuinGrid)); gz++) {
      int cx, cz;
      unsigned roll;
      if (ruinSite(w, gx, gz, cx, cz, roll) && hypot(a - cx, b - cz) < clear)
        return true;
    }
  return false;
}
// Burnt land away from water, ruins and the cities' paving.
bool battlefield(const World &w, int a, int b) {
  return w.biome(a, b) == Biome::Burnt && !w.water(a + .5, b + .5) &&
         !(w.rivers && w.bank(a + .5, b + .5) < 3) &&
         !(w.coasts && w.sea(a, b) > 0) && !nearRuin(w, a, b, 15);
}
} // namespace

static void burntForest(const World &w, ChunkBuilder &chunk) {
  if (!w.burnt)
    return;
  int X = chunk.X, Z = chunk.Z;
  for (int z = 0; z < ChunkSize; z++)
    for (int x = 0; x < ChunkSize; x++) {
      int a = X + x, b = Z + z;
      if (!battlefield(w, a, b))
        continue;
      int h = w.height(a, b);
      unsigned cell = positionHash(a, b, w.seed ^ 0xb47);
      FrontLine line = frontLine(w, a, b);
      double d = line.metres;
      // Terrain 13: the front lines run through the inner, worst-burnt part
      // of the ring only; further out the forest is just scarred.
      if (w.warZones && w.scorch(a, b) < .4)
        d = 1e9;
      // Pillboxes: in one 40 m stretch of line in three, a squat concrete
      // box dug in a metre, with a firing slit facing no-man's land and a
      // doorway at the back.
      double s = d < 1e8 ? line.straight : 1e9;
      double phase = fmod(fmod(line.along, 40.) + 40, 40.) - 20; // -20..20
      if (abs(phase) <= 3 && s > -2.5 && s < 3.5 &&
          positionHash(int(floor(line.along / 40)), 7, w.seed ^ 0x9b0) % 3 ==
              0) {
        bool inside = abs(phase) < 2 && s > -1.5 && s < 2.5;
        bool slit = s >= 2.5 && abs(phase) < 1.5;
        bool door = s <= -1.5 && abs(phase) < 1;
        for (int y = h; y <= h + 2; y++)
          chunk.set(x, y, z, Air);
        chunk.set(x, h - 1, z, Concrete); // the floor
        if (!inside && !door) {
          chunk.set(x, h, z, Concrete);
          chunk.set(x, h + 1, z, slit ? Air : Concrete);
        }
        chunk.set(x, h + 2, z, Concrete); // the roof
        continue;
      }
      if (abs(d) < 1.1) { // the trench, with duckboards on the floor
        for (int y = h - 1; y <= h + 1; y++)
          chunk.set(x, y, z, Air);
        if (cell % 10 < 7)
          chunk.set(x, h - 2, z, Plank);
        continue;
      }
      if (d >= 1.1 && d < 2.3) { // the parapet
        chunk.set(x, h + 1, z, Sandbag);
        if (cell % 3 == 0)
          chunk.set(x, h + 2, z, Sandbag);
        continue;
      }
      // Craters, everywhere but in the line itself.
      if (double dig = craterDepth(w, a, b); dig > .5) {
        for (int y = h; y > h - int(round(dig)); y--)
          chunk.set(x, y, z, Air);
        continue;
      }
      if (d >= 6 && d < 7.3 && cell % 6) // the wire belt, with gaps
        chunk.set(x, h + 1, z, BarbedWire);
      else if (d >= 11 && d < 12.2 && cell % 3 == 0) // tank traps
        chunk.set(x, h + 1, z, TankTrap);
      else if (d > 2.3 && d < 30 && cell % 70 == 0) // stray wire
        chunk.set(x, h + 1, z, BarbedWire);
      else if (cell % 29 == 0) // charcoal: sticks to pick up
        chunk.set(x, h + 1, z, Sticks);
    }
  // Burnt trees: black snags of every height, from stumps to bare trunks.
  // (Log blocks are drawn as upright trunks, so no branches or fallen
  // logs: they would look like floating stumps.)
  for (int z = 0; z < ChunkSize; z++)
    for (int x = 0; x < ChunkSize; x++) {
      int a = X + x, b = Z + z;
      unsigned roll = positionHash(a, b, w.seed ^ 0x5a6);
      if (roll % 34 || !battlefield(w, a, b) ||
          abs(frontLine(w, a, b).metres) < 4 || craterDepth(w, a, b) > 0)
        continue;
      roll /= 34;
      // Terrain 13: fewer snags toward the edge, where pines live on.
      if (w.warZones && roll / 7 % 100 >= 25 + 75 * w.scorch(a, b))
        continue;
      int h = w.height(a, b);
      int tall = roll % 4 == 0 ? 1 : 2 + roll / 4 % 7; // a stump, or a snag
      for (int y = 1; y <= tall; y++)
        chunk.set(x, h + y, z, CharredLog);
    }
}

// Downed rigid airships. A site and all its debris fit inside one 128 m
// square, so adjacent chunks can reconstruct it without loading neighbours.
static constexpr int WreckGrid = 128;
bool World::wreckRunsNorth(int x, int z) const {
  return positionHash(x, z, seed ^ 0x24b) & 1;
}

Cell World::wreckSite(int i, int j) const {
  if (!wrecks || !burnt)
    return noPin;
  unsigned roll = positionHash(i, j, seed ^ 0xd81);
  if (roll % 3)
    return noPin;
  for (int trial = 0; trial < 5; trial++) {
    unsigned r = positionHash(i, j, seed ^ (0x3a0 + trial));
    int x = i * WreckGrid + 24 + int(r % 80),
        z = j * WreckGrid + 24 + int(r / 80 % 80);
    if (!battlefield(*this, x, z) || nearRuin(*this, x, z, 29))
      continue;
    int base = height(x, z);
    bool swapAxes = wreckRunsNorth(x, z), ok = true;
    for (int u : {-12, -6, 0, 6, 12})
      for (int v : {-4, 0, 4}) {
        int a = x + (swapAxes ? v : u), b = z + (swapAxes ? u : v);
        if (!battlefield(*this, a, b) || abs(height(a, b) - base) > 3 ||
            abs(frontLine(*this, a, b).metres) < 4)
          ok = false;
      }
    if (ok)
      return {x, base, z};
  }
  return noPin;
}

static void airshipWreck(const World &w, ChunkBuilder &chunk) {
  auto [cx, base, cz] = w.wreckSite(int(floor(double(chunk.X) / WreckGrid)),
                                    int(floor(double(chunk.Z) / WreckGrid)));
  if (base < 0 || abs(chunk.X + 8 - cx) > 30 || abs(chunk.Z + 8 - cz) > 30)
    return;
  bool swapAxes = w.wreckRunsNorth(cx, cz);
  for (int x = 0; x < ChunkSize; x++)
    for (int z = 0; z < ChunkSize; z++) {
      int a = chunk.X + x, b = chunk.Z + z, u = a - cx, v = b - cz;
      if (swapAxes)
        swap(u, v);
      if (abs(u) > 21 || abs(v) > 13 || !battlefield(w, a, b) ||
          abs(frontLine(w, a, b).metres) < 3)
        continue;
      int h = w.height(a, b);
      unsigned r = positionHash(a, b, w.seed ^ 0x21f);
      auto put = [&](int y, int block) { chunk.set(x, y, z, block); };
      // Loose fragments trail out from the furrow, clear of the trenches.
      if (abs(u) > 13 || v < -4 || v > 8) {
        if (h + 1 < WorldHeight && r % 16 == 0 && craterDepth(w, a, b) < .5 &&
            !chunk.c[((h + 1) * ChunkSize + z) * ChunkSize + x])
          put(h + 1, r / 16 % 6 == 0 ? Hull : r / 16 % 6 == 1 ? Plank : Scrap);
        continue;
      }
      // Clear snags and carve the shallow impact scar.
      for (int y = h + 1; y <= h + 9; y++)
        put(y, Air);
      if (v > 4) {
        if (craterDepth(w, a, b) > .5)
          put(h, Soil);
        // Splintered wooden gondola and the remains of its propeller.
        if (u >= -7 && u <= 0 && v <= 7) {
          put(h + 1, Plank);
          if ((v == 5 || v == 7 || u == -7) && r % 4)
            put(h + 2, u % 3 ? Timber : Hull);
        } else if (u >= 4 && u <= 8 && v == 6) {
          int hub = w.height(cx + 6, cz + 6) + 3;
          if (u == 6) {
            for (int y = h + 1; y < hub; y++)
              put(y, Grating);
            put(hub, Hull);
          } else {
            put(hub + u - 6, Timber);
            put(hub + u - 6 + (u < 6 ? 1 : -1), Timber);
          }
        } else if (r % 6 == 0)
          put(h + 1, Scrap);
        continue;
      }
      // The nose is buried. The aft section has snapped off.
      int side = v;
      int radius = abs(u) > 11 ? 2 : abs(u) > 9 ? 3 : 4;
      int floorY = base + (u < -6 ? -1 : 0);
      int center = floorY + radius;
      for (int y = min(h, floorY); y <= max(h, floorY); y++)
        put(y, y > floorY ? Air : r % 3 ? Soil : Rock);
      if (u == 3 || u == 4 || abs(side) > radius) {
        if (r % 5 == 0)
          put(floorY + 1, Scrap);
        continue;
      }
      bool rib = (u + 14) % 4 == 0 || u == 5 || u == 13;
      for (int dy = -radius; dy <= radius; dy++) {
        int d = side * side + dy * dy;
        if (d < (radius - .72) * (radius - .72) ||
            d > (radius + .65) * (radius + .65))
          continue;
        // Stripped fabric exposes the transverse hoops and long stringers.
        if (rib || dy == 0 || (side == 0 && dy < 0))
          put(center + dy, Hull);
        else if (u < -4 || u >= 8 || dy < 0 || (side < 0 && u < 1))
          put(center + dy, u == -8 || u == 11 ? RedCanvas : CanvasSkin);
      }
      if (side == 0 && u >= 8) { // tall, stepped rudder
        for (int y = center + radius; y <= base + 9 + (u - 8) / 2; y++)
          put(y, u == 12 || y == base + 9 + (u - 8) / 2 ? Hull
                 : u == 11                              ? RedCanvas
                                                        : CanvasSkin);
      }
      if (!side)
        put(floorY + 1, Grating);
      if (abs(u) == 13 && side * side < radius * radius)
        for (int dy = -1; dy <= 1; dy++)
          put(center + dy, u < 0 ? CanvasSkin : Grating);
    }
}

static void ruinedCity(const World &w, ChunkBuilder &chunk) {
  if (!w.cities)
    return;
  int X = chunk.X, Z = chunk.Z;
  // Tank spots near this chunk, kept clear of rubble.
  vector<Point> tanks;
  for (int i = lotOf(X) - 1; i <= lotOf(X + ChunkSize) + 1; i++)
    for (int j = lotOf(Z) - 1; j <= lotOf(Z + ChunkSize) + 1; j++) {
      Point at;
      double yaw;
      if (w.parkedTankAt(i, j, at, yaw))
        tanks.push_back(at);
    }
  map<pair<int, int>, optional<Building>> lots; // worked out once per lot
  for (int z = 0; z < ChunkSize; z++)
    for (int x = 0; x < ChunkSize; x++) {
      int a = X + x, b = Z + z;
      if (!w.paved(a, b))
        continue;
      int u = cityMod(a), v = cityMod(b), i = lotOf(a), j = lotOf(b);
      auto [it, fresh] = lots.try_emplace({i, j});
      if (fresh && fullLot(w, i, j))
        it->second = building(w, i, j);
      auto &lot = it->second;
      unsigned cell = positionHash(a, b, w.seed ^ 0x5e7);
      bool street = u < CityStreet || v < CityStreet;
      bool nearTank = false;
      for (auto &t : tanks)
        nearTank |= abs(t[0] - a - .5) < 3.5 && abs(t[2] - b - .5) < 3.5;
      // Rubble everywhere: one or two cobbles high, heaped along the edges
      // of the streets, thinner down the middle where traffic once ran;
      // sometimes a fallen slab of concrete.
      if (!nearTank) {
        int mid = min(abs(2 * u - CityStreet + 1), abs(2 * v - CityStreet + 1));
        bool lane = street && mid < CityStreet - 2;
        int roll = cell % 100;
        int pile = lane ? roll < 6 : roll < 8 ? 2 : roll < 30 ? 1 : 0;
        if (lot && lot->kind != Lot::Plaza && !street &&
            (u < lot->lo || u > lot->hi || v < lot->lo || v > lot->hi))
          pile += cell / 100 % 3 == 0; // the pavement under a building
        for (int y = 0; y < pile; y++)
          chunk.set(x, Base + y, z, cell / 1000 % 7 ? Cobble : Concrete);
      }
      if (street || !lot)
        continue;
      auto &bd = *lot;
      double cu = (bd.lo + bd.hi) / 2.;
      if (bd.kind == Lot::Plaza) {
        // A crater: the paving and the ground under it blown away.
        double d = hypot(u - cu, v - cu);
        if (d < 5)
          for (int y = Base - 1 - int(3 - d * .6); y < Base; y++)
            chunk.set(x, y, z, Air);
        else if (d < 6.5)
          chunk.set(x, Base, z, Cobble);
        continue;
      }
      if (bd.kind == Lot::Rubble) {
        double d = max(abs(u - cu), abs(v - cu));
        int top = int(7 - d * .7 + (cell % 3));
        for (int y = 0; y < top; y++)
          chunk.set(x, Base + y, z,
                    positionHash(a + y, b, w.seed) % 5 ? Cobble : Concrete);
        continue;
      }
      if (u < bd.lo || u > bd.hi || v < bd.lo || v > bd.hi)
        continue;
      bool wallU = u == bd.lo || u == bd.hi, wallV = v == bd.lo || v == bd.hi;
      bool wall = wallU || wallV, corner = wallU && wallV;
      // The broken top: highest on one side, sheared away toward (sx, sz),
      // and ragged. Each bay of wall (a pillar and the two window columns
      // after it) breaks off at one height, so no lintel is left floating.
      int along = wallU ? v : u; // position along this wall
      int bay = along - along % 3 + 1;
      double bu = wallU ? u : bay, bv = wallU ? bay : v;
      double lean = ((bu - cu) * bd.sx + (bv - cu) * bd.sz) / (bd.hi - bd.lo);
      unsigned rag =
          positionHash(wallU ? a : X + x - along + bay,
                       wallU ? Z + z - along + bay : b, w.seed ^ 0x5e8);
      int top = Base + int(bd.height * (1 - .55 * clamp(lean + .5, 0., 1.))) -
                int(rag % 4);
      if (corner)
        top += 2; // the steel-cored corners stand tallest
      for (int y = Base; y < min(top, WorldHeight - 1); y++) {
        int floorY = (y - Base) % 4;
        // Shell damage bites down from the top: a rounded notch, wider
        // higher up, so no piece of wall is left hanging in the air.
        bool holed = false;
        for (int k = 0; k < 3; k++) {
          double below = max(0., bd.blast[k][1] - y);
          holed |= hypot(a - bd.blast[k][0], b - bd.blast[k][2], below) <
                   bd.radius[k];
        }
        if (holed)
          continue;
        int block = Air;
        if (wall) {
          block = Concrete;
          // Window openings: two rows on each floor, two cells in three,
          // the glass long gone (a few patched with concrete). Never a
          // Window block: that is a machine, and machines need state in
          // World::machines that worldgen does not make.
          if (!corner && (floorY == 1 || floorY == 2) && along % 3) {
            unsigned glass = positionHash(a * 3 + y, b, w.seed ^ 0x91);
            block = glass % 10 < 8 ? Air : Concrete;
          }
        } else if (floorY == 0 && y > Base && y < top - 3 &&
                   positionHash(a / 2 + y * 31, b / 2, w.seed ^ 0xf1) % 5)
          block = Concrete; // a floor, with holes in it (2 m patches)
        if (block)
          chunk.set(x, y, z, block);
      }
      // What fell from the top lies inside, on the ground floor.
      if (!wall && cell % 6 == 0)
        chunk.set(x, Base, z, Cobble);
    }
}

// --- Fortified beaches (terrain version 13) ---------------------------------
// Where a beach meets a burnt forest, the war reached the sea: the beach is
// fortified against landings, like the Atlantic Wall. Great concrete
// bunkers stand at the back of the sand with a gun looking out to sea;
// steel hedgehogs (tank traps) are strewn down to the waterline, barbed
// wire runs along the top of the beach, and shells have cratered the sand.

// Is the beach around (x, z) next to a burnt forest? Worked out once per
// 8 m square (it looks around 48 m, which is slow to do per column), so the
// fortified stretch has the same edge in every chunk.
bool World::fortified(int x, int z) const {
  if (!warZones || biome(x, z) != Biome::Beach)
    return false;
  int sx = int(floor(x / 8.)) * 8 + 4, sz = int(floor(z / 8.)) * 8 + 4;
  if (zoneAt(*this, sx, sz).kind == Biome::Burnt)
    return true; // the beach of a burnt stretch of coast
  for (double r : {24., 48.})
    for (int k = 0; k < 8; k++)
      if (biome(int(sx + r * cos(k * .785398)),
                int(sz + r * sin(k * .785398))) == Biome::Burnt)
        return true;
  return false;
}

namespace {
// A bunker: its centre on the ground, and which way its gun faces (the
// sea), as a unit step along x or z.
struct Bunker {
  int x, z, base;
  int fx, fz; // facing
  static constexpr int HalfWidth = 6, HalfDepth = 5;
  // A world cell in the bunker's own frame: across (u) and toward the sea
  // (v).
  void local(int a, int b, int &u, int &v) const {
    int dx = a - x, dz = b - z;
    v = dx * fx + dz * fz;
    u = dx * fz - dz * fx;
  }
};
// A bunker centred at (x, z), if the ground there will take one.
optional<Bunker> bunkerAt(const World &w, int x, int z) {
  // Face the way the sea deepens fastest, along x or z.
  double gx = w.sea(x + 8, z) - w.sea(x - 8, z),
         gz = w.sea(x, z + 8) - w.sea(x, z - 8);
  Bunker b{x, z, w.height(x, z), 0, 0};
  if (abs(gx) > abs(gz))
    b.fx = gx > 0 ? 1 : -1;
  else
    b.fz = gz > 0 ? 1 : -1;
  if (b.base < WaterLevel)
    return {};
  for (int du : {-Bunker::HalfWidth, Bunker::HalfWidth})
    for (int dv : {-Bunker::HalfDepth, Bunker::HalfDepth}) {
      int a = x + dv * b.fx + du * b.fz, c = z + dv * b.fz - du * b.fx;
      if (abs(w.height(a, c) - b.base) > 3 || w.water(a + .5, c + .5))
        return {};
    }
  return b;
}
// The bunker of 40 m grid cell (i, j), if it has one: at the back of a
// fortified beach, on ground flat enough, its gun toward the sea. Beaches
// are narrow, so a few spots in the cell are tried.
optional<Bunker> bunkerSite(const World &w, int i, int j) {
  if (positionHash(i, j, w.seed ^ 0xb6c) % 3 == 0)
    return {}; // a gap in the line
  for (int trial = 0; trial < 8; trial++) {
    unsigned roll = positionHash(i, j, w.seed ^ (0xb6d + trial));
    int x = i * 40 + 8 + int(roll % 24), z = j * 40 + 8 + int(roll / 24 % 24);
    double s = w.sea(x, z);
    if (s < .2 || s > .36 || !w.fortified(x, z))
      continue;
    if (auto b = bunkerAt(w, x, z))
      return b;
  }
  return {};
}
} // namespace

static void fortifiedBeach(const World &w, ChunkBuilder &chunk) {
  if (!w.warZones)
    return;
  int X = chunk.X, Z = chunk.Z;
  // The bunkers that reach into this chunk.
  vector<Bunker> bunkers;
  for (int i = int(floor((X - 12.) / 40)); i <= int(floor((X + 28.) / 40)); i++)
    for (int j = int(floor((Z - 12.) / 40)); j <= int(floor((Z + 28.) / 40));
         j++)
      if (auto b = bunkerSite(w, i, j))
        bunkers.push_back(*b);
  for (int z = 0; z < ChunkSize; z++)
    for (int x = 0; x < ChunkSize; x++) {
      int a = X + x, b = Z + z;
      // The bunkers: thick concrete walls, a stepped double roof, a wide
      // firing slit toward the sea with a gun barrel through it, and a
      // door at the back. Built down to the ground so none hangs in air.
      bool nearBunker = false;
      for (auto &k : bunkers) {
        int u, v;
        k.local(a, b, u, v);
        bool barrel =
            u == 0 && v > Bunker::HalfDepth && v <= Bunker::HalfDepth + 4;
        int gunY = k.base + 2; // the slit and gun, at a standing eye's height
        if (abs(u) > Bunker::HalfWidth + 2 || v < -Bunker::HalfDepth - 2 ||
            v > Bunker::HalfDepth + 5)
          continue;
        nearBunker = true;
        if (barrel) { // the gun, poking out over the sand
          chunk.set(x, gunY, z, Hull);
          continue;
        }
        if (abs(u) > Bunker::HalfWidth || abs(v) > Bunker::HalfDepth)
          continue; // the clear apron around it
        int ground = w.height(a, b), top = k.base + 6;
        for (int y = min(ground, k.base); y <= max(ground, top) + 1; y++)
          chunk.set(x, y, z, Air);
        for (int y = min(ground, k.base) - 1; y <= k.base; y++)
          chunk.set(x, y, z, Concrete); // foundation and floor
        bool wall = abs(u) == Bunker::HalfWidth || abs(v) == Bunker::HalfDepth;
        bool slit = v == Bunker::HalfDepth && abs(u) <= 4;
        bool door = v == -Bunker::HalfDepth && abs(u) <= 1;
        for (int y = k.base + 1; y <= k.base + 4; y++) {
          bool open = (slit && y == gunY) || (door && y <= k.base + 2);
          if (wall && !open)
            chunk.set(x, y, z, Concrete);
        }
        if (u == 0 && v == Bunker::HalfDepth - 1) // the gun's breech
          chunk.set(x, gunY, z, Hull);
        chunk.set(x, k.base + 5, z, Concrete); // the roof...
        if (abs(u) < Bunker::HalfWidth && abs(v) < Bunker::HalfDepth)
          chunk.set(x, k.base + 6, z, Concrete); // ...stepped and thick
      }
      if (nearBunker || !w.fortified(a, b))
        continue;
      int h = w.height(a, b);
      unsigned cell = positionHash(a, b, w.seed ^ 0xbea);
      double s = w.sea(a, b);
      if (double dig = craterDepth(w, a, b); dig > .5 && h > WaterLevel) {
        for (int y = h; y > max(h - int(round(dig)), int(WaterLevel) - 1); y--)
          chunk.set(x, y, z, Air);
        continue;
      }
      if (h + 1 < WaterLevel - 1)
        continue; // too deep for anything to stand in
      if (h >= WaterLevel && cell % 97 == 0) { // a shelled palm's stump
        for (int y = 1; y <= 1 + int(cell / 97 % 3); y++)
          chunk.set(x, h + y, z, CharredLog);
        continue;
      }
      if (s > .2 && s < .25 && cell % 5) // wire along the top of the beach
        chunk.set(x, h + 1, z, BarbedWire);
      else if (s >= .27 && cell % 9 == 0 && (a + b) % 2 == 0) // hedgehogs
        chunk.set(x, h + 1, z, TankTrap);
    }
}

Chunk World::generate(ChunkKey k) const {
  ChunkBuilder chunk{{}, k[0] * ChunkSize, k[1] * ChunkSize};
  groundColumns(*this, chunk);
  trees(*this, chunk);
  warmTrees(*this, chunk);
  if (groves)
    sequoiaGrove(*this, chunk);
  ruins(*this, chunk);
  ruinedCity(*this, chunk);
  burntForest(*this, chunk);
  if (wrecks)
    airshipWreck(*this, chunk);
  fortifiedBeach(*this, chunk);
  resources(*this, chunk);
  return chunk.c;
}
