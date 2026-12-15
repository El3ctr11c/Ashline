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
  Game g;
  World &w = g.w;
  auto file =
      (filesystem::temp_directory_path() /
       ("ashline-factory-" +
        to_string(chrono::steady_clock::now().time_since_epoch().count()) +
        ".db"))
          .string();
  Cell crate{3, 19, -2}, generator{-3, 19, -4}, link{-3, 19, -3};
  {
    Store db(file, g, 73);
    w.workshop();
    for (int tick = 60; tick <= 840; tick += 60)
      w.runFactory(tick);
    CHECK(w.machines.at(crate).item == Plate &&
          w.machines.at(crate).stock == 1);
    CHECK(w.get({-4, 15, -2}) == Air);
    g.people["test"].bag[Ingot] = 7;
    g.people["test"].bag[Plate] = 12;
    g.clock = 840;
    db.save(g);
  }
  {
    Game again;
    Store db(file, again, 73);
    CHECK(again.w.machines == w.machines && again.clock == 840);
    CHECK(db.load("test").bag[Plate] == 12 && db.load("test").bag[Ingot] == 7);
    auto &factory = again.w;
    for (int t = 900; t <= 7200; t += 60)
      factory.runFactory(t);
    CHECK(factory.machines.at(crate).stock >= 9);
    auto &p = again.people["test"];
    p.operateMachine(factory, crate, Action::Take);
    CHECK(p.bag[Plate] >= 9 && factory.machines.at(crate).stock == 0);
    p.operateMachine(factory, crate, Action::Primary);
    db.save(again);
  }
  {
    Game last;
    Store db(file, last, 73);
    CHECK(last.w.get(crate) == Air && !last.w.machines.contains(crate));
  }
  filesystem::remove(file);
  World grid;
  Cell a{15, 19, 0}, b{16, 19, 0}, c{17, 19, 0}, d{18, 19, 0};
  grid.put(a, Generator);
  grid.put(b, Cable);
  grid.put(c, Battery);
  grid.put(d, Furnace);
  grid.machines[a].input = 1;
  for (int t = 60; t <= 300; t += 60)
    grid.runFactory(t);
  CHECK(grid.machines[c].charge == 60 && grid.machines[a].input == 0);
  grid.put(b, Air);
  grid.machines[d].input = 1;
  grid.runFactory(360);
  CHECK(grid.machines[d].stock == 1 && grid.machines[c].charge == 57);
  grid.put(c, Air);
  grid.machines[d].input = 1;
  grid.runFactory(420);
  CHECK(grid.machines[d].stock == 1 && grid.machines[d].input == 1);
  grid.put(b, Crate);
  grid.put(c, Belt);
  grid.put(d, Crate);
  auto &src = grid.machines[b];
  auto &dst = grid.machines[d];
  src.item = dst.item = IronOre;
  src.stock = 3;
  dst.stock = 64;
  grid.machines[c].dir = 1;
  grid.machines[a].input = 1;
  for (int t = 480; t <= 780; t += 60)
    grid.runFactory(t);
  CHECK(src.stock == 2 && dst.stock == 64 && grid.machines[c].stock == 1);
  Player p;
  p.y = 19;
  p.in = {0, 0, -.66, Action::Place, Furnace};
  World sandbox;
  p.step(sandbox, {});
  CHECK(sandbox.machines.empty());
  p.bag[Rock] = 6;
  p.bag[Plank] = 2;
  p.cooldown = 0;
  p.in.action = Action::Place;
  p.step(sandbox, {});
  CHECK(sandbox.machines.size() == 1 && !p.bag[Rock] && !p.bag[Plank]);
  p.bag[IronOre] = 2;
  p.in.action = Action::Use;
  p.step(sandbox, {});
  CHECK(p.bag[IronOre] == 1 && sandbox.machines.begin()->second.input == 1);
  p.cooldown = 0;
  p.in.action = Action::Primary;
  p.step(sandbox, {});
  CHECK(sandbox.machines.empty() && p.bag[IronOre] == 2 && p.bag[Rock] == 6);
  cout << "Factory passed\n";
}
