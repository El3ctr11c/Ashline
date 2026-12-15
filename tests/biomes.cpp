#include "game.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
using namespace std;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
int main() {
  World w;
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
    CHECK(g.w.biomes);
  }
  sqlite3 *handle = nullptr;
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
}
