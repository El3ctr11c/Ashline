#include "sim/game.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <set>
using namespace std;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
int main() {
  World w;
  // Former pumping station and rail depot sites on the original grid.
  for (ChunkKey key : {ChunkKey{-1, -1}, ChunkKey{-3, -2}, ChunkKey{-2, -2}}) {
    auto chunk = w.generate(key);
    CHECK(find(chunk.begin(), chunk.end(), Brick) == chunk.end());
  }
  CHECK(w.biome(0, 0) == Biome::Forest);
  CHECK(w.biome(0, -160) == Biome::Snow);
  CHECK(w.biome(0, 160) == Biome::Meadow);
  CHECK(w.biome(160, 0) == Biome::Desert);
  CHECK(w.biome(-160, 0) == Biome::Mountain);
  CHECK(w.snowy(0, -160, 20));
  int peak = 0;
  for (int x = -204; x < -120; ++x)
    for (int z = -55; z < 55; ++z)
      peak = max(peak, w.height(x, z));
  CHECK(peak > 42 && peak < 60);
  CHECK(w.get({160, w.height(160, 0), 0}) == Sand);
  World copy;
  CHECK(w.generate({10, 0}) == copy.generate({10, 0}));
  copy.seed = 88;
  CHECK(w.generate({10, 0}) != copy.generate({10, 0}));
  auto file =
      filesystem::temp_directory_path() /
      ("ashregions" +
       to_string(chrono::steady_clock::now().time_since_epoch().count()) +
       ".db");
  {
    Game g;
    Store db(file.string(), g, 73);
    auto &world = g.w;
    CHECK(world.biomes && world.groves && world.coasts && world.climate);
    CHECK(world.wrecks);
    Cell closest = noPin;
    double best = 1e9;
    int sites = 0;
    for (int i = -12; i < 12; i++)
      for (int j = -12; j < 12; j++) {
        auto site = world.wreckSite(i, j);
        if (site == noPin)
          continue;
        sites++;
        auto [x, y, z] = site;
        CHECK(world.biome(x, z) == Biome::Burnt &&
              !world.water(x + .5, z + .5));
        if (hypot(x, z) < best) {
          best = hypot(x, z);
          closest = site;
        }
      }
    CHECK(sites > 0 && sites < 36);
    auto [cx, cy, cz] = closest;
    set<ChunkKey> pieces;
    int loose = 0, fabric = 0;
    Cell salvage = noPin;
    for (int x = cx - 21; x <= cx + 21; x++)
      for (int z = cz - 21; z <= cz + 21; z++)
        for (int y = WorldHeight - 1; y >= cy - 5; y--) {
          int b = world.get({x, y, z});
          if (b == Hull || b == Grating) {
            pieces.insert(chunkOf({x, y, z}));
            if (world.get({x, y + 1, z}) == Air &&
                world.get({x, y + 2, z}) == Air)
              salvage = {x, y, z};
          }
          if (b == CanvasSkin)
            fabric++;
          if (b == Scrap)
            loose++;
          if (b >= Scrap)
            CHECK(world.biome(x, z) == Biome::Burnt);
        }
    CHECK(pieces.size() >= 2 && fabric > 0 && loose > 0 && salvage != noPin);
    Player robot;
    robot.x = salvage[0] + .5;
    robot.y = salvage[1] + 1;
    robot.z = salvage[2] + .5;
    robot.in.pitch = -1.55;
    robot.tools |= 1u << int(Tool::IronPick);
    for (int t = 0; t < 20; t++) {
      robot.in.action = Action::IronPick;
      robot.step(world, {});
    }
    CHECK(robot.bag[Scrap] == 1 && world.get(salvage) == Air);
    world.wrecks = false;
    CHECK(world.wreckSite(int(floor(cx / 128.)), int(floor(cz / 128.))) ==
          noPin);
    auto original = world.generate(chunkOf(salvage));
    CHECK(find(original.begin(), original.end(), Hull) == original.end());
  }
  {
    World world;
    world.groves = world.richTerrain = true;
    // These checks cover the fixed landmarks of terrain version 6 (newer
    // terrain places biomes by climate), so look at the world as v6.
    world.coasts = world.climate = false;
    CHECK(world.biome(-160, -160) == Biome::Sequoia);
    CHECK(world.biome(160, 160) == Biome::Wildflowers);
    int base = world.height(-160, -160);
    for (int x : {-161, -160}) {
      CHECK(world.get({x, base + 8, -156}) == MossStone);
      CHECK(world.get({x, base + 2, -156}) == Air);
    }
    int tallest = 0, leaves = 0, rocks = 0, seams = 0;
    for (int x = -192; x < -128; x++)
      for (int z = -192; z < -128; z++) {
        int wood = 0;
        for (int y = world.height(x, z) + 1; y < WorldHeight; y++) {
          int b = world.get({x, y, z});
          wood += b == Redwood;
          leaves += b == SequoiaLeaves;
          rocks += b == Rock;
          if (b == Redwood && x % ChunkSize == 0 &&
              world.get({x - 1, y, z}) == Redwood)
            seams++;
        }
        tallest = max(tallest, wood);
      }
    CHECK(tallest >= 29 && leaves > 1000 && rocks > 100 && seams > 0);
    Player p;
    p.bag[Redwood] = 1;
    p.in.action = Action::CraftPlanks;
    p.step(world, {});
    CHECK(p.bag[Plank] == 4 && !p.bag[Redwood]);
  }
  sqlite3 *handle = nullptr;
  CHECK(sqlite3_open(file.string().c_str(), &handle) == SQLITE_OK);
  CHECK(sqlite3_exec(handle, "UPDATE terrain_version SET v=11", nullptr,
                     nullptr, nullptr) == SQLITE_OK);
  sqlite3_close(handle);
  {
    Game previous;
    Store db(file.string(), previous, 73);
    CHECK(previous.w.burnt && !previous.w.wrecks);
  }
  CHECK(sqlite3_open(file.string().c_str(), &handle) == SQLITE_OK);
  CHECK(sqlite3_exec(handle, "UPDATE terrain_version SET v=5", nullptr, nullptr,
                     nullptr) == SQLITE_OK);
  sqlite3_close(handle);
  {
    Game previous;
    Store db(file.string(), previous, 73);
    CHECK(previous.w.richTerrain && !previous.w.groves);
    World expected;
    expected.richTerrain = true;
    CHECK(previous.w.generate({-10, -10}) == expected.generate({-10, -10}));
  }
  CHECK(sqlite3_open(file.string().c_str(), &handle) == SQLITE_OK);
  CHECK(sqlite3_exec(handle, "UPDATE terrain_version SET v=2", nullptr, nullptr,
                     nullptr) == SQLITE_OK);
  sqlite3_close(handle);
  {
    Game legacy;
    Store db(file.string(), legacy, 73);
    CHECK(!legacy.w.biomes && legacy.w.rivers);
    w.biomes = false;
    CHECK(legacy.w.generate({10, 0}) == w.generate({10, 0}));
  }
  filesystem::remove(file);

  // Terrain 7: seas, beaches, islands, marsh and savanna.
  World coast;
  coast.richTerrain = coast.groves = coast.coasts = true;
  CHECK(coast.sea(0, 0) == 0 && coast.sea(0, 150) == 0); // spawn is inland
  CHECK(coast.biome(160, -160) == Biome::Savanna);
  CHECK(coast.biome(-160, 160) == Biome::Marsh);
  // South of spawn on seed 73: land, then a sand beach, then open sea.
  int beach = 0;
  for (int z = 300; z < 420 && !beach; z++)
    if (coast.sea(0, z) > 0 && coast.height(0, z) <= WaterLevel + 1 &&
        coast.height(0, z) + 1 >= WaterLevel)
      beach = z;
  CHECK(beach > 300);
  CHECK(coast.get({0, coast.height(0, beach), beach}) == Sand);
  CHECK(coast.biome(0, 450) == Biome::Ocean ||
        coast.biome(0, 450) == Biome::Island);
  CHECK(coast.water(0.5, 450.5) && coast.swimming(0.5, 15, 450.5));
  // Islands rise out of the sea somewhere within a kilometre.
  int islands = 0;
  for (int x = -1000; x < 1000; x += 16)
    for (int z = -1000; z < 1000; z += 16)
      islands += coast.biome(x, z) == Biome::Island &&
                 coast.height(x, z) + 1 > WaterLevel;
  CHECK(islands > 20);
  // Older worlds keep their terrain: no coasts unless the save says so.
  World old;
  old.richTerrain = old.groves = true;
  CHECK(old.sea(0, 450) == 0 && !old.water(0.5, 450.5));

  // Terrain 8: biomes follow climate instead of a 160 m grid.
  for (int seed : {73, 12345, -4242}) {
    World atlas;
    atlas.richTerrain = atlas.groves = atlas.coasts = atlas.climate = true;
    atlas.seed = seed;
    CHECK(atlas.biome(0, 0) == Biome::Forest &&
          atlas.biome(40, -30) == Biome::Forest);
    set<Biome> nearby;
    bool snowMeetsDesert = false;
    for (int x = -600; x <= 600; x += 6)
      for (int z = -600; z <= 600; z += 6) {
        Biome b = atlas.biome(x, z);
        nearby.insert(b);
        // Climate changes gradually: no snowfield touches a desert.
        if (b == Biome::Snow)
          for (auto [dx, dz] : {pair{6, 0}, {0, 6}, {-6, 0}, {0, -6}}) {
            Biome n = atlas.biome(x + dx, z + dz);
            snowMeetsDesert |= n == Biome::Desert || n == Biome::Savanna;
          }
      }
    CHECK(!snowMeetsDesert);
    CHECK(nearby.size() >= 9); // plenty of variety within 600 m
    CHECK(atlas.generate({7, -3}) == atlas.generate({7, -3}));
  }
}
