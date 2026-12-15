// Flowing water (water.cpp): spreading, falling, drying up, endless
// sources, the sea coming in through a dug channel, swimming, currents and
// the flask.
#include "sim/game.hpp"
#include <iostream>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
using namespace std;

static int moves = 0; // keeps the clock running across calls
// Let the water move n times (once every quarter second).
static void flow(World &w, int n) {
  for (int i = 0; i < n; i++)
    w.flowWater(++moves * TicksPerSecond / 4);
}
// A concrete floor at y = Floor high in the air, with walls here and there.
constexpr int Floor = 40, Top = Floor + 1;
static void platform(World &w) {
  for (int x = -25; x <= 25; x++)
    for (int z = -25; z <= 25; z++)
      w.put({x, Floor, z}, Concrete);
  flow(w, 2); // nothing to move
}
static int level(World &w, int x, int y, int z) {
  return fluidLevel(w.get({x, y, z}));
}

int main() {
  World w;
  platform(w);

  // --- A source spreads seven cells, one level weaker each cell -------------
  w.put({0, Top, 0}, Water);
  flow(w, 3);
  CHECK(level(w, 2, Top, 0) == 6 && level(w, 4, Top, 0) == 0); // still going
  flow(w, 12);
  for (int d = 1; d <= 7; d++)
    CHECK(level(w, d, Top, 0) == 8 - d && level(w, 0, Top, -d) == 8 - d);
  CHECK(level(w, 8, Top, 0) == 0 && level(w, 4, Top, 3) == 1);
  CHECK(!w.get({0, Top + 1, 0})); // it doesn't climb
  // ...and dries up once the source is gone.
  w.put({0, Top, 0}, Air);
  flow(w, 15);
  for (int x = -9; x <= 9; x++)
    for (int z = -9; z <= 9; z++)
      CHECK(!isFluid(w.get({x, Top, z})));
  cout << "spreads seven cells and dries up\n";

  // --- Water falls, and spreads again where it lands ------------------------
  w.put({0, Top + 8, 0}, Water);
  flow(w, 20);
  for (int y = Top; y < Top + 8; y++)
    CHECK(w.get({0, y, 0}) == Falling);
  CHECK(level(w, 1, Top + 8, 0) == 7); // a source spreads, as well as falls
  CHECK(w.get({1, Top + 7, 0}) == Falling); // ...and its spread falls too,
  CHECK(w.get({1, Top, 0}) == Falling);     // landing beside the main fall
  CHECK(level(w, 3, Top, 0) == 6 && level(w, 8, Top, 0) == 1);
  w.put({0, Top + 8, 0}, Air);
  flow(w, 25);
  for (int y = Top; y <= Top + 8; y++)
    for (int x = -9; x <= 9; x++)
      CHECK(!isFluid(w.get({x, y, 0})));
  cout << "falls, lands and drains\n";

  // --- Water runs toward the nearest drop -----------------------------------
  // A hole three cells east: water heads east and nowhere else.
  w.put({3, Floor, 0}, Air);
  w.put({0, Top, 0}, Water);
  flow(w, 6);
  CHECK(level(w, 1, Top, 0) == 7 && level(w, -1, Top, 0) == 0 &&
        level(w, 0, Top, 1) == 0);
  CHECK(w.get({3, Floor, 0}) == Falling); // pouring down the hole
  w.put({0, Top, 0}, Air);
  w.put({3, Floor, 0}, Concrete);
  flow(w, 40);
  cout << "runs for the nearest drop\n";

  // --- Two sources make a third between them --------------------------------
  w.put({0, Top, 0}, Water);
  w.put({2, Top, 0}, Water);
  flow(w, 4);
  CHECK(w.get({1, Top, 0}) == Water);
  w.put({0, Top, 0}, Air);
  w.put({2, Top, 0}, Air);
  flow(w, 4);
  CHECK(w.get({1, Top, 0}) == Water); // it stays
  w.put({1, Top, 0}, Air);
  flow(w, 15);
  cout << "endless sources\n";

  // --- A block placed in water replaces it, and blocks the flow -------------
  w.put({0, Top, 0}, Water);
  for (int z = -3; z <= 3; z++)
    w.put({2, Top, z}, Concrete); // a wall east of the source
  flow(w, 15);
  CHECK(level(w, 1, Top, 0) == 7 && level(w, 3, Top, 0) == 0);
  CHECK(level(w, 3, Top, 4) > 0); // ...it goes round the end of it

  // --- Swimming, currents and building through water ------------------------
  Game g;
  g.w = w;
  auto &p = g.people["swimmer"];
  p.x = .5, p.y = Top, p.z = .5;
  CHECK(!p.blocked(g.w)); // water isn't solid
  // A pool deep enough to swim in: three sources stacked in a walled shaft.
  for (int y = Top; y <= Top + 2; y++) {
    for (auto [dx, dz] : {pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
      g.w.put({-12 + dx, y, -12 + dz}, Concrete);
    g.w.put({-12, y, -12}, Water);
  }
  CHECK(g.w.inWater(-11.5, Top, -11.5));
  CHECK(!g.w.inWater(.5, Top, 5.5)); // shallow flowing water
  // The current pushes downstream, away from the source.
  Point push = g.w.current(.5, Top, -2.5);
  CHECK(push[2] < 0 && abs(push[0]) < 1e-9);
  p.z = -2.5;
  double before = p.z;
  p.step(g.w, g.people);
  CHECK(p.z < before);
  // Looking down at the floor through the water: the floor is the target,
  // and the cell in front of it (holding water) is where a block goes.
  p.x = -.5, p.y = Top, p.z = .5;
  p.in.yaw = 0, p.in.pitch = -1.5;
  Cell hit, front;
  CHECK((p.target(g.w, hit, front) && hit == Cell{-1, Floor, 0} &&
         front == Cell{-1, Top, 0}));
  cout << "swim, drift and build through water\n";

  // --- The flask ------------------------------------------------------------
  // Pour: a source in front of the block looked at.
  p.x = -9.5, p.z = -9.5;
  p.flask = 2;
  p.pour(g.w);
  CHECK(g.w.get({-10, Top, -10}) == Water && p.flask == 1);
  // Scoop it back up (looking at the water now in front of the floor).
  p.pour(g.w);
  CHECK(g.w.get({-10, Top, -10}) == Air && p.flask == 2);
  p.flask = 0;
  p.pour(g.w);
  CHECK(g.w.get({-10, Top, -10}) == Air); // an empty flask pours nothing
  cout << "flask scoops and pours\n";

  // --- The sea comes in through a channel dug from the shore ----------------
  World coast;
  coast.coasts = coast.climate = coast.richTerrain = true;
  Cell shore{0, -1, 0};
  for (int x = 300; x < 3000 && shore[1] < 0; x += 2)
    for (int z = -600; z <= 600 && shore[1] < 0; z += 2)
      if (coast.water(x + .5, z + .5) && coast.seaAt({x, 15, z}) &&
          !coast.water(x + 1.5, z + .5) && coast.height(x + 1, z) >= 17 &&
          coast.height(x + 1, z) <= 19)
        shore = {x + 1, 15, z}; // dry land just east of the sea
  CHECK(shore[1] > 0);
  cout << "shore at " << shore[0] << " " << shore[2] << endl;
  // A channel east from the water's edge, lined with concrete (the bank
  // here has hollows the water would pour down into).
  for (int i = 0; i < 6; i++) {
    Cell c{shore[0] + i, 14, shore[2]};
    coast.put(c, Concrete);
    for (int y = 15; y <= 21; y++) {
      coast.put({c[0], y, c[2] - 1}, Concrete);
      coast.put({c[0], y, c[2] + 1}, Concrete);
      coast.put({c[0], y, c[2]}, Air);
    }
  }
  flow(coast, 20);
  // The cells beside the open water, below its surface, become part of it;
  // from there water runs on up the channel.
  CHECK(coast.get(shore) == Water &&
        coast.get({shore[0], 16, shore[2]}) == Water);
  CHECK(level(coast, shore[0] + 2, 15, shore[2]) >= 6);
  CHECK(!isFluid(coast.get({shore[0], 17, shore[2]}))); // not above sea level
  cout << "the sea fills a dug channel\n";

  // Water edits are saved like any block; nothing generated is water.
  for (int cx = -3; cx <= 3; cx++)
    for (auto b : coast.generate({cx, 0}))
      CHECK(!isFluid(b));
  cout << "water checks passed\n";
}
