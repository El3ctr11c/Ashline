#pragma once
// ===========================================================================
//  blocks.hpp  —  the block grid: cells, chunks and block types
// ===========================================================================
#include <array>
#include <cmath>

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
using Point = std::array<double, 3>; // a position in metres {x, y, z}

// Natural blocks (soil, rock, sand, ore) are drawn as one smooth surface
// (see terrain.hpp). Everything else is a grid-snapped cube from mesh().
inline bool isNatural(int b) {
  return b == Grass || b == Soil || b == Sand || b == Rock || b == IronOre;
}
