#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>
using namespace std;
#include "input.hpp"
constexpr int N = 16, H = 64;
using Cell = array<int, 3>;
using Key = array<int, 2>;
using Chunk = array<unsigned char, N * N * H>;
enum Block {
  Air,
  Earth,
  Stone,
  Log,
  Board,
  Brick,
  Ore,
  Grass,
  Needle,
  Sand,
  Sprout,
  Young,
  Berry,
  Pump,
  Generator,
  Cable,
  Battery,
  Drill,
  Furnace,
  Belt,
  Press,
  Crate,
  Ingot,
  Plate,
  Items,
  Solar = Items,
  Wind,
  Switch,
  Logic,
  Timer,
  Pipe,
  Tank,
  Ramp,
  Slab,
  Lamp,
  Door,
  Glass,
  Bench,
  Count
};
inline const char *names[] = {
    "AIR",       "SOIL",  "ROCK",    "LOG",    "PLANK",   "BRICK",   "IRON",
    "TURF",      "PINE",  "SAND",    "SPROUT", "GROWING", "BERRIES", "PUMP",
    "GENERATOR", "CABLE", "BATTERY", "DRILL",  "FURNACE", "BELT",    "PRESS",
    "CRATE",     "INGOT", "PLATE",   "SOLAR",  "WIND",    "SWITCH",  "LOGIC",
    "SEQUENCER", "PIPE",  "TANK",    "RAMP",   "SLAB",    "LAMP",    "DOOR",
    "WINDOW",    "BENCH"};
inline int divN(int i) { return (i < 0 ? i - N + 1 : i) / N; }
inline Key key(Cell p) { return {divN(p[0]), divN(p[2])}; }
inline bool crop(int b) { return b >= Sprout && b <= Berry; }
inline bool machine(int b) {
  return (b >= Generator && b <= Crate) || (b >= Solar && b < Count);
}
inline bool material(int b) {
  return (b >= Earth && b <= Ore) || b == Sand || b == Ingot || b == Plate;
}
inline bool outputPin(int b) { return b == Switch || b == Timer || b == Logic; }
inline bool inputPin(int b) {
  return b == Logic || b == Lamp || b == Drill || b == Belt || b == Furnace ||
         b == Press || b == Generator;
}
constexpr Cell noPin{0, -1, 0};
struct Machine {

  int type = 0, dir = 0, input = 0, item = 0, stock = 0, charge = 0, active = 0;
  vector<Cell> sources;
  bool enabled = true;
  bool loneB = false;
  int pin(int index) const { return sources.size() == 1 && loneB ? 1 : index; }
  void unplug(int index) {
    loneB = type == Logic && sources.size() == 2 && index == 0;
    sources.erase(sources.begin() + index);
    if (sources.empty())
      enabled = true;
  }
  bool operator==(const Machine &) const = default;
};
struct Recipe {
  int first, n, second, m;
  const char *description;
};
extern const Recipe plans[Count - Generator];
string cost(int type);
using Point = array<double, 3>;
struct Animal {
  Cell id;
  Point feet;
  double heading;
  bool dead = false;
  bool bird() const { return id[2] >= 2; }
};
struct Fallen {
  Point feet;
  int since;
  bool taken = false;
};
struct Burst {
  Cell center;
  int start;
};
// Things that fly through the air and act when they land. They travel in
// "R" network messages as their number, so values are fixed.
enum class Projectile : int {
  CometRocket = 22, // creative rocket, radius-2 blast
  EmberRocket = 23, // creative rocket, radius-4 blast
  SupplyDrop = 27,  // Sky Front drop from an airship, radius-3 blast
  FluxCannon = 28,  // creative airship cannon, radius-4 blast
};
struct Flight {
  Point start;
  Cell end;
  int birth; // world tick when it was launched
  Projectile kind;
};

// Short sound + visual events. When something happens, the simulation calls
// Player::emit(cue, where); clients notice the player's `serial` changed and
// play the cue (effects.cpp) or draw a flash (render.cpp). The number is
// replicated and saved with the player, so values are fixed.
enum class Cue : int {
  None = 0,
  Break = 1,     // rock or soil broken
  Place = 2,     // block placed
  Wood = 3,      // wood hit, door opened
  Footstep = 4,  // soft ground footstep (local only)
  Click = 5,     // generic use / UI click
  Creative = 12, // creative mode toggled
  Pulse = 13,    // creative weapons
  Nova = 14,
  Blast = 15, // also every explosion (World::bursts)
  Thunder = 19, // (local only)
  Knife = 21,
  CometRocket = 22,
  EmberRocket = 23,
  FluxCannon = 28,
};
constexpr int dayTicks = 72000;
inline int age(int now, int born) { return (now - born + dayTicks) % dayTicks; }
struct Airship {
  double x, y, z, yaw;
  bool operator==(const Airship &) const = default;
};
enum class Biome { Forest, Snow, Desert, Mountain, Meadow };
inline constexpr const char *regionNames[] = {"FOREST", "SNOWFIELDS", "DESERT",
                                              "MOUNTAINS", "MEADOW"};
struct World {
  bool chase = false; // local view preference, never replicated
  bool biomes = true;
  bool varied=true;
  double channel(double z)const;
  double bank(double x,double z)const;
  Biome biome(int x, int z) const;
  bool snowy(int x, int z, int h) const {
    auto b = biome(x, z);
    return b == Biome::Snow || (b == Biome::Mountain && h >= 37);
  }
  array<Airship, 2> ships{
      {{.5, 39, -8, 1.57079632679}, {-42, 43, -19, 1.57079632679}}};
  int dropDelay = 0;
  int time = 0;
  bool raids = false;
  map<Cell, Fallen> fallen;
  bool faunaChanged = false;
  vector<Flight> flights;
  vector<Burst> bursts;
  vector<Animal> wildlife(double x, double z, int tick);
  void advance(int tick);
  void blast(Cell at, int radius);
  void hunt(const Animal &a);
  void signals();
  void relayYard();
  bool rivers = true;
  bool swimming(double x, double y, double z) const;
  bool sheltered(Cell p);
  bool allowCreative = true;
  void utilities(int clock);
  void checkSupport(Cell removed);
  void showcase();
  map<Cell, Machine> machines;
  set<Cell> machineChanges;
  void runFactory(int clock);
  void workshop();
  set<Cell> growing;
  void grow(int clock);
  int seed = 73;
  map<Key, Chunk> chunks;
  map<Cell, int> edits, dirty;
  set<Key> changed;
  double relief(int x, int z) const;
  int height(int x, int z) const;
  Chunk generate(Key k) const;
  int get(Cell p);
  void put(Cell p, int b);
  void trim(Key center, int radius);
};
struct Player {
  int helm = -1;
  int nearbyShip(const World &w) const;
  bool fluxContact(World &w, Cell &hit) const;
  void fly(World &w, const map<string, Player> &people);
  void disembark(World &w);
  double x = .5, y = 0, z = .5, vy = 0;
  array<int, Items> bag{};
  Cell lead = noPin;
  int feedback = 0;
  void wire(World &w, Action action);
  int gatePin(Cell gate) const;
  bool affordable(int type) const;
  void operate(World &w, Cell p, Action action);
  double health = 100, food = 78, water = 72, energy = 100;
  int meat = 0, meals = 0;
  bool findAnimal(World &w, double range, Animal &out) const;
  void fieldAction(World &w, Action action);
  int berries = 1, seeds = 2, flask = 2, deaths = 0;
  int rest = 0, notice = 0;
  bool sprint = false, creative = false;
  Cue fx = Cue::None; // last effect this player caused...
  int serial = 0;     // ...bumped each time, so clients can spot new ones
  int toolDelay = 0;
  Cell impact{}; // ...and where it happened
  void emit(Cue cue, Cell point) {
    fx = cue;
    impact = point;
    serial = (serial + 1) % 1000000;
  }
  void arcade(World &w, Action weapon);
  void metabolism();
  void respawn(World &w);
  void interact(World &w, Action action, Cell hit,
                const map<string, Player> &people);
  Input in;
  int cooldown = 0;
  Cell feet() const { return {(int)floor(x), (int)floor(y), (int)floor(z)}; }
  bool overlaps(Cell p) const;
  bool blocked(World &w) const;
  bool target(World &w, Cell &hit, Cell &before, double reach = 5) const;
  void step(World &w, const map<string, Player> &people);
};
// A rectangle on the side of a box-shaped region: corners are origin,
// origin + u, origin + u + v and origin + v. `side` is axis * 2 + (facing +).
struct Quad {
  Cell origin, u, v;
  int block, side;
};
// Faces of manufactured blocks (bricks, planks, machines) in one chunk.
vector<Quad> mesh(World &w, Key k);

// Natural blocks (soil, rock, sand, ore) are drawn as one smooth surface
// (see terrain.hpp). Everything else is a grid-snapped cube from mesh().
inline bool natural(int b) {
  return b == Grass || b == Earth || b == Sand || b == Stone || b == Ore;
}

// Greedy meshing, shared by buildings (mesh) and terrain (terrainMesh).
// `mask` is a U x V grid of material ids where 0 means "no face". Each run
// of equal ids grows right as far as it can, then down while every row
// matches, and becomes one rectangle: emit(i, j, width, height, id).
// Fewer, larger rectangles mean fewer vertices for the GPU. The mask is
// cleared as it is consumed.
template <class Emit> void greedyRectangles(int *mask, int U, int V, Emit emit) {
  for (int j = 0; j < V; j++)
    for (int i = 0; i < U; i++) {
      int b = mask[j * U + i];
      if (!b)
        continue;
      int width = 1, height = 1;
      while (i + width < U && mask[j * U + i + width] == b)
        width++;
      for (; j + height < V; height++) {
        int n = 0;
        while (n < width && mask[(j + height) * U + i + n] == b)
          n++;
        if (n < width)
          break;
      }
      for (int n = 0; n < height; n++)
        fill_n(mask + (j + n) * U + i, width, 0);
      emit(i, j, width, height, b);
    }
}

// Shared weather is derived from the authoritative clock, including on join.
inline double rainfall(int clock) {
  // Three fronts of different lengths across a twenty-minute day.
  double t = clock / 60.;
  auto front = [t](double peak, double span, double strength) {
    double v = clamp((span - abs(t - peak)) / 38., 0., 1.);
    return strength * v * v * (3 - 2 * v);
  };
  return front(155, 78, 1) + front(429, 56, .52) + front(876, 98, .96);
}
inline bool thunderstorm(int clock) { return rainfall(clock) > .86; }
inline const char *weatherName(int t) {
  if (thunderstorm(t))
    return "STORM";
  if (rainfall(t) > .06)
    return "RAIN";
  return cos(t * 6.283185307 / 72000) < -.2 ? "NIGHT" : "CLEAR";
}
inline double riverCenter(double z) {
  return 27 + 5 * sin(z * .054) + 3 * sin(z * .104);
}
inline double riverWidth(double z) {
  return 4 + 8 * pow(.5 + .5 * cos((z + 36) * .046), 8);
}
inline double bank(double x, double z) {
  return abs(remainder(x - riverCenter(z), 144.)) - riverWidth(z);
}
