#pragma once
#include "input.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

// A note on `std::`: headers spell out std::vector, std::map and so on.
// A `using namespace std;` in a header would leak every standard name into
// every file that includes it, where it can silently change which function
// a call picks (for example C's integer abs() instead of std::abs(double)).
// Each .cpp file is free to write `using namespace std;` after its
// #includes, because that only affects the one file.

// ---------------------------------------------------------------------------
// The block grid
// ---------------------------------------------------------------------------
// The world is a grid of 1 m cells, ChunkSize x ChunkSize columns per chunk
// and WorldHeight cells tall. Chunks are the unit of generation, streaming
// and meshing; each is identified by its ChunkKey {chunk x, chunk z}.
constexpr int ChunkSize = 16, WorldHeight = 64;
static_assert((ChunkSize & (ChunkSize - 1)) == 0,
              "ChunkSize must be a power of two");
using Cell = std::array<int, 3>; // integer world position {x, y, z}
using ChunkKey =
    std::array<int, 2>; // {x / ChunkSize, z / ChunkSize}, rounded down
// Block ids of one generated chunk, indexed (y * ChunkSize + z) * ChunkSize +
// x.
using Chunk = std::array<unsigned char, ChunkSize * ChunkSize * WorldHeight>;

// Every kind of cell. The numeric ids are stored in saves and sent over the
// network, so never reorder them; only append before Count.
enum Block {
  Air, // 0: empty space
  // Natural terrain, drawn as the smooth surface (see terrain.hpp).
  Soil,       // 1  "SOIL"
  Rock,       // 2  "ROCK"
  Log,        // 3  "LOG"   tree trunk
  Plank,      // 4  "PLANK" crafted from logs
  Brick,      // 5  "BRICK" crafted from rock
  IronOre,    // 6  "IRON"
  Grass,      // 7  "TURF"  soil with grass on top
  PineLeaves, // 8 "PINE"
  Sand,       // 9  "SAND"
  // Plants: grow from Sprout to Growing to Berry over time (survival.cpp).
  Sprout,  // 10
  Growing, // 11
  Berry,   // 12
  Pump,    // 13 water pump
  // Machines (factory.cpp). Each has a Machine record in World::machines.
  Generator, // 14
  Cable,
  Battery,
  Drill,
  Furnace,
  Belt,
  Press,
  Crate, // 21
  // Processed goods: inventory items that are never placed as blocks.
  Ingot, // 22
  Plate, // 23
  // Everything below this line can only be built, not carried, so the
  // inventory array (Player::bag) has `Items` slots. Solar shares the id.
  Items,
  Solar = Items, // 24
  Wind,
  Switch,
  Logic,
  Sequencer,
  Pipe,
  Tank,
  Ramp,
  Slab,
  Lamp,
  Door,
  Window,
  Bench,
  Count // number of block types; not a real block
};
inline const char *blockNames[] = {
    "AIR",       "SOIL",  "ROCK",    "LOG",    "PLANK",   "BRICK",   "IRON",
    "TURF",      "PINE",  "SAND",    "SPROUT", "GROWING", "BERRIES", "PUMP",
    "GENERATOR", "CABLE", "BATTERY", "DRILL",  "FURNACE", "BELT",    "PRESS",
    "CRATE",     "INGOT", "PLATE",   "SOLAR",  "WIND",    "SWITCH",  "LOGIC",
    "SEQUENCER", "PIPE",  "TANK",    "RAMP",   "SLAB",    "LAMP",    "DOOR",
    "WINDOW",    "BENCH"};
// Which chunk a coordinate falls in. C++ integer division rounds toward
// zero, so -1 / 16 == 0; we need floor division so that -1 is in chunk -1.
inline int chunkCoord(int i) {
  return (i < 0 ? i - ChunkSize + 1 : i) / ChunkSize;
}
inline ChunkKey chunkOf(Cell p) { return {chunkCoord(p[0]), chunkCoord(p[2])}; }

// Block categories.
inline bool isCrop(int b) { return b >= Sprout && b <= Berry; }
inline bool isMachine(int b) {
  return (b >= Generator && b <= Crate) || (b >= Solar && b < Count);
}
inline bool isMaterial(int b) {
  return (b >= Soil && b <= IronOre) || b == Sand || b == Ingot || b == Plate;
}
// Signal wiring: which blocks can send, and which can receive, a signal.
inline bool hasOutputPin(int b) {
  return b == Switch || b == Sequencer || b == Logic;
}
inline bool hasInputPin(int b) {
  return b == Logic || b == Lamp || b == Drill || b == Belt || b == Furnace ||
         b == Press || b == Generator;
}
constexpr Cell noPin{0, -1, 0};
struct Machine {

  int type = 0, dir = 0, input = 0, item = 0, stock = 0, charge = 0, active = 0;
  std::vector<Cell> sources;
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
// What it costs to build a machine: firstCount x firstItem plus
// secondCount x secondItem. recipes[type - Generator] is the recipe for
// machine `type` (defined in factory.cpp).
struct Recipe {
  int firstItem, firstCount, secondItem, secondCount;
  const char *description;
};
extern const Recipe recipes[Count - Generator];
std::string cost(int type); // e.g. "4 ROCK + 2 IRON", for the HUD
using Point = std::array<double, 3>;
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
  Blast = 15,   // also every explosion (World::bursts)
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
  bool varied = true;
  double channel(double z) const;
  double bank(double x, double z) const;
  Biome biome(int x, int z) const;
  bool snowy(int x, int z, int h) const {
    auto b = biome(x, z);
    return b == Biome::Snow || (b == Biome::Mountain && h >= 37);
  }
  std::array<Airship, 2> ships{
      {{.5, 39, -8, 1.57079632679}, {-42, 43, -19, 1.57079632679}}};
  int dropDelay = 0;
  int time = 0;
  bool raids = false;
  std::map<Cell, Fallen> fallen;
  bool faunaChanged = false;
  std::vector<Flight> flights;
  std::vector<Burst> bursts;
  std::vector<Animal> wildlife(double x, double z, int tick);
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
  std::map<Cell, Machine> machines;
  std::set<Cell> machineChanges;
  void runFactory(int clock);
  void workshop();
  std::set<Cell> growing;
  void grow(int clock);

  // --- Block storage ------------------------------------------------------
  // A cell's block is its entry in `edits` if a player changed it, otherwise
  // whatever generate() produced from the seed. Only edits are saved, so a
  // save file stays small no matter how far players explore.
  int seed = 73;
  std::map<Cell, int> edits;        // every player change since the world began
  std::map<Cell, int> pendingEdits; // edits not yet saved / sent to clients
  std::set<ChunkKey> staleChunks;   // chunks whose mesh must be rebuilt
  double relief(int x, int z) const; // smooth ground height (non-integer)
  int height(int x, int z) const;    // relief rounded: the top solid cell
  Chunk generate(ChunkKey k) const;  // the seed's original blocks
  int get(Cell p);                   // block at p (generates chunk if needed)
  void put(Cell p, int b);           // change a block and record the edit

  // Same value as relief(), but read from the loaded chunk. relief() runs
  // several noise functions; terrain code asks for it constantly.
  double groundLevel(int x, int z);
  // Has a player edited cell p? Fast for the common unedited case.
  bool isEdited(Cell p);

  // Every write to `edits` must use these, so that loaded chunks know
  // whether they contain any edits (see LoadedChunk::editCount).
  void setEdit(Cell p, int b);
  void clearEdit(Cell p);

  // Free chunks more than `radius` chunks from every one of `centers`.
  void unloadFarChunks(const std::vector<ChunkKey> &centers, int radius);
  void unloadFarChunks(ChunkKey center, int radius) {
    unloadFarChunks(std::vector{center}, radius);
  }
  int loadedChunks() const { return chunks.size(); }

private:
  // A generated chunk kept in memory.
  struct LoadedChunk {
    Chunk blocks;
    std::array<double, ChunkSize * ChunkSize> relief; // per column, [z][x]
    int editCount = 0; // entries of `edits` inside this chunk
  };
  std::map<ChunkKey, LoadedChunk> chunks;
  LoadedChunk &load(ChunkKey k); // find or generate

  // get() is called hundreds of thousands of times per chunk mesh, nearly
  // always for a cell in the same chunk as the call before. Remembering that
  // chunk skips the map search. The pointer stays valid because std::map
  // never moves its elements; it is reset when chunks are freed.
  struct LastChunk {
    ChunkKey key{};
    LoadedChunk *chunk = nullptr;
    LastChunk() = default;
    // A copied World has its own map, so a copy must not keep this pointer.
    LastChunk(const LastChunk &) {}
    LastChunk &operator=(const LastChunk &) {
      chunk = nullptr;
      return *this;
    }
  } last;
};
// A person in the world. Online, the server owns every Player and sends
// copies to clients; offline the client simulates its own (client.cpp).
// The functions are spread over several files by system, noted below.
struct Player {
  // --- Body and movement (player.cpp) ------------------------------------
  double x = .5, y = 0, z = .5; // feet position
  double vy = 0;                // vertical speed, metres per tick
  bool sprint = false, creative = false;
  Input in;          // this tick's keys, look direction and action
  int cooldown = 0;  // ticks until the next mine/place is allowed
  int toolDelay = 0; // ticks until the next weapon shot
  Cell feet() const {
    return {(int)std::floor(x), (int)std::floor(y), (int)std::floor(z)};
  }
  // One simulation tick: move, then perform in.action.
  void step(World &w, const std::map<std::string, Player> &people);
  bool overlaps(Cell p) const;  // does the player's box touch cell p?
  bool blocked(World &w) const; // is the player inside something solid?
  // The block the player is looking at, and the free cell in front of it.
  bool target(World &w, Cell &hit, Cell &before, double reach = 5) const;

  // --- Survival (survival.cpp, field.cpp) ---------------------------------
  double health = 100, food = 78, water = 72, energy = 100;
  int meat = 0, meals = 0;
  int berries = 1, seeds = 2, flask = 2, deaths = 0;
  int rest = 0;                 // ticks before stamina starts to recover
  int notice = 0;               // ticks left to show a HUD notice
  std::array<int, Items> bag{}; // how many of each block the player carries
  void metabolism();
  void respawn(World &w);
  void survivalAction(World &w, Action action, Cell hit,
                      const std::map<std::string, Player> &people);
  bool findAnimal(World &w, double range, Animal &out) const;
  void fieldAction(World &w, Action action);

  // --- Machines and wiring (factory.cpp, wiring.cpp) ----------------------
  Cell lead = noPin; // wire being dragged from this output, or noPin
  int feedback = 0;  // wiring-mode message code for the HUD
  bool affordable(int type) const; // can the player pay for machine `type`?
  void operateMachine(World &w, Cell p, Action action);
  void wiringAction(World &w, Action action);
  int gatePin(Cell gate) const;

  // --- Airships (flight.cpp) ----------------------------------------------
  int helm = -1; // index of the airship being steered, or -1
  int nearbyShip(const World &w) const;
  bool fluxContact(World &w, Cell &hit) const;
  void fly(World &w, const std::map<std::string, Player> &people);
  void disembark(World &w);

  // --- Creative weapons (sandbox.cpp) -------------------------------------
  void weaponAction(World &w, Action weapon);

  // --- Effects ------------------------------------------------------------
  Cue fx = Cue::None; // last effect this player caused...
  int serial = 0;     // ...bumped each time, so clients can spot new ones
  Cell impact{};      // ...and where it happened
  void emit(Cue cue, Cell point) {
    fx = cue;
    impact = point;
    serial = (serial + 1) % 1000000;
  }

private:
  // The parts of step(), in the order it runs them (player.cpp).
  void toggleCreative(World &w);
  void walk(World &w);
  void slide(World &w, double &axis, double delta);
  void flyFreely(World &w);
  bool fallOrSwim(World &w);
  void act(World &w, Action a, const std::map<std::string, Player> &people);
  bool useInventory(Action a);
  void breakInstantly(World &w, Cell p);
  void mine(World &w, Cell p, int b);
  void toggleDoor(World &w, Cell p,
                  const std::map<std::string, Player> &people);
  void place(World &w, Cell q, int slot,
             const std::map<std::string, Player> &people);
};
// A rectangle on the side of a box-shaped region: corners are origin,
// origin + u, origin + u + v and origin + v. `side` is axis * 2 + (facing +).
struct Quad {
  Cell origin, u, v;
  int block, side;
};
// Faces of manufactured blocks (bricks, planks, machines) in one chunk.
std::vector<Quad> mesh(World &w, ChunkKey k);

// Natural blocks (soil, rock, sand, ore) are drawn as one smooth surface
// (see terrain.hpp). Everything else is a grid-snapped cube from mesh().
inline bool isNatural(int b) {
  return b == Grass || b == Soil || b == Sand || b == Rock || b == IronOre;
}

// Greedy meshing, shared by buildings (mesh) and terrain (terrainMesh).
// `mask` is a U x V grid of material ids where 0 means "no face". Each run
// of equal ids grows right as far as it can, then down while every row
// matches, and becomes one rectangle: emit(i, j, width, height, id).
// Fewer, larger rectangles mean fewer vertices for the GPU. The mask is
// cleared as it is consumed.
template <class Emit>
void greedyRectangles(int *mask, int U, int V, Emit emit) {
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
        std::fill_n(mask + (j + n) * U + i, width, 0);
      emit(i, j, width, height, b);
    }
}

// Shared weather is derived from the authoritative clock, including on join.
inline double rainfall(int clock) {
  // Three fronts of different lengths across a twenty-minute day.
  double t = clock / 60.;
  auto front = [t](double peak, double span, double strength) {
    double v = std::clamp((span - std::abs(t - peak)) / 38., 0., 1.);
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
  return std::cos(t * 6.283185307 / 72000) < -.2 ? "NIGHT" : "CLEAR";
}
inline double riverCenter(double z) {
  return 27 + 5 * std::sin(z * .054) + 3 * std::sin(z * .104);
}
inline double riverWidth(double z) {
  return 4 + 8 * std::pow(.5 + .5 * std::cos((z + 36) * .046), 8);
}
