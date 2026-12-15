#pragma once
// ===========================================================================
//  blocks.hpp  —  the block grid: cells, chunks and block types
// ===========================================================================
#include <array>
#include <cmath>
#include <iterator>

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
// Block ids of one generated chunk, indexed
// (y * ChunkSize + z) * ChunkSize + x.
using Chunk = std::array<unsigned char, ChunkSize * ChunkSize * WorldHeight>;

// Every kind of cell. The numeric ids are stored in saves and sent over the
// network, so never reorder them; only append before Count.
enum Block {
  Air, // 0: empty space
  // Basic materials. Soil, rock, iron, turf and sand are the natural
  // ones (isNatural), drawn as the smooth surface (see terrain.hpp).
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
  // Older saves stored only the bag slots below this line; later items
  // are saved in a separate section (store.cpp). Solar shares the id.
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
  // Added with terrain version 5.
  Coal,       // ore: fuel for generators and campfires
  Copper,     // ore: shipyards
  Cobble,     // building blocks, crafted when placed (see recipes)
  StoneBrick, //
  Timber,     //
  Thatch,     //
  Plaster,    //
  Sticks,     // litter on the ground: picked up, never solid
  Stones,     //
  Campfire,   // machine: burns sticks, logs or coal; cooks meat
  Shipyard,   // machine: turns plates into an airship (flight.cpp)
  Forge,      // fuel-powered smelting station
  Redwood,    // full cube, with cut ends and deeply furrowed bark
  SequoiaLeaves,
  MossStone, // vine-covered masonry
  Concrete,  // ruined cities: cast stone, stained and cracked
  Asphalt,   // ruined cities: the road surface
  // Burnt forests (terrain version 11): the old front line by the cities.
  CharredLog, // a burnt trunk, drawn round like a log
  Sandbag,    // stacked bags: trench parapets
  BarbedWire, // a coil of wire: slows and scratches, never solid
  TankTrap,   // a steel hedgehog: solid, and no tank gets over it
  Torch,
  Scrap, // loose metal from airship wrecks
  Hull,
  Grating,
  CanvasSkin,
  RedCanvas,
  GunTurret,
  Electronics, // recovered circuit boards
  // Water (water.cpp). A source stays put; water spreading from it loses a
  // level for each cell it travels sideways (Flow7 beside the source,
  // Flow1 at the very edge), and Falling pours straight down.
  Water,
  Falling,
  Flow1,
  Flow2,
  Flow3,
  Flow4,
  Flow5,
  Flow6,
  Flow7,
  Count // number of block types; not a real block
};
inline const char *blockNames[] = {
    "AIR",         "SOIL",        "ROCK",
    "LOG",         "PLANK",       "BRICK",
    "IRON",        "TURF",        "PINE",
    "SAND",        "SPROUT",      "GROWING",
    "BERRIES",     "PUMP",        "GENERATOR",
    "CABLE",       "BATTERY",     "DRILL",
    "POWER FORGE", "BELT",        "PRESS",
    "CRATE",       "INGOT",       "PLATE",
    "SOLAR",       "WIND",        "SWITCH",
    "LOGIC",       "SEQUENCER",   "PIPE",
    "TANK",        "RAMP",        "SLAB",
    "LAMP",        "DOOR",        "WINDOW",
    "BENCH",       "COAL",        "COPPER",
    "COBBLE",      "STONE BRICK", "TIMBER",
    "THATCH",      "PLASTER",     "STICKS",
    "STONES",      "CAMPFIRE",    "SHIPYARD",
    "FORGE",       "REDWOOD",     "BOUGHS",
    "MOSS STONE",  "CONCRETE",    "ASPHALT",
    "CHARRED LOG", "SANDBAG",     "BARBED WIRE",
    "TANK TRAP",   "TORCH",       "SCRAP METAL",
    "HULL PANEL",  "GRATING",     "CANVAS",
    "RED CANVAS",  "GUN TURRET",  "ELECTRONIC PARTS",
    "WATER",       "WATER",       "WATER",
    "WATER",       "WATER",       "WATER",
    "WATER",       "WATER",       "WATER"};
static_assert(std::size(blockNames) == Count, "a block is missing its name");
// Which chunk a coordinate falls in. C++ integer division rounds toward
// zero, so -1 / 16 == 0; we need floor division so that -1 is in chunk -1.
inline int chunkCoord(int i) {
  return (i < 0 ? i - ChunkSize + 1 : i) / ChunkSize;
}
inline ChunkKey chunkOf(Cell p) { return {chunkCoord(p[0]), chunkCoord(p[2])}; }

// Block categories.
inline bool isCrop(int b) { return b >= Sprout && b <= Berry; }
// Machines have a Machine record in World::machines and are drawn by
// scene.cpp. List new ones explicitly here: range checks that silently
// include every later block are an easy way to make bugs.
inline bool isMachine(int b) {
  return (b >= Generator && b <= Crate) || (b >= Solar && b <= Bench) ||
         b == Campfire || b == Shipyard || b == Forge || b == Torch ||
         b == GunTurret;
}
// Raw materials: carried, stored in crates and moved by belts.
inline bool isMaterial(int b) {
  return (b >= Soil && b <= IronOre) || b == Sand || b == Ingot || b == Plate ||
         b == Coal || b == Copper || b == Sticks || b == Redwood ||
         b == MossStone || b == Concrete || b == Asphalt || b == CharredLog ||
         b == Electronics || b == Sandbag || b == Scrap || b == Hull ||
         b == Grating || b == CanvasSkin || b == RedCanvas;
}
// Plain cubes, meshed by blockmesh.cpp. Cubes hide each other's faces.
inline bool isLeaves(int b) { return b == PineLeaves || b == SequoiaLeaves; }
inline bool isCube(int b) {
  return b == Hull || b == Grating || b == CanvasSkin || b == RedCanvas ||
         b == Redwood || b == MossStone || b == SequoiaLeaves || b == Plank ||
         b == Concrete || b == Asphalt || b == Sandbag || b == Brick ||
         (b >= Cobble && b <= Plaster);
}
// Water of any kind. Not solid: you swim in it, and look and build
// through it.
inline bool isFluid(int b) { return b >= Water && b <= Flow7; }
// How full a cell of water is, 1..8 (a source or falling water is 8).
inline int fluidLevel(int b) {
  return b == Water || b == Falling ? 8 : isFluid(b) ? b - Flow1 + 1 : 0;
}
// The flowing water block of `level` 1..7.
inline int flowBlock(int level) { return Flow1 + level - 1; }
// Small things lying on the ground. Like crops they are not solid.
inline bool isLitter(int b) { return b == Sticks || b == Stones || b == Scrap; }
// Drawn as small models by chunks.cpp (prop) rather than as cubes.
inline bool isProp(int b) {
  return b == Sprout || b == Growing || b == Berry || b == Pump ||
         isLitter(b) || b == BarbedWire || b == TankTrap;
}
// Blocks placed straight from the bag (others are built from a recipe).
inline bool placeableFromBag(int b) {
  return (b >= Soil && b <= IronOre && b != Grass) || b == Sand || b == Coal ||
         b == Copper || (isCube(b) && !isLeaves(b)) || b == CharredLog ||
         b == BarbedWire || b == TankTrap || b == Water;
}
// Signal wiring: which blocks can send, and which can receive, a signal.
inline bool hasOutputPin(int b) {
  return b == Switch || b == Sequencer || b == Logic;
}
inline bool hasInputPin(int b) {
  return b == Logic || b == Lamp || b == Drill || b == Belt || b == Furnace ||
         b == Press || b == Generator;
}
using Point = std::array<double, 3>; // a position in metres {x, y, z}
// The cell a point is in.
inline Cell cellAt(Point p) {
  return {int(std::floor(p[0])), int(std::floor(p[1])), int(std::floor(p[2]))};
}

// Natural blocks (soil, rock, sand, ore) are drawn as one smooth surface
// (see terrain.hpp). Everything else is a grid-snapped cube from mesh().
inline bool isNatural(int b) {
  return b == Grass || b == Soil || b == Sand || b == Rock || b == IronOre ||
         b == Coal || b == Copper;
}
