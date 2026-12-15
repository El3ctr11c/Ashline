#pragma once
// ===========================================================================
//  world.hpp  —  everything in the shared world except players
// ===========================================================================
#include "sim/input.hpp"
#include "world/blocks.hpp"
#include "world/weather.hpp"
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

// --- Machines (factory.cpp, wiring.cpp) -----------------------------------
constexpr Cell noPin{0, -1, 0}; // "no wire": a cell below the world

// The state of one machine block (any block where isMachine() is true).
struct Machine {
  int type = 0;  // its Block id
  int dir = 0;   // facing, 0..3 (north, east, south, west)
  int input = 0; // raw material waiting to be processed (e.g. ore)
  int item = 0;  // Block id of the finished goods held...
  int stock = 0; // ...and how many
  // A general-purpose number whose meaning depends on the machine: stored
  // power, a switch's on/off, a sequencer's pattern bits, a tank's water,
  // whether a door is open.
  int charge = 0;
  int active = 0;            // 1 while working (drawn animated)
  std::vector<Cell> sources; // machines wired into this one's inputs
  bool enabled = true;       // false while an input signal is off
  bool loneB = false;        // a logic gate with only its B input wired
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
const Recipe &recipeFor(int id); // valid block or tool recipe
std::string cost(int type);      // e.g. "4 ROCK + 2 IRON", for the HUD
int forgeOre(int product);
bool hasRecipe(int type); // can `type` be built from materials?
// --- Wildlife, projectiles and explosions (field.cpp) ---------------------
// Animals are not stored: wildlife() works out where each one is from the
// seed, the clock and nearby players, so the server and every client agree
// without sending positions. Only hunted ones are remembered
// (World::fallen).
// Each region's herd (animals 0-3) is one of Deer, Pig, Cow or Sheep,
// picked from the land it lives on (World::herdSpecies). Then come two
// rabbits, five birds and, in woods, two squirrels.
enum class Species { Deer, Rabbit, Bird, Pig, Cow, Sheep, Squirrel };
enum class Activity { Grazing, Walking, Fleeing, Flying, Perched };
constexpr int AnimalsPerRegion = 13;
struct Animal {
  Cell id; // {region x, region z, number in region}
  Point feet;
  double heading;
  bool dead = false;
  Activity activity = Activity::Grazing;
  double speed = 0;             // metres per second, for animation
  Species kind = Species::Deer; // set by World::wildlife()
  Species species() const { return kind; }
  bool bird() const { return kind == Species::Bird; }
  bool small() const { // rabbits and squirrels: hop, hide, one meat
    return kind == Species::Rabbit || kind == Species::Squirrel;
  }
  bool herd() const { return id[2] < 4; }   // deer, pigs, cows or sheep
  bool young() const { return id[2] == 3; } // the fawn, calf, lamb or piglet
};
// A player animals keep away from: within `radius` metres of (x, z).
struct Threat {
  double x, z, radius;
};
// An animal that has been hit and is still alive. It panics, running from
// where the blow came from, for PanicTicks; its wounds heal after
// HealTicks without another hit (World::advance).
struct Wound {
  double health;       // what it has left, out of maxHealth()
  int since;           // tick of the last hit
  double fromX, fromZ; // where the attacker stood
};
constexpr int PanicTicks = 300, HealTicks = 1800;
// How hard an animal is to bring down: a bare-handed punch does 1.
inline double maxHealth(Species k) {
  switch (k) {
  case Species::Cow:
  case Species::Pig:
    return 10;
  case Species::Deer:
  case Species::Sheep:
    return 8;
  case Species::Rabbit:
    return 3;
  default: // squirrels and birds
    return 2;
  }
}
struct Fallen { // a hunted animal lying on the ground
  Point feet;
  int since;          // tick it was hunted; it disappears after a while
  bool taken = false; // meat already collected
};
struct Impact {
  Cell cell;
  Point point, normal;
  double radius;
};
struct Burst { // an explosion, drawn for one second
  Cell center;
  int start;      // tick it started
  int damage = 0; // health taken from players right at its centre
};
// Things that fly through the air and act when they land. They travel in
// "R" network messages as their number, so values are fixed.
enum class Projectile : int {
  CometRocket = 22, // creative rocket, radius-2 blast
  EmberRocket = 23, // creative rocket, radius-4 blast
  SupplyDrop = 27,  // Sky Front drop from an airship, radius-3 blast
  FluxCannon = 28,  // creative airship cannon, radius-4 blast (retired)
  Cannonball = 44,  // an airship's deck cannon: arcs, hurts hulls and people
  Shell = 48,       // a tank's gun: faster and flatter, a larger scorch mark
};
struct Flight {
  Point start;
  Cell end;
  int birth; // world tick when it was launched
  Projectile kind;
  int travel = 0;        // ticks in the air; 0 means the kind's usual time
  int ship = -1;         // the airship a cannonball will hit, or -1
  bool hitsTank = false; // ...or the tank it will hit
  Cell tank{};
};
// How fast shots fall, in metres per tick per tick (drawn arcs use it too).
inline double shotGravity(Projectile k) {
  return k == Projectile::Shell ? .006 : .012;
}
// How long a flight takes to land (World::advance, and clients drawing it).
inline int flightTicks(const Flight &f) {
  return f.travel ? f.travel : f.kind == Projectile::SupplyDrop ? 165 : 36;
}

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
  Rifle = 29,
  RifleImpact = 30,
  Spear = 31,
  Sword = 32,
  // Animal calls (local only: each client hears the animals near it).
  Moo = 40,
  Oink = 41,
  Baa = 42,
  Chitter = 43,
  RobotDamage = 48, // local feedback for the player
  Punch = 47,       // a fist (or blade) striking an animal
  // Airships.
  Cannon = 44, // a deck cannon fires
  Clank = 45,  // taking a station, loading fuel, fitting a battery
  Wreck = 46,  // an airship's hull gives out
  Splash = 49, // water poured out or scooped up
};
// --- Airships (flight.cpp, airship.hpp) ----------------------------------
constexpr int PlatesPerAirship = 24; // plates a shipyard needs per ship
struct Airship {
  double x, y, z, yaw; // centre of the hull, and heading in radians
  bool built = true;   // false until a shipyard makes it (flight.cpp)
  // Condition, saved with the fleet. Numbers are in airship.hpp.
  double hull = 300;  // 0 wrecks the ship
  double power = 400; // charge in the battery bank
  int cells = 0;      // extra batteries fitted, each adding capacity
  int fuel = 0;       // ticks the biofuel generator can still burn
  int wreck = 0;      // ticks until a wrecked ship of an older world returns
  // How the pilot is working the controls, -1 to 1: drawn as the wheel
  // and levers in the cockpit, and as the propellers spinning.
  double rudder = 0, throttle = 0;
  bool operator==(const Airship &) const = default;
};
// --- Tanks (tank.cpp, tank.hpp) ---------------------------------------------
// War machines abandoned in the streets of the ruined cities. Each city lot
// may have one parked beside it (World::parkedTankAt); it is only stored
// in World::tanks once someone drives or shoots it.
struct BattleTank {
  Cell id;             // {city lot i, city lot j, 0}
  double x, y, z, yaw; // middle of the hull's underside, and heading
  double turret = 0;   // the turret's yaw, relative to the hull
  double gun = 0;      // the gun's pitch
  double armor = 200;  // 0 is a burnt-out wreck
  double treads = 0;   // how far the tracks have rolled (for drawing)
  bool operator==(const BattleTank &) const = default;
};
// Where the airships of older worlds start, and return to when wrecked.
inline const std::array<Airship, 2> airshipHomes{
    {{.5, 39, -8, 1.57079632679}, {-42, 43, -19, 1.57079632679}}};
// Scrambles (x, z, seed) into a number that looks random but is always
// the same for the same inputs (worldgen.cpp). All "randomness" in world
// generation and wildlife comes from it.
unsigned positionHash(int x, int z, int seed);

// --- Landscape (worldgen.cpp) ---------------------------------------------
// The last three are never region kinds: they are where the sea takes over
// (terrain version 7), so biome() reports them instead.
enum class Biome {
  Forest,
  Snow,
  Desert,
  Mountain,
  Meadow,
  Sequoia,
  Wildflowers,
  Marsh,   // low, flat wetland full of pools, reeds and dead trees
  Savanna, // dry golden grass with flat-topped trees
  Ocean,
  Beach,
  Island,
  City, // terrain 10: a war-torn city of broken towers and rubble
  Burnt // terrain 11: the burnt forest around a city, where the front was
};
inline constexpr const char *regionNames[] = {
    "FOREST",        "SNOWFIELDS",      "DESERT",      "MOUNTAINS",   "MEADOW",
    "SEQUOIA GROVE", "WILDFLOWER VALE", "MARSH",       "SAVANNA",     "OCEAN",
    "BEACH",         "ISLAND",          "RUINED CITY", "BURNT FOREST"};
// Ruined cities (terrain version 10, worldgen.cpp): a grid of square city
// blocks, each a lot ringed by streets. The ground there is flat at
// CityLevel, paved with asphalt streets and concrete lots.
constexpr int CityBlock = 30, CityStreet = 8;
constexpr double CityLevel = 17;
// The height of the top of every river, pool and sea.
inline constexpr double WaterLevel = 17;
// The original river: its centre line x and its width, both at a given z.
inline double riverCenter(double z) {
  return 27 + 5 * std::sin(z * .054) + 3 * std::sin(z * .104);
}
inline double riverWidth(double z) {
  return 4 + 8 * std::pow(.5 + .5 * std::cos((z + 36) * .046), 8);
}

// Each street patrol is keyed by its home paving cell.
struct Walker {
  enum Kind { Patrol, Arc, Brute };
  Kind kind = Patrol;
  static constexpr int MaxHP = 240;
  static constexpr double Lift = .94, Eye = 1.43 + Lift, Height = 2.03 + Lift;
  double x = 0;
  bool alert = false, moving = false;
  std::deque<Cell> route;
  double goalX = 0, goalZ = 0;
  int retry = 0;
  double z = 0, heading = 0, stride = 0;
  int direction = 1, hp = MaxHP, lock = 0, flash = 0, beam = 0;
  Point endpoint{};
  int down = 0;
  bool salvaged = false;
  Cue sound = Cue::None;
  void hurt(int damage, int now);
};
// The shared game world: blocks, machines, crops, wildlife, airships and
// projectiles. Its functions are spread over several files by system, noted
// on each group.
struct World {
  std::map<Cell, Walker> walkers;

  // --- Settings, saved with the world ------------------------------------
  // Older saves keep the terrain they were made with: rivers, biomes and
  // seed-varied regions are each switched on only for newer saves.
  bool rivers = true, biomes = true, varied = true;
  // Terrain version 5: caves, ore veins, litter, ruins, landmarks placed by
  // the seed, and airships that must be built. Off unless a new save
  // switches it on (store.cpp), so tests and old saves keep their terrain.
  bool richTerrain = false;
  bool groves = false;  // terrain v6: sequoias and wildflower valleys
  bool coasts = false;  // terrain v7: oceans, beaches, islands, marsh, savanna
  bool climate = false; // terrain v8: biomes follow heat, rain and ruggedness
  bool tallPines = false; // terrain v9: pines 7-9 m tall instead of 5
  bool cities = false;    // terrain v10: ruined cities, with tanks
  bool wrecks = false;    // terrain v12: downed airships in burnt forests
  bool burnt = false;     // terrain v11: burnt forests around the cities
  bool warZones = false;  // terrain v13: whole burnt rings, fortified beaches
  bool allowCreative = true;
  // Where new and respawning players appear. Custom maps choose their own
  // (Store reads it from the save's map_spawn table).
  Point spawn{.5, 19, .5};
  bool raids = false; // Sky Front: airships bomb the ground (flight.cpp)
  bool chase = false; // local view preference, never replicated
  // Solo daylight can shift independently of weather and elapsed timers.
  int sunOffset = 0;
  int sunTime(int tick) const { return (tick + sunOffset) % dayTicks; }
  bool isNight(int tick) const {
    int t = sunTime(tick);
    return t >= dayTicks / 4 && t < 3 * dayTicks / 4;
  }
  void toggleDaylight(int tick) {
    int target = isNight(tick) ? 0 : dayTicks / 2;
    sunOffset = (target + dayTicks - tick) % dayTicks;
  }
  int time = 0; // clock of the latest advance()

  // --- Landscape (worldgen.cpp) -------------------------------------------
  Biome biome(int x, int z) const;
  // Inside a ruined city, where the ground is flat and paved (terrain 10).
  bool paved(int x, int z) const;
  // Terrain 13: how burnt the ground is, from 1 at a city's edge to 0 at
  // the outside of its burnt forest (always 1 in older burnt forests).
  double scorch(int x, int z) const;
  // Terrain 13: a beach next to a burnt forest, fortified with bunkers.
  bool fortified(int x, int z) const;
  // Where the abandoned tank of city lot (i, j) stands, if it has one.
  bool parkedTankAt(int i, int j, Point &at, double &yaw) const;
  // --- Tanks (tank.cpp) ---------------------------------------------------
  std::map<Cell, BattleTank> tanks; // tanks that have been used, by id
  // Every tank within `range` of (x, z): used ones and parked ones.
  std::vector<BattleTank> tanksNear(double x, double z, double range) const;
  // The tank with this id, stored from now on (parked ones are added).
  BattleTank *claimTank(Cell id);
  void wreckTank(BattleTank &t);
  // Shot handling shared by airship cannons and tank guns (tank.cpp).
  void landShot(const Flight &f);
  bool snowy(int x, int z, int h) const {
    auto b = biome(x, z);
    return b == Biome::Snow || (b == Biome::Mountain && h >= 37);
  }
  double channel(double z) const;        // x of the river centre at z
  double bank(double x, double z) const; // < 0 inside the river
  // How much of the open sea (x, z) is in: 0 on land, 1 well out at sea.
  // Spawn always sits on a big continent; past it lie coasts, the sea and
  // its islands.
  double sea(double x, double z) const;
  // Is there open water (river, marsh pool or sea) over column (x, z)?
  bool water(double x, double z) const;
  bool swimming(double x, double y, double z) const;
  bool sheltered(Cell p); // is there a roof above p?

  // --- Flowing water (water.cpp) ------------------------------------------
  // Water blocks spread a cell at a time, a few times a second, like the
  // water of Minecraft. The sea and rivers are not blocks (they are drawn
  // as flat sheets by scene.cpp), but count as endless water sources, so a
  // channel dug from the shore fills from them.
  std::set<Cell> fluidQueue;     // cells whose water may need to move
  std::set<ChunkKey> staleWater; // chunks whose water mesh must be rebuilt
  bool fluidsPrimed = false;     // loaded water has been queued to flow
  std::map<ChunkKey, bool> seaColumns; // seaAt's answer per column {x, z}
  void flowWater(int clock);           // every tick; moves water every 0.25 s
  // Open sea or river water at cell c (an empty cell below the surface).
  bool seaAt(Cell c);
  // The height of the water surface over the point, or -1 when the point
  // is not in a water block.
  double fluidSurface(double x, double y, double z);
  // In any water deep enough to swim: sea, river or water blocks.
  bool inWater(double x, double y, double z);
  // Which way flowing water at the point pushes, in metres per tick.
  Point current(double x, double y, double z);

  // --- Block storage ------------------------------------------------------
  // A cell's block is its entry in `edits` if a player changed it, otherwise
  // whatever generate() produced from the seed. Only edits are saved, so a
  // save file stays small no matter how far players explore.
  int seed = 73;
  std::map<Cell, int> edits;        // every player change since the world began
  std::map<Cell, int> pendingEdits; // edits not yet saved / sent to clients
  std::set<ChunkKey> staleChunks;   // chunks whose mesh must be rebuilt
  // Generation from the seed (worldgen.cpp):
  double relief(int x, int z) const; // smooth ground height (non-integer)
  int height(int x, int z) const;    // relief rounded: the top solid cell
  bool wreckRunsNorth(int x, int z) const;
  Cell wreckSite(int i, int j) const; // 128 m grid, noPin if empty
  Chunk generate(ChunkKey k) const;  // the seed's original blocks
  // Storage (world.cpp):
  int get(Cell p);         // block at p (generates chunk if needed)
  void put(Cell p, int b); // change a block and record the edit

  // Same value as relief(), but read from the loaded chunk. relief() runs
  // several noise functions; terrain code asks for it constantly.
  double groundLevel(int x, int z);
  // Has a player edited cell p? Fast for the common unedited case.
  bool isEdited(Cell p);
  // Has anything in chunk k been edited? (Water only exists as edits.)
  bool chunkEdited(ChunkKey k) { return load(k).editCount > 0; }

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

  // --- Machines and wiring (factory.cpp, wiring.cpp) ---------------------
  std::map<Cell, Machine> machines;
  std::set<Cell> machineChanges; // not yet saved / sent to clients
  void runFactory(int clock);
  bool nearLitCampfire(Point p, double range) const;
  void utilities(int clock); // power, pumps, switches and sequencers
  void signals();            // evaluate logic gates
  // Demo builds for the preset worlds.
  void workshop();
  void showcase();
  void relayYard();

  // --- Crops (survival.cpp) -----------------------------------------------
  std::set<Cell> growing;
  void grow(int clock);

  // --- Wildlife, projectiles and explosions (field.cpp, sandbox.cpp) ------
  // Players animals are keeping away from; Game::watchPlayers() keeps it
  // up to date every tick.
  std::vector<Threat> threats;
  // How far each scared animal has run from where its routine puts it.
  // Kept from tick to tick so animals run smoothly instead of jumping.
  struct Scare {
    double dx = 0, dz = 0; // offset from its usual spot, metres
    bool running = false;  // moved away this tick
    double heading = 0;    // direction it is running
  };
  std::map<Cell, Scare> scared;
  void scareAnimals(); // one tick: move `scared` toward safety (field.cpp)
  // Animals near (x, z) at `tick`. With withScares false, where their
  // routine alone would put them.
  std::vector<Animal> wildlife(double x, double z, int tick,
                               bool withScares = true);
  std::map<Cell, Fallen> fallen; // hunted animals, by Animal::id
  bool faunaChanged = false;     // `fallen` not yet saved / sent
  void hunt(const Animal &a);
  std::map<Cell, Wound> wounds; // hurt but alive, by Animal::id
  // Hit an animal for `damage`; the attacker stood at (x, z). Returns true
  // if that killed it (it is then in `fallen`).
  bool hurt(const Animal &a, double damage, double x, double z);
  // What kind of animal animal n of region (i, j) is.
  Species species(int i, int j, int n) const;
  std::vector<Flight> flights;
  std::vector<Burst> bursts;
  void advance(int tick); // land projectiles, expire old effects
  std::deque<Impact> impacts;
  unsigned impactSerial = 0;
  void addImpact(Impact mark);
  void markImpact(Cell cell, Point from, Point direction, double radius);
  void markLanding(const Flight &f, double radius);
  void checkSupport(Cell removed); // drop blocks left unsupported
  // Cutting a tree: the cell `cut` held one of a generated tree's logs.
  // Takes away every log joined to it at its height or above, and the
  // leaves around them, and returns how many logs came down. Sequoias
  // (Redwood) are not felled this way. Player-built blocks (in `edits`)
  // are never part of a tree.
  int fellTree(Cell cut);

  // --- Airships (flight.cpp) ----------------------------------------------
  std::array<Airship, 2> ships = airshipHomes;
  int dropDelay = 0; // ticks until the next supply drop
  // A finished shipyard at `yard` turns the next unbuilt airship into a
  // real one above it. False if every ship exists or there is no room.
  bool launchAirship(Cell yard);
  void advanceFleet();       // each tick: generators, wrecks
  void wreckShip(int index); // its hull is gone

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
