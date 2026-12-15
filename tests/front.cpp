// Terrain version 13: whole burnt rings around the cities, fading out into
// nature, and fortified beaches where they meet the sea.
#include "sim/game.hpp"
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
using namespace std;

int main() {
  World w;
  w.seed = 73;
  w.rivers = w.biomes = w.varied = w.richTerrain = w.groves = w.coasts =
      w.climate = w.tallPines = w.cities = w.burnt = w.wrecks = w.warZones =
          true;

  // --- Every city is surrounded by burnt forest -----------------------------
  // No step off a city's edge lands on grass: only on burnt forest, or on
  // a beach or the sea.
  int edges = 0, bare = 0;
  Point inner{}, outward{}; // a city edge facing burnt land, for below
  for (int x = -900; x <= 900; x += 6)
    for (int z = -900; z <= 900; z += 6) {
      if (w.biome(x, z) != Biome::City)
        continue;
      for (auto [dx, dz] : {pair{6, 0}, {-6, 0}, {0, 6}, {0, -6}}) {
        auto next = w.biome(x + dx, z + dz);
        if (next == Biome::City)
          continue;
        edges++;
        bool ok = next == Biome::Burnt || next == Biome::Beach ||
                  next == Biome::Ocean || next == Biome::Island;
        bare += !ok;
        if (next == Biome::Burnt && !inner[1])
          inner = {double(x), 1, double(z)},
          outward = {double(dx), 0, double(dz)};
      }
    }
  cout << "city edges " << edges << ", touching grass " << bare << "\n";
  CHECK(edges > 200 && bare == 0);

  // --- The burn fades from the city outward ---------------------------------
  // Walking straight out from that edge: fully burnt at first, less and
  // less, then unburnt land.
  double first = -1, last = 2;
  int walked = 0;
  for (int k = 1; k < 60; k++) {
    int x = int(inner[0] + outward[0] * k / 2),
        z = int(inner[2] + outward[2] * k / 2);
    if (w.biome(x, z) == Biome::City)
      continue;
    double burn = w.scorch(x, z);
    if (first < 0)
      first = burn;
    if (w.biome(x, z) != Biome::Burnt)
      break;
    last = burn;
    walked = k * 3;
  }
  cout << "burn " << first << " at the city edge, " << last << " after "
       << walked << " m\n";
  CHECK(first > .7 && last < first);
  // Older burnt forests are burnt all over.
  {
    World old = w;
    old.warZones = false;
    for (int x = -900; x <= 900; x += 30)
      for (int z = -900; z <= 900; z += 30)
        if (old.biome(x, z) == Biome::Burnt)
          CHECK(old.scorch(x, z) == 1);
  }

  // --- Fortified beaches
  // ------------------------------------------------------ Beaches next to
  // burnt forest have bunkers (concrete with a gun of hull plate), tank traps,
  // wire and craters. Nothing generated is a machine.
  map<int, int> seen;
  int fortified = 0, plain = 0, crater = 0;
  for (int cx = -50; cx <= 50; cx++)
    for (int cz = -50; cz <= 50; cz++) {
      int x = cx * 16 + 8, z = cz * 16 + 8;
      if (w.biome(x, z) != Biome::Beach)
        continue;
      if (!w.fortified(x, z)) {
        plain++;
        continue;
      }
      fortified++;
      auto c = w.generate({cx, cz});
      for (int i = 0; i < ChunkSize; i++)
        for (int k = 0; k < ChunkSize; k++) {
          int a = cx * 16 + i, b = cz * 16 + k, h = w.height(a, b);
          if (h > WaterLevel && w.fortified(a, b) &&
              !c[(h * ChunkSize + k) * ChunkSize + i])
            crater++; // dug out below the ground's height
          for (int y = 1; y < WorldHeight; y++)
            seen[c[(y * ChunkSize + k) * ChunkSize + i]]++;
        }
    }
  cout << "beach chunks: " << fortified << " fortified, " << plain
       << " not; concrete " << seen[Concrete] << " gun " << seen[Hull]
       << " traps " << seen[TankTrap] << " wire " << seen[BarbedWire]
       << " crater cells " << crater << "\n";
  CHECK(fortified > 20 && plain > fortified);      // only some beaches
  CHECK(seen[Concrete] > 500 && seen[Hull] >= 10); // a few bunkers
  CHECK(seen[TankTrap] > 100 && seen[BarbedWire] > 100 && crater > 50);
  for (auto [block, n] : seen)
    CHECK(!isMachine(block));
  // Older worlds' beaches are never fortified.
  {
    World old = w;
    old.warZones = false;
    for (int x = -900; x <= 900; x += 20)
      for (int z = -900; z <= 900; z += 20)
        CHECK(!old.fortified(x, z));
  }
  cout << "front checks passed\n";
}
