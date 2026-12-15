#include "sim/game.hpp"
#include "world/terrain.hpp"
#include <iostream>
using namespace std;
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x))                                                                  \
      throw runtime_error(#x);                                                 \
  } while (false)
int main() {
  Game game;
  World &w = game.w;
  Player &p = game.people["Ada"];
  p.y = 19;
  auto act = [&](Action action, double yaw, double pitch) {
    p.in = {0, yaw, pitch, action, 1};
    p.step(w, game.people);
  };
  act(Action::Use, atan2(2., 3.), -.29);
  CHECK(p.berries == 4 && p.seeds == 3 && w.get({2, 19, -3}) == Sprout);
  act(Action::Use, atan2(2., 3.), -.29);
  CHECK(p.berries == 4);
  act(Action::EatBerries, 0, 0);
  CHECK(p.food == 100 && p.berries == 3);
  act(Action::Drink, 0, 0);
  CHECK(p.water == 100 && p.flask == 1);
  act(Action::Use, atan2(-2., 4.), -.23);
  CHECK(p.flask == 3 && p.water == 100);
  act(Action::Plant, 0, -.66);
  CHECK(w.get({0, 19, -2}) == Sprout && p.flask == 2 && p.seeds == 2);
  CHECK(w.growing.size() == 2);
  for (int tick = 1; tick <= 1800; tick++)
    w.grow(tick);
  CHECK(w.get({0, 19, -2}) == Growing);
  for (int tick = 1801; tick <= 3600; tick++)
    w.grow(tick);
  CHECK(w.get({0, 19, -2}) == Berry && w.growing.empty());
  p.bag[Rock] = 4;
  p.bag[IronOre] = 2;
  act(Action::BuildPump, 1.5708, -.66);
  CHECK(w.get({2, 19, 0}) == Pump && p.bag[Rock] == 0 && p.bag[IronOre] == 0);
  p.in.keys = Move::Forward | Move::Sprint;
  for (int i = 0; i < 150; i++)
    p.metabolism();
  CHECK(p.energy < 71 && p.water < 100 && p.food < 100);
  p.in.keys = 0;
  for (int i = 0; i < 400; i++)
    p.metabolism();
  CHECK(p.energy == 100);
  p.food = 10;
  p.y = 29;
  for (int i = 0; i < 100; i++)
    p.step(w, game.people);
  CHECK(p.health < 90 && p.y == 19);
  p.bag[Plank] = 8;
  p.water = 0;
  p.health = .01;
  p.step(w, game.people);
  CHECK(p.deaths == 1 && p.bag[Plank] == 4 && p.health == 100 && !p.blocked(w));
  Store db(":memory:", game, 73);
  db.save(game);
  CHECK(state("Ada", db.load("Ada")) == state("Ada", p));
  istringstream old("Ada 0.5 19 0.5 0 0 0 3 0 0 0 0 0 0 0 0");
  string name;
  Player legacy;
  CHECK(readState(old, name, legacy) && legacy.bag[Soil] == 3 &&
        legacy.health == 100);
  Cell plant{30, w.height(30, 20) + 1, 20};
  double prior = density(w, {30.5, plant[1] + .1, 20.5});
  w.put(plant, Sprout);
  CHECK(abs(prior - density(w, {30.5, plant[1] + .1, 20.5})) < 1e-8);
  w.put(plant, Air);
  w.grow(0);
  CHECK(w.get(plant) == Air);
  cout << "Survival passed\n";
}
