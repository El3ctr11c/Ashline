// Rebuild the bundled custom map into a new file.
// c++ -std=c++20 -Isrc tools/cinderbridge.cpp build/libcore.a -lsqlite3 -o
// /tmp/cinderbridge
#include "sim/game.hpp"
#include <filesystem>
#include <iostream>
using namespace std;

int main(int argc, char **argv) {
  if (argc != 2 || filesystem::exists(argv[1]))
    return 1;
  Game g;
  Store db(":memory:", g, 105, true);
  World &w = g.w;
  auto put = [&](int x, int y, int z, int b, int dir = 0) {
    Cell p{x, y, z};
    if (w.get(p) != b)
      w.put(p, b);
    if (isMachine(b))
      w.machines.at(p).dir = dir;
  };
  // Recover nine blocks of the original city. Keep the ruined outskirts,
  // park tanks on the original street grid, and leave the forest wild.
  for (int x = -90; x < 0; x++)
    for (int z = 2340; z < 2430; z++) {
      int u = (x + 90) % 30, v = z % 30;
      for (int y = 18; y < WorldHeight; y++)
        put(x, y, z, Air);
      for (int y = 13; y < 17; y++)
        if (!w.get({x, y, z}))
          put(x, y, z, Rock);
      bool street = u < 8 || v < 8;
      int paving = street ? Asphalt : Concrete;
      if ((u == 4 && v % 6 < 3 && v >= 8) || (v == 4 && u % 6 < 3 && u >= 8))
        paving = Plaster;
      if (!street && (u == 8 || u == 29 || v == 8 || v == 29))
        paving = StoneBrick;
      put(x, 17, z, paving);
    }
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) {
      int X = -72 + i * 30, Z = 2358 + j * 30;
      auto set = [&](int x, int y, int z, int b, int dir = 0) {
        put(X + x, 18 + y, Z + z, b, dir);
      };
      if (i == 1 && j == 1)
        continue;
      int levels = 2 + (2 * i + j * 2 + i * j) % 3;
      int front = (i + j) % 2 ? Plaster : Concrete;
      int roof = (i + j) % 2 ? Hull : RedCanvas;
      int top = levels * 5;
      for (int x = -7; x <= 7; x++)
        for (int z = -7; z <= 7; z++) {
          int d = max(abs(x), abs(z));
          bool edge = abs(x) == 7;
          int along = edge ? z : x;
          for (int y = 0; y < top; y++) {
            int floor = y / 5, row = y % 5;
            if (d < 7) {
              if (!row && (!floor || !(abs(x) <= 1 && abs(z) <= 3)))
                set(x, y, z, Plank);
              continue;
            }
            if (!floor && abs(along) <= 1 && row < 3)
              continue;
            int b = row == 4 || !row ? StoneBrick : front;
            if (abs(along) >= 6)
              b = Timber;
            else if (row >= 1 && row <= 2 && abs(along) % 4 >= 1 &&
                     abs(along) % 4 <= 2)
              b = Window;
            set(x, y, z, b, edge ? 1 : 0);
          }
        }
      // A return staircase in the atrium with a landing on each storey.
      for (int n = 0; n < levels; n++)
        for (int k = 1; k <= 5; k++)
          for (int x = -1; x <= 1; x++)
            set(x, 5 * n + k, (n % 2 ? -1 : 1) * (k - 3), Plank);
      for (int n = 1; n < levels; n++)
        for (int x = -1; x <= 1; x++)
          set(x, n * 5, (n % 2 ? 3 : -3), Plank);
      // Stepped slate and red roofs with skylights and chimneys.
      for (int r = 8; r >= 5; r--)
        for (int x = -r; x <= r; x++)
          for (int z = -r; z <= r; z++)
            if (max(abs(x), abs(z)) == r || r == 5)
              set(x, top + 8 - r, z,
                  r == 5 && abs(x) <= 2 && abs(z) <= 2 ? Grating : roof);
      for (int y = top; y <= top + 5; y++)
        set(5, y, 4, StoneBrick);
      for (int side : {-1, 1}) {
        for (int x = -2; x <= 2; x++)
          set(x, 3, side * 8, x % 2 ? RedCanvas : CanvasSkin);
        set(side * 5, 1, 5, Torch);
      }
      if (i == 0 && j == 0) { // a shell scar on the outermost building
        for (int x = -5; x <= 0; x++)
          for (int y = 5; y < top + 4; y++)
            if (hypot(x + 3., y - top) < 4)
              for (int z = -8; z < -4; z++)
                set(x, y, z, Air);
        for (int x = -5; x < 1; x++)
          set(x, 0, -9, Cobble);
      }
    }
  // Four-sided clock tower on the market square.
  for (int x = -5; x <= 5; x++)
    for (int z = -5; z <= 5; z++) {
      int d = max(abs(x), abs(z));
      auto set = [&](int y, int b) { put(-42 + x, 18 + y, 2388 + z, b); };
      if (d <= 4)
        set(0, StoneBrick);
      if (d == 3)
        for (int y = 1; y <= 21; y++) {
          int u = abs(x) == 3 ? z : x;
          if (y < 5 && abs(u) < 2)
            continue;
          int b = y % 5 == 0 ? Hull : abs(u) == 3 ? StoneBrick : Plaster;
          if (y > 5 && y < 14 && abs(u) == 1)
            b = Timber;
          if (y >= 16 && y <= 20 && abs(u) <= 2)
            b = (u == 0 && y >= 18) || (y == 18 && u > 0) ? Timber : CanvasSkin;
          set(y, b);
        }
      if (d <= 4)
        set(22, Hull);
      if (d <= 3)
        set(26 - d, RedCanvas);
      if (d == 0) {
        set(27, Timber);
        set(28, Torch);
      }
    }
  // Footbridge over the avenue between the two western blocks.
  for (int z = 2363; z <= 2377; z++) {
    int rise = min({5, z - 2363, 2377 - z});
    for (int x = -74; x <= -70; x++) {
      put(x, 18 + rise, z, Plank);
      if (x == -74 || x == -70) {
        put(x, 19 + rise, z, Hull);
        if (z == 2368 || z == 2372)
          put(x, 20 + rise, z, Torch);
      }
    }
  }
  // Workshops face the square. A supply crate gives the player scrap.
  put(-47, 18, 2397, Bench);
  put(-48, 18, 2397, Forge);
  put(-46, 18, 2397, Crate);
  auto &box = w.machines.at({-46, 18, 2397});
  box.item = Scrap;
  box.stock = 12;
  for (int x : {-50, -34})
    for (int z : {2380, 2396}) {
      put(x, 18, z, StoneBrick);
      put(x, 19, z, Timber);
      put(x, 20, z, Torch);
    }
  for (int x : {-59, -52, -29, -22})
    for (int z : {2350, 2380, 2410}) {
      put(x, 18, z, Concrete);
      put(x, 19, z, Timber);
      put(x, 20, z, Timber);
      put(x, 21, z, Torch);
    }
  g.clock = 1800;
  db.save(g);
  db.exportMap(argv[1], {-41.5, 18, 2402.5});
  cout << w.edits.size() << " edits, " << w.machines.size() << " fittings\n";
}
